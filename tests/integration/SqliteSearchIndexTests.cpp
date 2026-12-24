// Catch2 tests of the SQLite search index sidecar: fingerprint, FTS fallback, rebuild.
#include "domain/ColumnCatalog.h"
#include "infra/sqlite/SqliteConnection.h"
#include "infra/sqlite/SqliteDatabaseWriteLock.h"
#include "infra/sqlite/SqliteProgressHandler.h"
#include "infra/sqlite/SqliteSearchIndex.h"
#include "infra/sqlite/SqliteSsaRepository.h"
#include "ports/OperationError.h"
#include "qt/FilesystemPath.h"
#include "query/SearchParser.h"
#include "query/SqlQueryText.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QScopeGuard>
#include <QTemporaryDir>

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_translate_exception.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <future>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

CATCH_TRANSLATE_EXCEPTION(const ssa::ports::OperationError& error) {
    return error.diagnostic();
}

namespace {
    using namespace ssa::infra::sqlite;

    struct SearchFixture {
        QTemporaryDir directory{QDir::currentPath() + "/p10-search-XXXXXX"};
        std::filesystem::path path;

        explicit SearchFixture(const int rows = 12) {
            REQUIRE(directory.isValid());
            path = ssa::qt::toFileSystemPath(directory.filePath("ssas.db"));
            SqliteConnection db(path, SqliteOpenMode::ReadWriteCreate);
            std::string ddl = "CREATE TABLE ssa_table(id INTEGER PRIMARY KEY";
            for (const auto& column : ssa::domain::ColumnCatalog::all()) {
                if (column.key != "id") {
                    ddl += "," + ssa::query::quoteColumnIdentifier(column.key) + " TEXT";
                }
            }
            executeSqlScript(db.handle(), ddl + "); PRAGMA user_version=7;");
            SqliteWriteTransaction transaction(db.handle());
            SqliteStatement insert(
                db.handle(),
                "INSERT INTO ssa_table(id,numero_ssa,situacao,descricao_ssa,semana_cadastro) "
                "VALUES(?,?,'APV',?,202501)");
            const std::vector<std::string> descriptions{"bomba transformador manutencao",
                                                        "BOMBA reserva",
                                                        "manuten\xc3\xa7\xc3\xa3o bomba",
                                                        "ab 100% foo_bar",
                                                        "quoted \"pump\" C:\\abc",
                                                        "transformador painel",
                                                        "other",
                                                        "prefix%literal",
                                                        "under_score",
                                                        "quote\"inside",
                                                        "back\\slash",
                                                        ""};
            for (int i = 1; i <= rows; ++i) {
                insert.bindInt64OneBased(1, i);
                insert.bindTextOneBased(2, std::to_string(202500000 + i));
                const auto& text =
                    descriptions[static_cast<std::size_t>(i - 1) % descriptions.size()];
                insert.bindTextOneBased(3, text);
                insert.executeAndReset();
            }
            transaction.commit();
        }

        void execute(const std::string& sql) const {
            SqliteConnection db(path, SqliteOpenMode::ReadWrite);
            executeSqlScript(db.handle(), sql);
        }

        [[nodiscard]] bool attached(SqliteSearchIndex& index) const {
            SqliteConnection db(path);
            SqliteReadTransaction transaction(db.handle());
            const bool result = index.attachIfCurrent(db.handle());
            transaction.commit();
            return result;
        }

        [[nodiscard]] QByteArray digest(const std::filesystem::path& filePath) const {
            QFile file(ssa::qt::toQString(filePath));
            REQUIRE(file.open(QIODevice::ReadOnly));
            QCryptographicHash hash(QCryptographicHash::Sha256);
            REQUIRE(hash.addData(&file));
            return hash.result();
        }
    };

    std::vector<std::string> numbers(const std::vector<ssa::domain::SsaRecord>& rows) {
        std::vector<std::string> result;
        for (const auto& row : rows) {
            result.emplace_back(row.valueOf("numero_ssa"));
        }
        return result;
    }

    ssa::domain::SsaPageRequest searchRequest(const std::string& term) {
        ssa::domain::SsaPageRequest request;
        request.searchText = term;
        request.excludeScaSesSte = false;
        request.visibleColumns = {"numero_ssa", "descricao_ssa"};
        request.sort = {"numero_ssa", false};
        request.pageSize = 2;
        return request;
    }

    bool awaitCurrent(const SearchFixture& fixture, SqliteSearchIndex& index) {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{10};
        while (std::chrono::steady_clock::now() < deadline) {
            if (fixture.attached(index)) {
                const SqliteDatabaseWriteLock lock(fixture.path);
                if (lock.acquired()) {
                    return true;
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds{10});
        }
        return false;
    }
} // namespace

TEST_CASE("P10 fingerprint rejects updates WAL changes column drift and database replacement",
          "[fts5]") {
    if (!SqliteSearchIndex::supportsFts5()) {
        SKIP("runtime SQLite lacks FTS5 trigram");
    }
    SearchFixture fixture;
    SqliteSearchIndex index(fixture.path);
    REQUIRE(index.rebuild());
    REQUIRE(fixture.attached(index));
    {
        // Hold the import lock to keep the asynchronous repair from racing the assertions.
        SqliteDatabaseWriteLock lock(fixture.path);
        REQUIRE(lock.acquired());
        fixture.execute("UPDATE ssa_table SET descricao_ssa='changed' WHERE id=1");
        REQUIRE_FALSE(fixture.attached(index));
    }
    REQUIRE(awaitCurrent(fixture, index));
    {
        SqliteDatabaseWriteLock lock(fixture.path);
        REQUIRE(lock.acquired());
        SqliteConnection wal(fixture.path, SqliteOpenMode::ReadWrite);
        executeSqlScript(wal.handle(), "PRAGMA journal_mode=WAL; UPDATE ssa_table SET "
                                       "descricao_ssa='wal changed' WHERE id=1;");
        REQUIRE_FALSE(fixture.attached(index));
    }
    REQUIRE(awaitCurrent(fixture, index));
    {
        SqliteDatabaseWriteLock lock(fixture.path);
        REQUIRE(lock.acquired());
        SqliteConnection sidecar(SqliteSearchIndex::sidecarPath(fixture.path),
                                 SqliteOpenMode::ReadWrite);
        executeSqlScript(sidecar.handle(), "UPDATE meta SET columns='old column set'");
        REQUIRE_FALSE(fixture.attached(index));
    }
    REQUIRE(awaitCurrent(fixture, index));
    {
        SqliteDatabaseWriteLock lock(fixture.path);
        REQUIRE(lock.acquired());
        SearchFixture replacement;
        replacement.execute("UPDATE ssa_table SET descricao_ssa='replaced' WHERE id=1");
        std::filesystem::copy_file(replacement.path, fixture.path,
                                   std::filesystem::copy_options::overwrite_existing);
        REQUIRE_FALSE(fixture.attached(index));
    }
    REQUIRE(awaitCurrent(fixture, index));
}

TEST_CASE("P114 a stale search sidecar is never left attached to the reader", "[fts5]") {
    if (!SqliteSearchIndex::supportsFts5()) {
        SKIP("runtime SQLite lacks FTS5 trigram");
    }
    SearchFixture fixture;
    SqliteSearchIndex index(fixture.path);
    REQUIRE(index.rebuild());
    // Held so the asynchronous repair cannot replace the stale sidecar during the check.
    const SqliteDatabaseWriteLock lock(fixture.path);
    REQUIRE(lock.acquired());
    fixture.execute("UPDATE ssa_table SET descricao_ssa='changed' WHERE id=1");

    SqliteConnection db(fixture.path);
    SqliteReadTransaction transaction(db.handle());
    REQUIRE_FALSE(index.attachIfCurrent(db.handle()));
    // An attached stale file stays open for the whole read and, on Windows, blocks the rename
    // that publishes the rebuilt index.
    SqliteStatement databases(db.handle(), "SELECT name FROM pragma_database_list");
    while (databases.step()) {
        CHECK(databases.columnText(0) != "search");
    }
    transaction.commit();
}

// Review 2026-12-13: the reason of the LIKE fallback was logged once per process, so a later
// failure left no trace. A reason is logged once while it lasts, and again after the index served.
TEST_CASE("a search fallback reason is logged again after the index served searches", "[fts5]") {
    if (!SqliteSearchIndex::supportsFts5()) {
        SKIP("runtime SQLite lacks FTS5 trigram");
    }
    SearchFixture fixture;
    static std::mutex capturedMutex;
    static std::string captured;
    captured.clear();
    const auto previous =
        qInstallMessageHandler([](QtMsgType, const QMessageLogContext&, const QString& text) {
            if (text.startsWith("sqlite general search uses LIKE:")) {
                const std::scoped_lock guard(capturedMutex);
                captured += text.toStdString() + '\n';
            }
        });
    const auto restore = qScopeGuard([previous] { qInstallMessageHandler(previous); });
    const auto capturedText = [] {
        const std::scoped_lock guard(capturedMutex);
        return captured;
    };
    const auto timesLogged = [&capturedText](const std::string_view line, const std::size_t from) {
        const auto text = capturedText();
        int times = 0;
        for (auto at = text.find(line, from); at != std::string::npos;
             at = text.find(line, at + 1)) {
            ++times;
        }
        return times;
    };
    {
        // Disabled: no worker, so the same reason on every search is logged once.
        SqliteSearchIndex disabled(fixture.path, false);
        REQUIRE_FALSE(fixture.attached(disabled));
        REQUIRE_FALSE(fixture.attached(disabled));
        REQUIRE(timesLogged("uses LIKE: FTS5 disabled or unavailable", 0) == 1);
    }
    // Declared after the capture: destroyed first, so its worker stops before the handler is
    // restored. The rebuild never takes the write lock, so the test waits for it to publish.
    SqliteSearchIndex index(fixture.path);
    REQUIRE(awaitCurrent(fixture, index));
    const auto served = capturedText().size();
    fixture.execute("UPDATE ssa_table SET descricao_ssa='changed' WHERE id=1");
    REQUIRE_FALSE(fixture.attached(index));
    REQUIRE(timesLogged("uses LIKE: index missing, stale or rebuilding", served) == 1);
}

TEST_CASE("P10 sidecar leaves source bytes and live WAL unchanged", "[fts5]") {
    if (!SqliteSearchIndex::supportsFts5()) {
        SKIP("runtime SQLite lacks FTS5 trigram");
    }
    SearchFixture fixture;
    SqliteConnection writer(fixture.path, SqliteOpenMode::ReadWrite);
    executeSqlScript(writer.handle(),
                     "PRAGMA journal_mode=WAL; PRAGMA wal_autocheckpoint=0; "
                     "UPDATE ssa_table SET descricao_ssa='live wal bomba' WHERE id=1;");
    auto walPath = fixture.path;
    walPath += "-wal";
    const auto mainBefore = fixture.digest(fixture.path);
    const auto walBefore = fixture.digest(walPath);
    SqliteSearchIndex index(fixture.path);
    REQUIRE(index.rebuild());
    REQUIRE(fixture.attached(index));
    REQUIRE(fixture.digest(fixture.path) == mainBefore);
    REQUIRE(fixture.digest(walPath) == walBefore);
}

TEST_CASE("P10 repository preserves rows order counts pagination exports and distinct values",
          "[fts5]") {
    if (!SqliteSearchIndex::supportsFts5()) {
        SKIP("runtime SQLite lacks FTS5 trigram");
    }
    SearchFixture fixture;
    SqliteSearchIndex index(fixture.path);
    REQUIRE(index.rebuild());
    REQUIRE(fixture.attached(index));
    SqliteSsaRepository accelerated(fixture.path);
    SqliteSsaRepository fallback(fixture.path, false);
    const std::vector<std::pair<std::string, std::size_t>> cases{{"bomba", 3},
                                                                 {"transformador", 2},
                                                                 {"manuten\xc3\xa7\xc3\xa3o", 1},
                                                                 {"ab", 2},
                                                                 {"!bomba", 9},
                                                                 {"100%", 1},
                                                                 {"foo_bar", 1},
                                                                 {"quote\"inside", 1},
                                                                 {"back\\slash", 1},
                                                                 {"%", 2},
                                                                 {"_", 2},
                                                                 {"=bomba", 0},
                                                                 {"^bomba", 2},
                                                                 {"bomba$", 1},
                                                                 {"bomba,!reserva", 2},
                                                                 {"bomba,transformador", 1}};
    for (const auto& [term, expectedCount] : cases) {
        CAPTURE(term);
        auto request = searchRequest(term);
        REQUIRE(fallback.count(request) == expectedCount);
        for (std::size_t pageIndex = 0; pageIndex < 3; ++pageIndex) {
            request.pageIndex = pageIndex;
            const auto expected = fallback.page(request);
            const auto actual = accelerated.page(request);
            REQUIRE(actual.totalRows == expected.totalRows);
            REQUIRE(numbers(actual.rows) == numbers(expected.rows));
        }
        REQUIRE(accelerated.count(request) == fallback.count(request));
        ssa::domain::DistinctValuesRequest distinct;
        distinct.columnKey = "numero_ssa";
        distinct.filter.generalTerms = ssa::query::SearchParser{}.parse(term).requiredTerms;
        REQUIRE(accelerated.distinctValues(distinct) == fallback.distinctValues(distinct));
        request.pageIndex = 0;
        request.pageSize = 0;
        std::vector<std::string> streamed;
        const auto result = accelerated.readAll(request, [&](const ssa::domain::SsaRecord& row) {
            streamed.emplace_back(row.valueOf("numero_ssa"));
            return std::nullopt;
        });
        REQUIRE(result.ok());
        REQUIRE(streamed == numbers(fallback.page(request).rows));
        request.pageSize = 2;
        streamed.clear();
        REQUIRE(accelerated
                    .readAll(request,
                             [&](const ssa::domain::SsaRecord& row) {
                                 streamed.emplace_back(row.valueOf("numero_ssa"));
                                 return std::nullopt;
                             })
                    .ok());
        request.pageSize = 0;
        REQUIRE(streamed == numbers(fallback.page(request).rows));
    }
    // A stale index cannot hide new matches while the repair waits for the import lock.
    const SqliteDatabaseWriteLock lock(fixture.path);
    REQUIRE(lock.acquired());
    fixture.execute("UPDATE ssa_table SET descricao_ssa='newonly' WHERE id=1");
    REQUIRE(accelerated.count(searchRequest("newonly")) == 1);
    REQUIRE(fallback.count(searchRequest("newonly")) == 1);
}

TEST_CASE("P10 fallback disables FTS and shutdown cancels background lock waits", "[fts5]") {
    SearchFixture fixture;
    SqliteSearchIndex disabled(fixture.path, false);
    REQUIRE_FALSE(disabled.rebuild());
    REQUIRE_FALSE(fixture.attached(disabled));
    REQUIRE_FALSE(std::filesystem::exists(SqliteSearchIndex::sidecarPath(fixture.path)));
    SqliteSsaRepository fallback(fixture.path, false);
    REQUIRE(fallback.count(searchRequest("bomba")) == 3);
    const SqliteDatabaseWriteLock lock(fixture.path);
    REQUIRE(lock.acquired());
    const auto start = std::chrono::steady_clock::now();
    {
        SqliteSearchIndex background(fixture.path);
        background.requestRebuild();
    }
    REQUIRE(std::chrono::steady_clock::now() - start < std::chrono::seconds{1});
}

TEST_CASE("P10 canceled rebuild preserves published index and cleans temporary files", "[fts5]") {
    if (!SqliteSearchIndex::supportsFts5()) {
        SKIP("runtime SQLite lacks FTS5 trigram");
    }
    SearchFixture fixture(5000);
    SqliteSearchIndex index(fixture.path);
    REQUIRE(index.rebuild());
    const auto sidecar = SqliteSearchIndex::sidecarPath(fixture.path);
    const auto published = fixture.digest(sidecar);
    const auto filesBefore = QDir(fixture.directory.path()).entryList(QDir::Files);
    std::stop_source cancellation;
    auto build = std::async(std::launch::async, [&] {
        try {
            static_cast<void>(index.rebuild(cancellation.get_token()));
            return false;
        } catch (const std::system_error& error) {
            return error.code() == std::make_error_code(std::errc::operation_canceled);
        }
    });
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{5};
    while (QDir(fixture.directory.path()).entryList(QDir::Files).size() == filesBefore.size() &&
           std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    cancellation.request_stop();
    REQUIRE(build.get());
    REQUIRE(fixture.digest(sidecar) == published);
    REQUIRE(QDir(fixture.directory.path()).entryList(QDir::Files) == filesBefore);
    REQUIRE(fixture.attached(index));
}
