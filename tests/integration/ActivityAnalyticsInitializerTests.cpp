// Catch2 tests of the analytics initializer: baseline snapshot, metadata, rollback, write lock.
#include "infra/sqlite/SqliteActivityAnalyticsInitializer.h"

#include "infra/sqlite/SqliteDatabaseWriteLock.h"
#include "infra/sqlite/SqliteMaintenancePort.h"
#include "ports/OperationError.h"

#include <QTemporaryDir>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <sqlite3.h>

#include <chrono>
#include <filesystem>
#include <future>
#include <memory>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <system_error>
#include <thread>

namespace {

    void execute(sqlite3* db, const std::string& sql) {
        char* error = nullptr;
        const int result = sqlite3_exec(db, sql.c_str(), nullptr, nullptr, &error);
        const std::string detail = error == nullptr ? std::string{} : std::string{error};
        sqlite3_free(error);
        if (result != SQLITE_OK) {
            throw std::runtime_error(detail);
        }
    }

    long long scalarInt(sqlite3* db, const std::string& sql) {
        sqlite3_stmt* statement = nullptr;
        REQUIRE(sqlite3_prepare_v2(db, sql.c_str(), -1, &statement, nullptr) == SQLITE_OK);
        REQUIRE(sqlite3_step(statement) == SQLITE_ROW);
        const auto value = sqlite3_column_int64(statement, 0);
        REQUIRE(sqlite3_finalize(statement) == SQLITE_OK);
        return value;
    }

    std::string scalarText(sqlite3* db, const std::string& sql) {
        sqlite3_stmt* statement = nullptr;
        REQUIRE(sqlite3_prepare_v2(db, sql.c_str(), -1, &statement, nullptr) == SQLITE_OK);
        REQUIRE(sqlite3_step(statement) == SQLITE_ROW);
        const auto* text = reinterpret_cast<const char*>(sqlite3_column_text(statement, 0));
        const std::string value = text == nullptr ? std::string{} : std::string{text};
        REQUIRE(sqlite3_finalize(statement) == SQLITE_OK);
        return value;
    }

    std::filesystem::path createFixture(const QTemporaryDir& directory, const std::string& name) {
        const auto path = std::filesystem::path{directory.path().toStdString()} / name;
        sqlite3* db = nullptr;
        REQUIRE(sqlite3_open(path.string().c_str(), &db) == SQLITE_OK);
        execute(db, "CREATE TABLE ssa_table("
                    "numero_ssa TEXT, situacao TEXT, setor_executor TEXT, "
                    "setor_emissor TEXT, semana_cadastro INTEGER, semana_executada INTEGER, "
                    "solicitante TEXT, "
                    "responsavel_programacao TEXT, responsavel_execucao TEXT, "
                    "data_limite TEXT, status_execucao_prazo TEXT)");
        execute(db, "INSERT INTO ssa_table VALUES"
                    "('202600001','SPG','SMIN-A','SMIN',202601,202602,'Sol A','Plan A','Exec A',"
                    "'2026-02-05','Dentro do Prazo'),"
                    "('202600002','APG','SMIN-B','SMIN',202552,202553,'Sol B','Plan B','Exec B',"
                    "'2026-01-31','Fora de Prazo')");
        REQUIRE(sqlite3_close(db) == SQLITE_OK);
        return path;
    }

    sqlite3* openReadWrite(const std::filesystem::path& path) {
        sqlite3* db = nullptr;
        REQUIRE(sqlite3_open(path.string().c_str(), &db) == SQLITE_OK);
        ssa::infra::sqlite::SqliteActivityAnalyticsProjection::attachSidecar(db);
        return db;
    }

} // namespace

TEST_CASE("activity analytics initializer creates one baseline snapshot") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = createFixture(directory, "ssas.db");

    const auto first = ssa::infra::sqlite::SqliteActivityAnalyticsInitializer::initialize(
        path, 202605, "2026-02-01");

    CHECK(first.changed);
    CHECK(first.snapshotMetrics == 6);
    sqlite3* db = openReadWrite(path);
    CHECK(scalarInt(db, "SELECT COUNT(*) FROM activity_analytics_snapshot "
                        "WHERE dataset='SSA' AND observed_iso_week=202605") == 6);
    const auto fingerprint = scalarText(
        db, "SELECT source_fingerprint FROM activity_analytics_snapshot WHERE metric='pending'");
    CHECK(fingerprint.size() == 16);
    CHECK(scalarText(db, "SELECT source_revision FROM activity_analytics_snapshot "
                         "WHERE metric='pending'") == "baseline-" + fingerprint);
    execute(db, "INSERT INTO ssa_table VALUES"
                "('202600003','APL','SMIN-C','SMIN',202602,202603,'Sol C','Plan C','Exec C',"
                "'2026-02-07','Dentro do Prazo')");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    const auto repeated = ssa::infra::sqlite::SqliteActivityAnalyticsInitializer::initialize(
        path, 202606, "2026-02-08");

    CHECK_FALSE(repeated.changed);
    CHECK(repeated.snapshotMetrics == 0);
    db = openReadWrite(path);
    CHECK(scalarInt(db, "SELECT COUNT(*) FROM activity_analytics_snapshot WHERE dataset='SSA'") ==
          6);
    CHECK(scalarInt(db, "SELECT COUNT(*) FROM activity_analytics_snapshot "
                        "WHERE dataset='SSA' AND observed_iso_week=202606") == 0);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("activity analytics initializer validates metadata and the complete metric set") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = createFixture(directory, "ssas.db");
    REQUIRE(ssa::infra::sqlite::SqliteActivityAnalyticsInitializer::initialize(path, 202605,
                                                                               "2026-02-01")
                .changed);

    SECTION("older schema with history restarts from the current week") {
        // Version 1 filed requesters under the executing sector; its weeks cannot be fixed.
        sqlite3* db = openReadWrite(path);
        execute(db, "INSERT INTO activity_analytics_snapshot SELECT dataset, 202604, metric, "
                    "source_revision, source_fingerprint, '2026-01-25', captured_at, complete, "
                    "reason FROM activity_analytics_snapshot WHERE observed_iso_week=202605");
        execute(db, "UPDATE activity_analytics_meta SET schema_version=1, "
                    "baseline_iso_week=202604, warning_window_days=14 WHERE dataset='SSA'");
        REQUIRE(sqlite3_close(db) == SQLITE_OK);

        const auto reset = ssa::infra::sqlite::SqliteActivityAnalyticsInitializer::initialize(
            path, 202606, "2026-02-08");

        CHECK(reset.changed);
        CHECK(reset.snapshotMetrics == 6);
        db = openReadWrite(path);
        CHECK(scalarInt(db, "SELECT schema_version FROM activity_analytics_meta "
                            "WHERE dataset='SSA'") == 2);
        CHECK(scalarInt(db, "SELECT baseline_iso_week FROM activity_analytics_meta "
                            "WHERE dataset='SSA'") == 202606);
        // The user's warning window survives the history reset.
        CHECK(scalarInt(db, "SELECT warning_window_days FROM activity_analytics_meta "
                            "WHERE dataset='SSA'") == 14);
        CHECK(scalarInt(db, "SELECT COUNT(DISTINCT observed_iso_week) FROM "
                            "activity_analytics_snapshot WHERE dataset='SSA'") == 1);
        CHECK(scalarInt(db, "SELECT COUNT(*) FROM activity_analytics_point "
                            "WHERE observed_iso_week<>202606") == 0);
        CHECK(scalarInt(db, "SELECT COUNT(*) FROM activity_analytics_point "
                            "WHERE observed_iso_week=202606") > 0);
        REQUIRE(sqlite3_close(db) == SQLITE_OK);
    }

    SECTION("corrupt historical metric set") {
        sqlite3* db = openReadWrite(path);
        execute(db, "INSERT INTO activity_analytics_snapshot(dataset, observed_iso_week, metric, "
                    "source_revision, source_fingerprint, observed_date, complete, reason) "
                    "SELECT dataset, 202606, metric, source_revision, source_fingerprint, "
                    "'2026-02-08', complete, reason FROM activity_analytics_snapshot "
                    "WHERE dataset='SSA' AND observed_iso_week=202605");
        execute(db, "UPDATE activity_analytics_snapshot SET metric='legacy_metric' "
                    "WHERE dataset='SSA' AND observed_iso_week=202606 "
                    "AND metric='pending_deadline'");
        REQUIRE(sqlite3_close(db) == SQLITE_OK);

        REQUIRE_THROWS_AS(ssa::infra::sqlite::SqliteActivityAnalyticsInitializer::initialize(
                              path, 202605, "2026-02-01"),
                          ssa::ports::OperationError);
        db = openReadWrite(path);
        CHECK(scalarInt(db, "SELECT COUNT(*) FROM activity_analytics_snapshot "
                            "WHERE dataset='SSA' AND observed_iso_week=202605") == 6);
        CHECK(scalarInt(db, "SELECT COUNT(*) FROM activity_analytics_snapshot "
                            "WHERE dataset='SSA' AND observed_iso_week=202606") == 6);
        CHECK(scalarInt(db, "SELECT COUNT(*) FROM activity_analytics_snapshot "
                            "WHERE dataset='SSA' AND metric='legacy_metric'") == 1);
        REQUIRE(sqlite3_close(db) == SQLITE_OK);
    }

    SECTION("current observed date repairs while preserving history") {
        sqlite3* db = openReadWrite(path);
        execute(db, "INSERT INTO activity_analytics_snapshot(dataset, observed_iso_week, metric, "
                    "source_revision, source_fingerprint, observed_date, complete, reason) "
                    "SELECT dataset, 202604, metric, source_revision, source_fingerprint, "
                    "'2026-01-25', complete, reason FROM activity_analytics_snapshot "
                    "WHERE dataset='SSA' AND observed_iso_week=202605");
        execute(db,
                "INSERT INTO activity_analytics_point(dataset, observed_iso_week, metric, "
                "division, sector, person_role, person, registration_iso_week, "
                "deadline_source_state, deadline_offset_days, count) "
                "SELECT dataset, 202604, metric, division, sector, person_role, person, "
                "registration_iso_week, deadline_source_state, deadline_offset_days, count "
                "FROM activity_analytics_point WHERE dataset='SSA' AND observed_iso_week=202605");
        execute(db, "UPDATE activity_analytics_meta SET baseline_iso_week=202604 "
                    "WHERE dataset='SSA'; UPDATE activity_analytics_snapshot "
                    "SET observed_date='2026-01-25' WHERE dataset='SSA' "
                    "AND observed_iso_week=202605");
        REQUIRE(sqlite3_close(db) == SQLITE_OK);

        const auto repaired = ssa::infra::sqlite::SqliteActivityAnalyticsInitializer::initialize(
            path, 202605, "2026-02-01");

        CHECK(repaired.changed);
        db = openReadWrite(path);
        CHECK(scalarInt(db, "SELECT COUNT(*) FROM activity_analytics_snapshot "
                            "WHERE dataset='SSA' AND observed_iso_week=202604") == 6);
        CHECK(scalarText(db, "SELECT observed_date FROM activity_analytics_snapshot "
                             "WHERE dataset='SSA' AND observed_iso_week=202605 LIMIT 1") ==
              "2026-02-01");
        REQUIRE(sqlite3_close(db) == SQLITE_OK);
    }

    SECTION("current repair preserves a valid warning window") {
        sqlite3* db = openReadWrite(path);
        execute(db, "UPDATE activity_analytics_meta SET warning_window_days=14 "
                    "WHERE dataset='SSA'; UPDATE activity_analytics_snapshot "
                    "SET observed_date='2026-01-25' WHERE dataset='SSA' "
                    "AND observed_iso_week=202605");
        REQUIRE(sqlite3_close(db) == SQLITE_OK);

        const auto repaired = ssa::infra::sqlite::SqliteActivityAnalyticsInitializer::initialize(
            path, 202605, "2026-02-01");

        CHECK(repaired.changed);
        db = openReadWrite(path);
        CHECK(scalarText(db, "SELECT TYPEOF(warning_window_days) "
                             "FROM activity_analytics_meta WHERE dataset='SSA'") == "integer");
        CHECK(scalarInt(db, "SELECT warning_window_days FROM activity_analytics_meta "
                            "WHERE dataset='SSA'") == 14);
        REQUIRE(sqlite3_close(db) == SQLITE_OK);
    }
}

TEST_CASE("activity analytics initializer moves tables an older build kept in main") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = createFixture(directory, "ssas.db");
    REQUIRE(ssa::infra::sqlite::SqliteActivityAnalyticsInitializer::initialize(path, 202605,
                                                                               "2026-02-01")
                .changed);
    sqlite3* db = openReadWrite(path);
    const auto points = scalarInt(db, "SELECT COUNT(*) FROM activity_analytics_point");
    REQUIRE(points > 0);
    for (const std::string table :
         {"activity_analytics_meta", "activity_analytics_snapshot", "activity_analytics_point"}) {
        execute(db, "CREATE TABLE main." + table + " AS SELECT * FROM analytics." + table);
    }
    execute(db, "CREATE INDEX main.idx_activity_analytics_point_lookup ON "
                "activity_analytics_point(dataset, metric, observed_iso_week)");
    execute(db, std::string{
                    ssa::infra::sqlite::SqliteActivityAnalyticsProjection::kDropSidecarTablesSql});
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
    REQUIRE(std::filesystem::remove(
        ssa::infra::sqlite::SqliteActivityAnalyticsProjection::sidecarPath(path)));

    const auto migrated = ssa::infra::sqlite::SqliteActivityAnalyticsInitializer::initialize(
        path, 202605, "2026-02-01");

    // P137 (owner 2026-12-01: SCC closed and one recapture). Turning this CHECK_FALSE into CHECK
    // was a Claude choice 2026-12-01, not asked to the owner: tables an older build kept in main
    // carry no pending rule, so their current week is captured once more after the move.
    CHECK(migrated.changed);
    db = openReadWrite(path);
    CHECK(scalarInt(db, "SELECT COUNT(*) FROM main.sqlite_master "
                        "WHERE name LIKE '%activity_analytics%'") == 0);
    CHECK(scalarInt(db, "SELECT COUNT(*) FROM analytics.activity_analytics_point") == points);
    CHECK(scalarInt(db, "SELECT COUNT(*) FROM analytics.activity_analytics_snapshot") == 6);
    CHECK(scalarInt(db, "SELECT COUNT(*) FROM analytics.sqlite_master WHERE type='index' "
                        "AND name LIKE 'idx_activity_analytics_point_%'") == 2);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("activity analytics initializer honors cancellation before mutation") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = createFixture(directory, "ssas.db");
    std::stop_source stopSource;
    stopSource.request_stop();

    REQUIRE_THROWS_AS(ssa::infra::sqlite::SqliteActivityAnalyticsInitializer::initialize(
                          path, 202605, "2026-02-01", stopSource.get_token()),
                      std::system_error);

    sqlite3* db = openReadWrite(path);
    CHECK(scalarInt(db, "SELECT COUNT(*) FROM analytics.sqlite_master "
                        "WHERE type='table' AND name LIKE 'activity_analytics_%'") == 0);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("activity analytics initializer rolls projection failure back") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = createFixture(directory, "ssas.db");
    sqlite3* db = openReadWrite(path);
    execute(db, "CREATE TABLE analytics.activity_analytics_point(id INTEGER PRIMARY KEY)");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    REQUIRE_THROWS_AS(ssa::infra::sqlite::SqliteActivityAnalyticsInitializer::initialize(
                          path, 202605, "2026-02-01"),
                      ssa::ports::OperationError);

    db = openReadWrite(path);
    CHECK(scalarInt(db, "SELECT COUNT(*) FROM analytics.sqlite_master "
                        "WHERE type='table' AND name='activity_analytics_point'") == 1);
    CHECK(scalarInt(db, "SELECT COUNT(*) FROM analytics.sqlite_master "
                        "WHERE type='table' AND name='activity_analytics_meta'") == 0);
    CHECK(scalarInt(db, "SELECT COUNT(*) FROM analytics.sqlite_master "
                        "WHERE type='table' AND name='activity_analytics_snapshot'") == 0);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("activity analytics initializer requires the database write lock") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = createFixture(directory, "ssas.db");
    const ssa::infra::sqlite::SqliteDatabaseWriteLock heldLock(path);
    REQUIRE(heldLock.acquired());

    REQUIRE_THROWS_AS(ssa::infra::sqlite::SqliteActivityAnalyticsInitializer::initialize(
                          path, 202605, "2026-02-01"),
                      ssa::ports::OperationError);

    sqlite3* db = openReadWrite(path);
    CHECK(scalarInt(db, "SELECT COUNT(*) FROM analytics.sqlite_master "
                        "WHERE type='table' AND name LIKE 'activity_analytics_%'") == 0);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

// Review of lot 3 (2026-12-04): at startup a writer of the same program can hold the lock for a
// moment; the preparation on its worker waits for it instead of closing the analytics.
TEST_CASE("activity analytics preparation waits for a write lock held for a moment") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = createFixture(directory, "ssas.db");
    auto heldLock = std::make_unique<ssa::infra::sqlite::SqliteDatabaseWriteLock>(path);
    REQUIRE(heldLock->acquired());
    std::thread holder([&heldLock] {
        std::this_thread::sleep_for(std::chrono::milliseconds{400});
        heldLock.reset();
    });

    const ssa::infra::sqlite::SqliteActivityAnalyticsInitializer preparation(path, 202605,
                                                                             "2026-02-01");
    // The lock is held when prepare starts: without the wait, initialize throws at once.
    REQUIRE_NOTHROW(preparation.prepare({}));
    holder.join();
}

// cubic review of PR #22: a lock held through the whole wait leaves the analytics unprepared,
// nothing written, and false lets the caller try again later.
TEST_CASE("activity analytics preparation gives up without writing when the lock stays held") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = createFixture(directory, "ssas.db");
    const ssa::infra::sqlite::SqliteDatabaseWriteLock heldLock(path);
    REQUIRE(heldLock.acquired());
    const ssa::infra::sqlite::SqliteActivityAnalyticsInitializer preparation(path, 202605,
                                                                             "2026-02-01");

    REQUIRE_FALSE(preparation.prepare({}));

    sqlite3* db = openReadWrite(path);
    CHECK(scalarInt(db, "SELECT COUNT(*) FROM analytics.sqlite_master "
                        "WHERE type='table' AND name LIKE 'activity_analytics_%'") == 0);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

// cubic review of PR #22: a cancel during the wait for the lock ends the preparation at once as
// canceled, with nothing written.
TEST_CASE("activity analytics preparation cancel ends the wait for a held write lock") {
    constexpr std::chrono::milliseconds kStillWaiting{50};
    constexpr std::chrono::milliseconds kCancelReach{500};
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = createFixture(directory, "ssas.db");
    const ssa::infra::sqlite::SqliteDatabaseWriteLock heldLock(path);
    REQUIRE(heldLock.acquired());
    const ssa::infra::sqlite::SqliteActivityAnalyticsInitializer preparation(path, 202605,
                                                                             "2026-02-01");
    std::stop_source stopSource;
    auto operation =
        std::async(std::launch::async, [&] { return preparation.prepare(stopSource.get_token()); });

    REQUIRE(operation.wait_for(kStillWaiting) == std::future_status::timeout);
    stopSource.request_stop();
    REQUIRE(operation.wait_for(kCancelReach) == std::future_status::ready);
    REQUIRE_THROWS_AS(operation.get(), std::system_error);

    sqlite3* db = openReadWrite(path);
    CHECK(scalarInt(db, "SELECT COUNT(*) FROM analytics.sqlite_master "
                        "WHERE type='table' AND name LIKE 'activity_analytics_%'") == 0);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

// Owner 2026-12-09: analytics locked at startup, third time ("database is locked" at the commit
// of a start that had nothing to write). The preparation reserved the main database too, so its
// COMMIT needed the exclusive lock on it and gave up after 3 s behind any list or count reading
// it. A read transaction that stays open on a file must not refuse a preparation that does not
// write that file.
TEST_CASE("startup preparation commits while readers hold the databases it does not write") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = createFixture(directory, "ssas.db");
    using ssa::infra::sqlite::SqliteActivityAnalyticsInitializer;
    // A list or count of the program: a read transaction that stays open on the main database.
    sqlite3* mainReader = nullptr;
    REQUIRE(sqlite3_open(path.string().c_str(), &mainReader) == SQLITE_OK);
    execute(mainReader, "BEGIN; SELECT COUNT(*) FROM ssa_table");

    // The first start captures the week and the second one stores the point scan: both write the
    // sidecar only, so the reader of the main database does not refuse them.
    ssa::infra::sqlite::ActivityAnalyticsCaptureResult first;
    REQUIRE_NOTHROW(first =
                        SqliteActivityAnalyticsInitializer::initialize(path, 202605, "2026-02-01"));
    CHECK(first.changed);
    REQUIRE_NOTHROW(SqliteActivityAnalyticsInitializer::initialize(path, 202605, "2026-02-01"));

    // The owner's start: the week is captured and checked, nothing to write, and both files are
    // being read.
    sqlite3* sidecarReader = nullptr;
    const auto sidecar = ssa::infra::sqlite::SqliteActivityAnalyticsProjection::sidecarPath(path);
    REQUIRE(sqlite3_open(sidecar.string().c_str(), &sidecarReader) == SQLITE_OK);
    execute(sidecarReader, "BEGIN; SELECT COUNT(*) FROM activity_analytics_point");
    ssa::infra::sqlite::ActivityAnalyticsCaptureResult sameWeek;
    REQUIRE_NOTHROW(sameWeek =
                        SqliteActivityAnalyticsInitializer::initialize(path, 202605, "2026-02-01"));
    CHECK_FALSE(sameWeek.changed);

    execute(sidecarReader, "COMMIT");
    REQUIRE(sqlite3_close(sidecarReader) == SQLITE_OK);
    execute(mainReader, "COMMIT");
    REQUIRE(sqlite3_close(mainReader) == SQLITE_OK);
    sqlite3* db = openReadWrite(path);
    CHECK(scalarInt(db, "SELECT COUNT(*) FROM analytics.activity_analytics_snapshot") == 6);
    CHECK(scalarInt(db, "SELECT COUNT(*) FROM analytics.activity_analytics_check") == 1);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

// Stress test of 2026-12-10: a reader holding the sidecar for the whole start refused the commit
// of the check row, and the analytics stayed closed for the session. The row only lets the next
// start skip the point scan; the history is valid, so the start succeeds without it and a later
// start stores it.
TEST_CASE("startup succeeds when only the check row cannot commit behind a sidecar reader") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = createFixture(directory, "ssas.db");
    using ssa::infra::sqlite::SqliteActivityAnalyticsInitializer;
    REQUIRE(SqliteActivityAnalyticsInitializer::initialize(path, 202605, "2026-02-01").changed);
    const auto checkTables = [&path] {
        sqlite3* db = openReadWrite(path);
        const auto count = scalarInt(db, "SELECT COUNT(*) FROM analytics.sqlite_master "
                                         "WHERE name='activity_analytics_check'");
        REQUIRE(sqlite3_close(db) == SQLITE_OK);
        return count;
    };
    REQUIRE(checkTables() == 0);

    sqlite3* sidecarReader = nullptr;
    const auto sidecar = ssa::infra::sqlite::SqliteActivityAnalyticsProjection::sidecarPath(path);
    REQUIRE(sqlite3_open(sidecar.string().c_str(), &sidecarReader) == SQLITE_OK);
    execute(sidecarReader, "BEGIN; SELECT COUNT(*) FROM activity_analytics_point");
    ssa::infra::sqlite::ActivityAnalyticsCaptureResult locked;
    REQUIRE_NOTHROW(locked =
                        SqliteActivityAnalyticsInitializer::initialize(path, 202605, "2026-02-01"));
    CHECK_FALSE(locked.changed);
    execute(sidecarReader, "COMMIT");
    REQUIRE(sqlite3_close(sidecarReader) == SQLITE_OK);
    CHECK(checkTables() == 0);

    REQUIRE_NOTHROW(SqliteActivityAnalyticsInitializer::initialize(path, 202605, "2026-02-01"));
    sqlite3* db = openReadWrite(path);
    CHECK(scalarInt(db, "SELECT COUNT(*) FROM analytics.activity_analytics_check") == 1);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

// Stress test of 2026-12-10: when the capture itself cannot commit behind a reader, the
// preparation writes nothing and says so, instead of closing the analytics for the session; a
// later preparation captures the week.
TEST_CASE("startup preparation that a sidecar reader keeps from committing can run again") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = createFixture(directory, "ssas.db");
    const auto sidecar = ssa::infra::sqlite::SqliteActivityAnalyticsProjection::sidecarPath(path);
    sqlite3* sidecarReader = nullptr;
    REQUIRE(sqlite3_open(sidecar.string().c_str(), &sidecarReader) == SQLITE_OK);
    execute(sidecarReader, "BEGIN; SELECT COUNT(*) FROM sqlite_master");
    const ssa::infra::sqlite::SqliteActivityAnalyticsInitializer preparation(path, 202605,
                                                                             "2026-02-01");

    bool prepared = true;
    REQUIRE_NOTHROW(prepared = preparation.prepare({}));
    CHECK_FALSE(prepared);
    execute(sidecarReader, "COMMIT");
    REQUIRE(sqlite3_close(sidecarReader) == SQLITE_OK);
    sqlite3* db = openReadWrite(path);
    CHECK(scalarInt(db, "SELECT COUNT(*) FROM analytics.sqlite_master "
                        "WHERE name LIKE 'activity_analytics_%'") == 0);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    REQUIRE_NOTHROW(prepared = preparation.prepare({}));
    CHECK(prepared);
    db = openReadWrite(path);
    CHECK(scalarInt(db, "SELECT COUNT(*) FROM analytics.activity_analytics_snapshot") == 6);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

// Audit 2026-12-10, item 1: a script (sqlite3_exec) refused by another program's write lock lost
// SQLite's result code, so the preparation failed for the session instead of reporting the
// database in use. Here the script that moves the tables an older build kept in main.
TEST_CASE("a script that moves old tables behind another writer leaves the preparation in use") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = createFixture(directory, "ssas.db");
    REQUIRE(ssa::infra::sqlite::SqliteActivityAnalyticsInitializer::initialize(path, 202605,
                                                                               "2026-02-01")
                .changed);
    sqlite3* db = openReadWrite(path);
    for (const std::string table :
         {"activity_analytics_meta", "activity_analytics_snapshot", "activity_analytics_point"}) {
        execute(db, "CREATE TABLE main." + table + " AS SELECT * FROM analytics." + table);
    }
    execute(db, std::string{
                    ssa::infra::sqlite::SqliteActivityAnalyticsProjection::kDropSidecarTablesSql});
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
    sqlite3* writer = nullptr;
    REQUIRE(sqlite3_open(path.string().c_str(), &writer) == SQLITE_OK);
    execute(writer, "BEGIN IMMEDIATE");
    const ssa::infra::sqlite::SqliteActivityAnalyticsInitializer preparation(path, 202605,
                                                                             "2026-02-01");

    bool prepared = true;
    REQUIRE_NOTHROW(prepared = preparation.prepare({}));
    CHECK_FALSE(prepared);
    execute(writer, "COMMIT");
    REQUIRE(sqlite3_close(writer) == SQLITE_OK);
    REQUIRE_NOTHROW(prepared = preparation.prepare({}));
    CHECK(prepared);
    db = openReadWrite(path);
    CHECK(scalarInt(db, "SELECT COUNT(*) FROM main.sqlite_master "
                        "WHERE name LIKE 'activity_analytics%'") == 0);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

// Audit 2026-12-10, item 1: the reset of an outdated history (dropOutdatedSchema) ran its own
// sqlite3_exec without the result code, so a writer holding the sidecar failed the preparation.
TEST_CASE("an outdated schema reset behind another writer leaves the preparation in use") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = createFixture(directory, "ssas.db");
    REQUIRE(ssa::infra::sqlite::SqliteActivityAnalyticsInitializer::initialize(path, 202605,
                                                                               "2026-02-01")
                .changed);
    sqlite3* db = openReadWrite(path);
    execute(db, "UPDATE activity_analytics_meta SET schema_version=1 WHERE dataset='SSA'");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
    const auto sidecar = ssa::infra::sqlite::SqliteActivityAnalyticsProjection::sidecarPath(path);
    sqlite3* writer = nullptr;
    REQUIRE(sqlite3_open(sidecar.string().c_str(), &writer) == SQLITE_OK);
    execute(writer, "BEGIN IMMEDIATE");
    const ssa::infra::sqlite::SqliteActivityAnalyticsInitializer preparation(path, 202605,
                                                                             "2026-02-01");

    bool prepared = true;
    REQUIRE_NOTHROW(prepared = preparation.prepare({}));
    CHECK_FALSE(prepared);
    execute(writer, "COMMIT");
    REQUIRE(sqlite3_close(writer) == SQLITE_OK);
    REQUIRE_NOTHROW(prepared = preparation.prepare({}));
    CHECK(prepared);
    db = openReadWrite(path);
    CHECK(scalarInt(db, "SELECT schema_version FROM activity_analytics_meta "
                        "WHERE dataset='SSA'") == 2);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

// Audit 2026-12-10, item 2: with a valid history only the check row was new, but its CREATE and
// INSERT ran outside the tolerance of a lock on the commit, so a writer holding the sidecar
// reported valid analytics as in use. The start succeeds without the row; a later start stores it.
TEST_CASE("valid analytics are prepared when a sidecar writer refuses only the check row") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = createFixture(directory, "ssas.db");
    using ssa::infra::sqlite::SqliteActivityAnalyticsInitializer;
    REQUIRE(SqliteActivityAnalyticsInitializer::initialize(path, 202605, "2026-02-01").changed);
    const auto sidecar = ssa::infra::sqlite::SqliteActivityAnalyticsProjection::sidecarPath(path);
    sqlite3* writer = nullptr;
    REQUIRE(sqlite3_open(sidecar.string().c_str(), &writer) == SQLITE_OK);
    execute(writer, "BEGIN IMMEDIATE");
    const SqliteActivityAnalyticsInitializer preparation(path, 202605, "2026-02-01");

    bool prepared = false;
    REQUIRE_NOTHROW(prepared = preparation.prepare({}));
    CHECK(prepared);
    execute(writer, "COMMIT");
    REQUIRE(sqlite3_close(writer) == SQLITE_OK);
    sqlite3* db = openReadWrite(path);
    CHECK(scalarInt(db, "SELECT COUNT(*) FROM analytics.sqlite_master "
                        "WHERE name='activity_analytics_check'") == 0);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    REQUIRE_NOTHROW(prepared = preparation.prepare({}));
    CHECK(prepared);
    db = openReadWrite(path);
    CHECK(scalarInt(db, "SELECT COUNT(*) FROM analytics.activity_analytics_check") == 1);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("import capture over a version 1 history restarts it and keeps the warning window") {
    // Devin review on GitLab MR !1 (2026-11-04): an import (the CLI path) captured on top of a
    // version 1 sidecar, wrote version 2 metadata and kept the old weeks, so the next startup
    // no longer saw an outdated schema and kept the wrongly filed history.
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = createFixture(directory, "ssas.db");
    REQUIRE(ssa::infra::sqlite::SqliteActivityAnalyticsInitializer::initialize(path, 202605,
                                                                               "2026-02-01")
                .changed);
    sqlite3* db = openReadWrite(path);
    execute(db, "UPDATE activity_analytics_meta SET schema_version=1, warning_window_days=14 "
                "WHERE dataset='SSA'");

    const auto result = ssa::infra::sqlite::SqliteActivityAnalyticsProjection::capture(
        db, "ssa_table",
        {.observedIsoYearWeek = 202606,
         .observedDate = "2026-02-08",
         .sourceRevision = "import-r1",
         .sourceFingerprint = "import-r1"});

    CHECK(result.changed);
    CHECK(scalarInt(db, "SELECT schema_version FROM activity_analytics_meta "
                        "WHERE dataset='SSA'") == 2);
    CHECK(scalarInt(db, "SELECT warning_window_days FROM activity_analytics_meta "
                        "WHERE dataset='SSA'") == 14);
    CHECK(scalarInt(db, "SELECT COUNT(*) FROM activity_analytics_snapshot "
                        "WHERE observed_iso_week<>202606") == 0);
    CHECK(scalarInt(db, "SELECT COUNT(*) FROM activity_analytics_point "
                        "WHERE observed_iso_week<>202606") == 0);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

// Review 2026-12-24: both database resets dropped the user's warning window with the analytics.
TEST_CASE("a database reset keeps the warning window for the next start") {
    const bool keepingHistory = GENERATE(false, true);
    CAPTURE(keepingHistory);
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = createFixture(directory, "ssas.db");
    const auto start = [&path] {
        return ssa::infra::sqlite::SqliteActivityAnalyticsInitializer::initialize(path, 202605,
                                                                                  "2026-02-01");
    };
    const auto reset = [&path, keepingHistory] {
        ssa::infra::sqlite::SqliteMaintenancePort maintenance(path);
        return (keepingHistory ? maintenance.resetDatabaseKeepingHistory()
                               : maintenance.resetDatabase())
            .status;
    };
    const std::string sidecarTables = "SELECT COUNT(*) FROM analytics.sqlite_master WHERE "
                                      "type='table' AND name LIKE 'activity_analytics_%'";

    // Without a stored window nothing is written back.
    REQUIRE(start().changed);
    REQUIRE(reset() == ssa::ports::WorkflowStatus::Succeeded);
    sqlite3* db = openReadWrite(path);
    CHECK(scalarInt(db, sidecarTables) == 0);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    REQUIRE(start().changed);
    db = openReadWrite(path);
    execute(db, "UPDATE activity_analytics_meta SET warning_window_days=14 WHERE dataset='SSA'");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
    REQUIRE(reset() == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(reset() == ssa::ports::WorkflowStatus::Succeeded); // twice before the next start
    db = openReadWrite(path);
    CHECK(scalarInt(db, sidecarTables) == 1);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
    REQUIRE(start().changed);

    db = openReadWrite(path);
    CHECK(scalarInt(db, "SELECT warning_window_days FROM activity_analytics_meta "
                        "WHERE dataset='SSA'") == 14);
    CHECK(scalarInt(db, "SELECT schema_version FROM activity_analytics_meta "
                        "WHERE dataset='SSA'") == 2);
    CHECK(scalarInt(db, "SELECT COUNT(*) FROM activity_analytics_snapshot") == 6);
    CHECK(scalarInt(db, "SELECT COUNT(*) FROM activity_analytics_point") == 0);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("P3 an import keeps a scanned history checked, so the next start does not rescan") {
    // Audit 2026-12-01 (P3): capture() left the stored scan stale, so the first start after every
    // import with new data scanned all points again on the GUI thread (1.8 s on the real copy).
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = createFixture(directory, "ssas.db");
    const auto start = [&path] {
        return ssa::infra::sqlite::SqliteActivityAnalyticsInitializer::initialize(path, 202605,
                                                                                  "2026-02-01");
    };
    const auto signature = [](sqlite3* db) {
        return scalarText(db, "SELECT active_source_revision FROM activity_analytics_meta") + "|" +
               std::to_string(scalarInt(db, "SELECT COUNT(*) FROM activity_analytics_point")) +
               "|" + std::to_string(scalarInt(db, "SELECT MAX(id) FROM activity_analytics_point"));
    };
    REQUIRE(start().changed);
    REQUIRE_FALSE(start().changed); // scans once and stores the check

    sqlite3* db = openReadWrite(path);
    execute(db, "INSERT INTO ssa_table VALUES"
                "('202600003','APL','SMIN-C','SMIN',202602,202603,'Sol C','Plan C','Exec C',"
                "'2026-02-07','Dentro do Prazo')");
    const auto before = signature(db);
    const auto imported = ssa::infra::sqlite::SqliteActivityAnalyticsProjection::capture(
        db, "ssa_table",
        {.observedIsoYearWeek = 202605,
         .observedDate = "2026-01-30",
         .sourceRevision = "import-1",
         .sourceFingerprint = "fingerprint-import-1"});
    REQUIRE(imported.changed);

    CHECK(signature(db) != before);
    CHECK(scalarText(db, "SELECT signature FROM activity_analytics_check WHERE dataset='SSA'") ==
          signature(db));
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("P137 a current week captured before SCC was closed is captured once more") {
    // Owner 2026-12-01: SCC is closed; the week an older build captured (SCC still pending) is
    // captured again at the next start of that week, once. Older weeks keep their counts.
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = createFixture(directory, "ssas.db");
    sqlite3* db = openReadWrite(path);
    execute(db, "INSERT INTO ssa_table VALUES('202600009','SCC','SMIN-C','SMIN',202601,NULL,"
                "'Sol S','Plan S','Exec S',NULL,'')");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
    const auto start = [&path] {
        return ssa::infra::sqlite::SqliteActivityAnalyticsInitializer::initialize(path, 202605,
                                                                                  "2026-02-01");
    };
    const std::string pending = "SELECT SUM(count) FROM activity_analytics_point "
                                "WHERE metric='pending' AND person_role='executor'";
    REQUIRE(start().changed);
    db = openReadWrite(path);
    REQUIRE(scalarInt(db, pending) == 2);
    // What an older build left: no stored rule, and the SCC SSA counted as pending.
    execute(db, "DROP TABLE analytics.activity_analytics_rule");
    execute(db, "UPDATE activity_analytics_point SET count=count+1 WHERE id=(SELECT MIN(id) FROM "
                "activity_analytics_point WHERE metric='pending' AND person_role='executor')");
    REQUIRE(scalarInt(db, pending) == 3);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    CHECK(start().changed);
    db = openReadWrite(path);
    CHECK(scalarInt(db, pending) == 2);
    CHECK(scalarText(db, "SELECT pending_closed FROM activity_analytics_rule "
                         "WHERE dataset='SSA'") == "'SCA', 'SCC', 'SES', 'STE'");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
    CHECK_FALSE(start().changed);
}

TEST_CASE("P137 startup recapture never overwrites a historical week when a newer week exists") {
    // Audit 2026-12-02 (C3): a history with 202604 and 202605 opened at 202604 (clock behind)
    // must never delete or rewrite historical week 202604 even when the stored rule is absent.
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = createFixture(directory, "ssas.db");
    REQUIRE(ssa::infra::sqlite::SqliteActivityAnalyticsInitializer::initialize(path, 202604,
                                                                               "2026-01-25")
                .changed);
    sqlite3* db = openReadWrite(path);
    const auto captured = ssa::infra::sqlite::SqliteActivityAnalyticsProjection::capture(
        db, "ssa_table",
        {.observedIsoYearWeek = 202605,
         .observedDate = "2026-02-01",
         .sourceRevision = "import-202605",
         .sourceFingerprint = "fingerprint-202605"});
    REQUIRE(captured.changed);
    const std::string pendingWeek4 = "SELECT SUM(count) FROM activity_analytics_point "
                                     "WHERE observed_iso_week=202604 AND metric='pending' AND "
                                     "person_role='executor'";
    const auto week4Before = scalarInt(db, pendingWeek4);
    execute(db, "DROP TABLE analytics.activity_analytics_rule");
    execute(db, "UPDATE activity_analytics_point SET count=count+1 WHERE id=(SELECT MIN(id) FROM "
                "activity_analytics_point WHERE observed_iso_week=202604 AND metric='pending' AND "
                "person_role='executor')");
    REQUIRE(scalarInt(db, pendingWeek4) == week4Before + 1);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    const auto historicalStart = ssa::infra::sqlite::SqliteActivityAnalyticsInitializer::initialize(
        path, 202604, "2026-01-25");
    CHECK_FALSE(historicalStart.changed);

    db = openReadWrite(path);
    CHECK(scalarInt(db, pendingWeek4) == week4Before + 1);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("P137 startup recapture of the newest week preserves older historical weeks") {
    // Audit 2026-12-02 (1c): when an older build captured both 202604 and 202605 without a stored
    // pending rule, opening in 202605 recaptures 202605 without SCC while keeping 202604 intact.
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = createFixture(directory, "ssas.db");
    sqlite3* db = openReadWrite(path);
    execute(db, "INSERT INTO ssa_table VALUES('202600009','SCC','SMIN-C','SMIN',202601,NULL,"
                "'Sol S','Plan S','Exec S',NULL,'')");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
    REQUIRE(ssa::infra::sqlite::SqliteActivityAnalyticsInitializer::initialize(path, 202604,
                                                                               "2026-01-25")
                .changed);
    db = openReadWrite(path);
    REQUIRE(ssa::infra::sqlite::SqliteActivityAnalyticsProjection::capture(
                db, "ssa_table",
                {.observedIsoYearWeek = 202605,
                 .observedDate = "2026-02-01",
                 .sourceRevision = "import-202605",
                 .sourceFingerprint = "fingerprint-202605"})
                .changed);
    const std::string pendingWeek4 = "SELECT SUM(count) FROM activity_analytics_point "
                                     "WHERE observed_iso_week=202604 AND metric='pending' AND "
                                     "person_role='executor'";
    const std::string pendingWeek5 = "SELECT SUM(count) FROM activity_analytics_point "
                                     "WHERE observed_iso_week=202605 AND metric='pending' AND "
                                     "person_role='executor'";
    const auto week4Before = scalarInt(db, pendingWeek4);
    REQUIRE(scalarInt(db, pendingWeek5) == 2);
    execute(db, "DROP TABLE analytics.activity_analytics_rule");
    execute(db, "UPDATE activity_analytics_point SET count=count+1 WHERE id=(SELECT MIN(id) FROM "
                "activity_analytics_point WHERE observed_iso_week=202604 AND metric='pending' AND "
                "person_role='executor')");
    execute(db, "UPDATE activity_analytics_point SET count=count+1 WHERE id=(SELECT MIN(id) FROM "
                "activity_analytics_point WHERE observed_iso_week=202605 AND metric='pending' AND "
                "person_role='executor')");
    REQUIRE(scalarInt(db, pendingWeek4) == week4Before + 1);
    REQUIRE(scalarInt(db, pendingWeek5) == 3);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    const auto recaptured = ssa::infra::sqlite::SqliteActivityAnalyticsInitializer::initialize(
        path, 202605, "2026-02-01");
    CHECK(recaptured.changed);

    db = openReadWrite(path);
    CHECK(scalarInt(db, pendingWeek5) == 2);
    CHECK(scalarInt(db, pendingWeek4) == week4Before + 1);
    CHECK(scalarInt(db, "SELECT baseline_iso_week FROM activity_analytics_meta "
                        "WHERE dataset='SSA'") == 202604);
    CHECK(scalarText(db, "SELECT pending_closed FROM activity_analytics_rule "
                         "WHERE dataset='SSA'") == "'SCA', 'SCC', 'SES', 'STE'");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    CHECK_FALSE(ssa::infra::sqlite::SqliteActivityAnalyticsInitializer::initialize(path, 202605,
                                                                                   "2026-02-01")
                    .changed);
}

TEST_CASE("P3 initialize skips full point scans after capture preserves the check signature") {
    // Audit 2026-12-02 (1b): prove the start right after an import capture trusts the stored
    // activity_analytics_check signature instead of rescanning every point row.
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = createFixture(directory, "ssas.db");
    REQUIRE(ssa::infra::sqlite::SqliteActivityAnalyticsInitializer::initialize(path, 202605,
                                                                               "2026-02-01")
                .changed);
    REQUIRE_FALSE(ssa::infra::sqlite::SqliteActivityAnalyticsInitializer::initialize(path, 202605,
                                                                                     "2026-02-01")
                      .changed);

    sqlite3* db = openReadWrite(path);
    execute(db, "INSERT INTO ssa_table VALUES('202600010','SPG','SMIN-C','SMIN',202601,NULL,"
                "'Sol X','Plan X','Exec X',NULL,'')");
    REQUIRE(ssa::infra::sqlite::SqliteActivityAnalyticsProjection::capture(
                db, "ssa_table",
                {.observedIsoYearWeek = 202605,
                 .observedDate = "2026-01-31",
                 .sourceRevision = "import-p3",
                 .sourceFingerprint = "fingerprint-p3"})
                .changed);
    const std::string checkedSignature =
        scalarText(db, "SELECT signature FROM activity_analytics_check WHERE dataset='SSA'");
    REQUIRE_FALSE(checkedSignature.empty());
    // In-place edit keeps COUNT(*), MAX(id) and active_source_revision unchanged: a rescan would
    // fail with OperationError ("division=''"), whereas a skipped scan returns Ready without error.
    execute(db, "UPDATE activity_analytics_point SET division='' "
                "WHERE id=(SELECT MIN(id) FROM activity_analytics_point)");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    const auto nextStart = ssa::infra::sqlite::SqliteActivityAnalyticsInitializer::initialize(
        path, 202605, "2026-01-31");
    CHECK_FALSE(nextStart.changed);

    db = openReadWrite(path);
    CHECK(scalarText(db, "SELECT signature FROM activity_analytics_check WHERE dataset='SSA'") ==
          checkedSignature);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("activity analytics initializer moves tables from main to sidecar without recapturing "
          "on a later week") {
    // Audit 2026-12-02 (4A): prove moveTablesOutOfMain() itself copies rows and indexes into the
    // sidecar without relying on capture() regenerating them from ssa_table.
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = createFixture(directory, "ssas.db");
    REQUIRE(ssa::infra::sqlite::SqliteActivityAnalyticsInitializer::initialize(path, 202605,
                                                                               "2026-02-01")
                .changed);
    sqlite3* db = openReadWrite(path);
    const auto points = scalarInt(db, "SELECT COUNT(*) FROM activity_analytics_point");
    REQUIRE(points > 0);
    // Distinct marker in main.* that capture() from ssa_table would never recreate.
    execute(db, "UPDATE activity_analytics_point SET count=count+7 "
                "WHERE id=(SELECT MIN(id) FROM activity_analytics_point)");
    const auto markedSum = scalarInt(db, "SELECT SUM(count) FROM activity_analytics_point");
    for (const std::string table :
         {"activity_analytics_meta", "activity_analytics_snapshot", "activity_analytics_point"}) {
        execute(db, "CREATE TABLE main." + table + " AS SELECT * FROM analytics." + table);
    }
    execute(db, "CREATE INDEX main.idx_activity_analytics_point_lookup ON "
                "activity_analytics_point(dataset, metric, observed_iso_week)");
    execute(db, std::string{
                    ssa::infra::sqlite::SqliteActivityAnalyticsProjection::kDropSidecarTablesSql});
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
    REQUIRE(std::filesystem::remove(
        ssa::infra::sqlite::SqliteActivityAnalyticsProjection::sidecarPath(path)));

    // Opening in the next week (202606) leaves 202605 untouched (no P137 recapture, no capture()).
    const auto migrated = ssa::infra::sqlite::SqliteActivityAnalyticsInitializer::initialize(
        path, 202606, "2026-02-08");
    CHECK_FALSE(migrated.changed);

    db = openReadWrite(path);
    CHECK(scalarInt(db, "SELECT COUNT(*) FROM main.sqlite_master "
                        "WHERE name LIKE '%activity_analytics%'") == 0);
    CHECK(scalarInt(db, "SELECT COUNT(*) FROM analytics.activity_analytics_point") == points);
    CHECK(scalarInt(db, "SELECT SUM(count) FROM analytics.activity_analytics_point") == markedSum);
    CHECK(scalarInt(db, "SELECT COUNT(*) FROM analytics.activity_analytics_snapshot") == 6);
    CHECK(scalarInt(db, "SELECT COUNT(*) FROM analytics.sqlite_master WHERE type='index' "
                        "AND name LIKE 'idx_activity_analytics_point_%'") == 2);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("P3 an import never marks a history the start did not scan as checked") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = createFixture(directory, "ssas.db");
    REQUIRE(ssa::infra::sqlite::SqliteActivityAnalyticsInitializer::initialize(path, 202605,
                                                                               "2026-02-01")
                .changed);

    sqlite3* db = openReadWrite(path);
    REQUIRE(ssa::infra::sqlite::SqliteActivityAnalyticsProjection::capture(
                db, "ssa_table",
                {.observedIsoYearWeek = 202605,
                 .observedDate = "2026-01-30",
                 .sourceRevision = "import-1",
                 .sourceFingerprint = "fingerprint-import-1"})
                .changed);

    CHECK(scalarInt(db, "SELECT COUNT(*) FROM analytics.sqlite_master "
                        "WHERE name='activity_analytics_check'") == 0);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("activity analytics initializer scans the points again only after they change") {
    // Startup lot ordered by the owner 2026-11-30; measure and fix are a Claude choice, not asked
    // to the owner (startup time): the two point scans took 0.5 s at every start of the real
    // database. A start that scanned a valid history stores what it scanned; a change in the
    // points (here an added row) must bring both scans back.
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = createFixture(directory, "ssas.db");
    const auto start = [&path] {
        return ssa::infra::sqlite::SqliteActivityAnalyticsInitializer::initialize(path, 202605,
                                                                                  "2026-02-01");
    };
    const auto failureOf = [&start] {
        try {
            static_cast<void>(start());
        } catch (const ssa::ports::OperationError& error) {
            return error.diagnostic();
        }
        return std::string{"no failure"};
    };
    REQUIRE(start().changed);
    sqlite3* db = openReadWrite(path);
    CHECK(scalarInt(db, "SELECT COUNT(*) FROM analytics.sqlite_master "
                        "WHERE name='activity_analytics_check'") == 0);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
    CHECK_FALSE(start().changed);
    db = openReadWrite(path);
    CHECK(scalarText(db, "SELECT signature FROM activity_analytics_check WHERE dataset='SSA'") ==
          scalarText(db, "SELECT active_source_revision FROM activity_analytics_meta") + "|" +
              std::to_string(scalarInt(db, "SELECT COUNT(*) FROM activity_analytics_point")) + "|" +
              std::to_string(scalarInt(db, "SELECT MAX(id) FROM activity_analytics_point")));
    const std::string copyFirstPoint =
        "INSERT INTO activity_analytics_point(dataset, observed_iso_week, metric, division, "
        "sector, person_role, person, registration_iso_week, deadline_source_state, "
        "deadline_offset_days, count) SELECT dataset, observed_iso_week, metric, ";

    SECTION("a duplicate point") {
        execute(db, copyFirstPoint + "division, sector, person_role, person, "
                                     "registration_iso_week, deadline_source_state, "
                                     "deadline_offset_days, count FROM activity_analytics_point "
                                     "ORDER BY id LIMIT 1");
        REQUIRE(sqlite3_close(db) == SQLITE_OK);
        CHECK(failureOf() == "activity analytics point groups contain duplicates");
    }

    SECTION("a point without division") {
        execute(db, copyFirstPoint + "'', sector, person_role, person, registration_iso_week, "
                                     "deadline_source_state, deadline_offset_days, count FROM "
                                     "activity_analytics_point ORDER BY id LIMIT 1");
        REQUIRE(sqlite3_close(db) == SQLITE_OK);
        CHECK(failureOf() == "activity analytics point content violates the projection contract");
    }

    SECTION("a database reset drops the stored scan") {
        execute(db,
                std::string{
                    ssa::infra::sqlite::SqliteActivityAnalyticsProjection::kDropSidecarTablesSql});
        CHECK(scalarInt(db, "SELECT COUNT(*) FROM analytics.sqlite_master "
                            "WHERE name LIKE 'activity_analytics_%'") == 0);
        REQUIRE(sqlite3_close(db) == SQLITE_OK);
    }
}
