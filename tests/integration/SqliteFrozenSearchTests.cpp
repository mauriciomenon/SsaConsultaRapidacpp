#include "domain/ColumnCatalog.h"
#include "infra/sqlite/SqliteConnection.h"
#include "infra/sqlite/SqliteFrozenSearchPort.h"
#include "infra/sqlite/SqliteSsaRepository.h"
#include "qt/FilesystemPath.h"
#include "query/SsaQueryService.h"

#include <catch2/catch_test_macros.hpp>

#include <QDir>
#include <QFile>
#include <QLockFile>
#include <QTemporaryDir>

#include <iostream>

namespace {
    using namespace ssa;
    using namespace ssa::infra::sqlite;

    struct Fixture {
        QTemporaryDir directory;
        std::filesystem::path path{qt::toFileSystemPath(directory.filePath("live.sqlite"))};
        std::filesystem::path work{qt::toFileSystemPath(directory.filePath("tmp"))};
        std::shared_ptr<query::SsaQueryService> live;

        Fixture() {
            REQUIRE(directory.isValid());
            SqliteConnection db(path, SqliteOpenMode::ReadWriteCreate);
            std::string ddl = "CREATE TABLE ssa_table(id INTEGER PRIMARY KEY";
            for (const auto& column : domain::ColumnCatalog::storageColumns()) {
                if (column.key == "id") {
                    continue;
                }
                ddl += ",\"" + column.key + "\" " +
                       (column.type == domain::ColumnType::Integer ? "INTEGER" : "TEXT");
            }
            ddl += ",extra_null,extra_integer,extra_real,extra_blob);";
            executeSqlScript(db.handle(), ddl);
            executeSqlScript(
                db.handle(),
                "WITH RECURSIVE numbers(n) AS (SELECT 1 UNION ALL SELECT n+1 FROM numbers WHERE "
                "n<135) "
                "INSERT INTO ssa_table(id,numero_ssa,descricao_ssa,situacao,derivada_de,"
                "extra_null,extra_integer,extra_real,extra_blob,valores_originais) "
                "SELECT n,printf('%09d',202500000+n),'captured "
                "value','APV','',NULL,42,1.25,x'0001FF','{}' FROM numbers;"
                "UPDATE ssa_table SET derivada_de='202500001',situacao='STE' WHERE id IN "
                "(134,135);");
            live = std::make_shared<query::SsaQueryService>(
                std::make_shared<SqliteSsaRepository>(path, false));
        }
    };

    domain::SsaPageRequest request() {
        domain::SsaPageRequest result;
        result.pageSize = 10;
        result.visibleColumns = {"numero_ssa", "descricao_ssa", "qtd_derivadas"};
        result.sort = {"numero_ssa", true, false};
        return result;
    }

    std::vector<std::string> storedValues(const std::filesystem::path& path) {
        SqliteConnection db(path, SqliteOpenMode::ReadOnly);
        SqliteStatement rows(db.handle(), "SELECT * FROM ssa_table ORDER BY id");
        std::vector<std::string> values;
        while (rows.step()) {
            for (int column = 0; column < rows.columnCount(); ++column) {
                const auto type = sqlite3_column_type(rows.handle(), column);
                const auto size = sqlite3_column_bytes(rows.handle(), column);
                const auto* bytes =
                    static_cast<const char*>(sqlite3_column_blob(rows.handle(), column));
                values.push_back(
                    std::to_string(type) + ":" +
                    (bytes ? std::string(bytes, static_cast<std::size_t>(size)) : std::string{}));
            }
        }
        return values;
    }
    // A genuine Qt lock record (same host and boot) whose owner process id no longer exists.
    void writeCrashedOwnerLock(const QString& path) {
        QByteArray content;
        {
            QLockFile genuine(path);
            REQUIRE(genuine.tryLock());
            QFile written(path);
            REQUIRE(written.open(QIODevice::ReadOnly));
            content = written.readAll();
        }
        content.replace(0, content.indexOf('\n'), "2147483644");
        QFile crashed(path);
        REQUIRE(crashed.open(QIODevice::WriteOnly));
        REQUIRE(crashed.write(content) == content.size());
    }
} // namespace

TEST_CASE("Frozen snapshot preserves all pages columns types and NULL after live changes",
          "[infra][frozen]") {
    Fixture fixture;
    const auto before = storedValues(fixture.path);
    SqliteFrozenSearchPort freezer(fixture.path, fixture.live, fixture.work);
    auto snapshot = freezer.capture(request());
    REQUIRE(snapshot.rowCount == 135);
    REQUIRE(storedValues(snapshot.temporaryPath) == before);
    {
        SqliteConnection live(fixture.path, SqliteOpenMode::ReadWrite);
        executeSqlScript(
            live.handle(),
            "UPDATE ssa_table SET descricao_ssa='changed';"
            "DELETE FROM ssa_table WHERE id=1;"
            "INSERT INTO ssa_table(numero_ssa,descricao_ssa) VALUES ('202599999','new')");
    }
    REQUIRE(storedValues(snapshot.temporaryPath) == before);
    auto page = request();
    std::size_t rows = 0;
    for (page.pageIndex = 0; page.pageIndex < 14; ++page.pageIndex) {
        const auto result = snapshot.browsePort->page(page);
        REQUIRE(result.totalRows == 135);
        rows += result.rows.size();
    }
    REQUIRE(rows == 135);
    REQUIRE(snapshot.browsePort->details(domain::SsaNumber{"202500001"}) == std::nullopt);
    const auto path = snapshot.temporaryPath;
    snapshot.browsePort.reset();
    REQUIRE_FALSE(std::filesystem::exists(path));
}

TEST_CASE("Frozen relational filters reproduce the buffer and preserve derived counts",
          "[infra][frozen]") {
    Fixture fixture;
    SqliteFrozenSearchPort freezer(fixture.path, fixture.live, fixture.work);
    auto captured = request();
    captured.advancedFilters.derivationMode = domain::DerivationFilterMode::ClosedDerived;
    auto snapshot = freezer.capture(captured);
    REQUIRE(snapshot.rowCount == 1);
    auto page = snapshot.browsePort->page(captured);
    REQUIRE(page.totalRows == snapshot.rowCount);
    REQUIRE(page.rows.front().valueOf("qtd_derivadas") == "2");
    captured.advancedFilters.derivationMode = domain::DerivationFilterMode::HasDerived;
    REQUIRE(snapshot.browsePort->count(captured) == 1);
    captured.columnFilters["descricao_ssa"] = "absent";
    REQUIRE(snapshot.browsePort->count(captured) == 0);
    captured.columnFilters.clear();
    captured.advancedFilters = {};
    REQUIRE(snapshot.browsePort->count(captured) == 1);
    {
        SqliteConnection live(fixture.path, SqliteOpenMode::ReadWrite);
        executeSqlScript(live.handle(), "DELETE FROM ssa_table WHERE id IN (134,135)");
    }
    captured.advancedFilters.derivationMode = domain::DerivationFilterMode::ClosedDerived;
    REQUIRE(snapshot.browsePort->count(captured) == 1);
    REQUIRE(snapshot.browsePort->page(captured).rows.front().valueOf("qtd_derivadas") == "2");
}

TEST_CASE("Frozen cleared filters never escape a filtered buffer and empty stays empty",
          "[infra][frozen]") {
    Fixture fixture;
    SqliteFrozenSearchPort freezer(fixture.path, fixture.live, fixture.work);
    auto captured = request();
    captured.columnFilters["numero_ssa"] = "$0";
    const auto expected = fixture.live->count(captured);
    auto snapshot = freezer.capture(captured);
    REQUIRE(expected == 13);
    REQUIRE(snapshot.browsePort->count(captured) == expected);
    captured.columnFilters.clear();
    REQUIRE(snapshot.browsePort->count(captured) == expected);
    captured.searchText = "no such value";
    auto empty = freezer.capture(captured);
    captured.searchText.clear();
    REQUIRE(empty.rowCount == 0);
    REQUIRE(empty.browsePort->count(captured) == 0);
}

TEST_CASE("Frozen capture cancellation removes partial files", "[infra][frozen]") {
    Fixture fixture;
    SqliteFrozenSearchPort freezer(fixture.path, fixture.live, fixture.work);
    std::stop_source stop;
    stop.request_stop();
    REQUIRE_THROWS(freezer.capture(request(), stop.get_token()));
    const auto snapshot = freezer.capture(request());
    REQUIRE(std::distance(std::filesystem::directory_iterator(snapshot.temporaryPath.parent_path()),
                          std::filesystem::directory_iterator{}) == 1);
}

TEST_CASE("Frozen capture survives its work folder being cleaned during the session",
          "[infra][frozen]") {
    Fixture fixture;
    SqliteFrozenSearchPort freezer(fixture.path, fixture.live, fixture.work);
    auto folder = freezer.capture(request()).temporaryPath.parent_path();
    REQUIRE(folder.parent_path() == fixture.work);
    std::filesystem::remove_all(folder);
    REQUIRE_FALSE(std::filesystem::exists(folder));
    const auto snapshot = freezer.capture(request());
    REQUIRE(snapshot.rowCount == 135);
    REQUIRE(snapshot.temporaryPath.parent_path() == folder);
}

TEST_CASE("Frozen work root drops folders of crashed instances and keeps live ones",
          "[infra][frozen]") {
    Fixture fixture;
    SqliteFrozenSearchPort live(fixture.path, fixture.live, fixture.work);
    const auto liveSnapshot = live.capture(request());
    const QDir root(qt::toQString(fixture.work));
    REQUIRE(root.mkpath("frozen-search-crashed-1"));
    writeCrashedOwnerLock(root.filePath("frozen-search-crashed.lock"));

    SqliteFrozenSearchPort next(fixture.path, fixture.live, fixture.work);

    REQUIRE_FALSE(root.exists("frozen-search-crashed-1"));
    REQUIRE_FALSE(root.exists("frozen-search-crashed.lock"));
    REQUIRE(std::filesystem::exists(liveSnapshot.temporaryPath));
    REQUIRE(live.capture(request()).rowCount == 135);
    REQUIRE(next.capture(request()).rowCount == 135);
}

TEST_CASE("Frozen orphan cleanup never follows a directory link out of the work root",
          "[infra][frozen]") {
    Fixture fixture;
    const auto outside = qt::toFileSystemPath(fixture.directory.filePath("outside"));
    std::filesystem::create_directories(outside);
    std::filesystem::create_directories(fixture.work);
    QFile kept(qt::toQString(outside / "kept.txt"));
    REQUIRE(kept.open(QIODevice::WriteOnly));
    kept.close();
    std::error_code linkError;
    std::filesystem::create_directory_symlink(outside, fixture.work / "frozen-search-crashed-1",
                                              linkError);
    if (linkError) {
        SKIP("Directory symlinks unavailable: " << linkError.message());
    }
    writeCrashedOwnerLock(qt::toQString(fixture.work / "frozen-search-crashed.lock"));

    SqliteFrozenSearchPort freezer(fixture.path, fixture.live, fixture.work);

    REQUIRE(std::filesystem::exists(outside / "kept.txt"));
}

TEST_CASE("Frozen capture benchmark on explicitly supplied database copy",
          "[infra][frozen][!benchmark]") {
    const auto path = qEnvironmentVariable("SSA_FROZEN_BENCHMARK_DB");
    if (path.isEmpty()) {
        SKIP("Set SSA_FROZEN_BENCHMARK_DB to an SQLite backup copy");
    }
    const auto database = qt::toFileSystemPath(path);
    const auto live = std::make_shared<query::SsaQueryService>(
        std::make_shared<SqliteSsaRepository>(database, false));
    QTemporaryDir work;
    SqliteFrozenSearchPort freezer(database, live, qt::toFileSystemPath(work.path()));
    for (const bool filtered : {true, false}) {
        auto selected = request();
        if (filtered) {
            selected.columnFilters["numero_ssa"] = "$0";
        }
        const auto snapshot = freezer.capture(selected);
        std::cout << "P34 capture " << (filtered ? "suffix0" : "full")
                  << ": rows=" << snapshot.rowCount << " ms=" << snapshot.captureDuration.count()
                  << " MB=" << static_cast<double>(snapshot.fileBytes) / 1000000.0 << '\n';
        REQUIRE(snapshot.browsePort->count(selected) == snapshot.rowCount);
    }
}
