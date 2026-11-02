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
#include <iostream>
#include <thread>
#include <utility>
#include <vector>

CATCH_TRANSLATE_EXCEPTION(const ssa::ports::OperationError& error) {
    return error.diagnostic();
}

namespace {
    using namespace ssa::infra::sqlite;

    std::atomic_bool searchIndexFailureReported{false};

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

TEST_CASE("search index worker reports rebuild failure and accepts a later rebuild", "[fts5]") {
    if (!SqliteSearchIndex::supportsFts5()) {
        SKIP("runtime SQLite lacks FTS5 trigram");
    }
    SearchFixture fixture;
    fixture.execute("ALTER TABLE ssa_table RENAME TO unavailable_ssa");
    searchIndexFailureReported.store(false);
    const auto previousHandler = qInstallMessageHandler(
        [](const QtMsgType type, const QMessageLogContext&, const QString& message) {
            if (type == QtWarningMsg && message.contains("SqliteSearchIndex::run database=") &&
                message.contains("ssas.db") && message.contains("no such table")) {
                searchIndexFailureReported.store(true);
            }
            std::fprintf(stderr, "%s\n", qPrintable(message));
        });
    const auto restoreHandler = qScopeGuard([&] { qInstallMessageHandler(previousHandler); });
    SqliteSearchIndex index(fixture.path);
    index.requestRebuild();
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{5};
    while (!searchIndexFailureReported.load() && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds{10});
    }
    REQUIRE(searchIndexFailureReported.load());
    fixture.execute("ALTER TABLE unavailable_ssa RENAME TO ssa_table");
    REQUIRE(awaitCurrent(fixture, index));
}

TEST_CASE("P10 sidecar builds atomically without changing main database", "[fts5]") {
    if (!SqliteSearchIndex::supportsFts5()) {
        SKIP("runtime SQLite lacks FTS5 trigram");
    }
    SearchFixture fixture;
    const auto before = fixture.digest(fixture.path);
    SqliteSearchIndex index(fixture.path);
    REQUIRE(index.rebuild());
    REQUIRE(fixture.attached(index));
    REQUIRE(fixture.digest(fixture.path) == before);
    const auto sidecar = SqliteSearchIndex::sidecarPath(fixture.path);
    SqliteConnection db(sidecar);
    SqliteStatement count(db.handle(), "SELECT COUNT(*) FROM ssa_fts");
    REQUIRE(count.step());
    REQUIRE(count.columnInt64(0) == 12);
    SqliteStatement schema(db.handle(), "SELECT sql FROM sqlite_master WHERE name='ssa_fts'");
    REQUIRE(schema.step());
    REQUIRE(schema.columnText(0).find("content=''") != std::string::npos);
    REQUIRE(schema.columnText(0).find("tokenize='trigram'") != std::string::npos);
    SqliteStatement columns(db.handle(), "PRAGMA table_info(ssa_fts)");
    std::size_t columnCount = 0;
    while (columns.step()) {
        ++columnCount;
    }
    REQUIRE(columnCount == 39);
    SqliteStatement row(
        db.handle(),
        "SELECT rowid,descricao_ssa FROM ssa_fts WHERE ssa_fts MATCH '\"BOMBA\"' ORDER BY rowid");
    REQUIRE(row.step());
    REQUIRE(row.columnInt64(0) == 1);
    REQUIRE(sqlite3_column_type(row.handle(), 1) == SQLITE_NULL);
}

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

TEST_CASE("P10 benchmark LIKE versus guarded FTS on 50000 rows", "[fts5][benchmark]") {
    if (!SqliteSearchIndex::supportsFts5()) {
        SKIP("runtime SQLite lacks FTS5 trigram");
    }
    SearchFixture fixture(50000);
    SqliteSearchIndex index(fixture.path);
    const auto buildStart = std::chrono::steady_clock::now();
    REQUIRE(index.rebuild());
    const auto buildMs =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - buildStart)
            .count();
    REQUIRE(fixture.attached(index));
    SqliteSsaRepository accelerated(fixture.path);
    SqliteSsaRepository fallback(fixture.path, false);
    std::cout << "P10 benchmark SQLite=" << sqlite3_libversion()
              << " rows=50000 build_ms=" << buildMs << '\n';
    for (const std::string term : {"bomba", "transformador", "manutencao"}) {
        const auto request = searchRequest(term);
        const auto expected = fallback.count(request);
        REQUIRE(accelerated.count(request) == expected);
        const auto measure = [&](const SqliteSsaRepository& repository) {
            std::vector<double> samples;
            for (int sample = 0; sample < 5; ++sample) {
                const auto start = std::chrono::steady_clock::now();
                REQUIRE(repository.count(request) == expected);
                samples.push_back(std::chrono::duration<double, std::milli>(
                                      std::chrono::steady_clock::now() - start)
                                      .count());
            }
            std::ranges::sort(samples);
            return samples[2];
        };
        const auto likeMs = measure(fallback);
        const auto ftsMs = measure(accelerated);
        std::cout << "P10 benchmark term=" << term << " count=" << expected << " like_ms=" << likeMs
                  << " fts_ms=" << ftsMs << " speedup=" << likeMs / ftsMs << '\n';
    }
}
