// Catch2 tests of SQLite connections: query-only reads, runtime version, transactions.
#include "infra/sqlite/SqliteConnection.h"

#include "ports/OperationError.h"

#include <QScopeGuard>
#include <QStringList>
#include <QTemporaryDir>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <atomic>
#include <chrono>
#include <exception>
#include <filesystem>
#include <optional>
#include <stop_token>
#include <string_view>
#include <system_error>
#include <thread>
#include <vector>

namespace {

    std::filesystem::path createDatabase(const QTemporaryDir& directory) {
        const auto path = std::filesystem::path{directory.path().toStdString()} / "query.sqlite";
        const ssa::infra::sqlite::SqliteConnection writer(
            path, ssa::infra::sqlite::SqliteOpenMode::ReadWriteCreate);
        REQUIRE(sqlite3_exec(writer.handle(),
                             "PRAGMA journal_mode=DELETE;"
                             "CREATE TABLE state(value TEXT NOT NULL);"
                             "INSERT INTO state VALUES('kept');",
                             nullptr, nullptr, nullptr) == SQLITE_OK);
        return path;
    }

} // namespace

TEST_CASE("sqlite query-only connection reads and rejects writes") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = createDatabase(directory);
    const ssa::infra::sqlite::SqliteConnection reader(path);

    ssa::infra::sqlite::SqliteStatement value(reader.handle(), "SELECT value FROM state");
    REQUIRE(value.step());
    REQUIRE(value.columnText(0) == "kept");
    REQUIRE(sqlite3_exec(reader.handle(), "INSERT INTO state VALUES('lost')", nullptr, nullptr,
                         nullptr) == SQLITE_READONLY);
}

TEST_CASE("sqlite runtime library matches the compiled header") {
    CHECK(std::string_view{sqlite3_libversion()} == SQLITE_VERSION);
    CHECK(std::string_view{sqlite3_sourceid()} == SQLITE_SOURCE_ID);
}

// Regression: the macOS system SQLite failed BEGIN IMMEDIATE with SQLITE_IOERR_LOCK (EBADF)
// in about one of three attempts while read-only connections opened and closed the same file.
// ReadOnly readers (database validation, backup source) prove the linked library is not that one.
TEST_CASE("sqlite write transaction begins while readers open and close") {
    const auto readerMode = GENERATE(ssa::infra::sqlite::SqliteOpenMode::QueryOnly,
                                     ssa::infra::sqlite::SqliteOpenMode::ReadOnly);
    CAPTURE(static_cast<int>(readerMode));
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = createDatabase(directory);
    std::atomic_bool stop{false};
    std::atomic_int readerFailures{0};
    std::vector<std::jthread> readers;
    readers.reserve(4);
    for (int index = 0; index < 4; ++index) {
        readers.emplace_back([&] {
            while (!stop.load()) {
                try {
                    const ssa::infra::sqlite::SqliteConnection reader(path, readerMode);
                    ssa::infra::sqlite::SqliteStatement count(reader.handle(),
                                                              "SELECT COUNT(*) FROM state");
                    if (!count.step()) {
                        readerFailures.fetch_add(1);
                    }
                } catch (const std::exception&) {
                    readerFailures.fetch_add(1);
                }
            }
        });
    }

    int writeFailures = 0;
    for (int attempt = 0; attempt < 300; ++attempt) {
        try {
            const ssa::infra::sqlite::SqliteConnection writer(
                path, ssa::infra::sqlite::SqliteOpenMode::ReadWrite);
            ssa::infra::sqlite::SqliteWriteTransaction transaction(writer.handle());
            transaction.commit();
        } catch (const std::exception& error) {
            if (writeFailures == 0) {
                UNSCOPED_INFO("first write failure: " << error.what());
            }
            ++writeFailures;
        }
    }
    stop.store(true);
    readers.clear();

    CHECK(readerFailures.load() == 0);
    CHECK(writeFailures == 0);
}

// Audit 2026-12-10, item 3: the program uses no shared cache, so SQLITE_LOCKED comes from the same
// connection (a statement still reading the table), a bug of the program and not another program
// holding the file; only SQLITE_BUSY reads as the database in use.
TEST_CASE("only a lock held by another connection reads as the database in use") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = createDatabase(directory);
    using ssa::infra::sqlite::SqliteConnection;
    using ssa::infra::sqlite::SqliteOpenMode;
    using ssa::infra::sqlite::SqliteStatement;
    const SqliteConnection connection(path, SqliteOpenMode::ReadWrite,
                                      std::chrono::milliseconds{0});
    const auto failure =
        [](SqliteStatement& statement) -> std::optional<ssa::ports::OperationError> {
        try {
            statement.executeAndReset();
        } catch (const ssa::ports::OperationError& error) {
            return error;
        }
        return std::nullopt;
    };
    {
        SqliteStatement reading(connection.handle(), "SELECT value FROM state");
        REQUIRE(reading.step());
        SqliteStatement drop(connection.handle(), "DROP TABLE state");
        const auto locked = failure(drop);
        REQUIRE(locked.has_value());
        CHECK((locked->nativeCode() & 0xFF) == SQLITE_LOCKED);
        CHECK_FALSE(ssa::infra::sqlite::isDatabaseLocked(*locked));
    }
    const SqliteConnection other(path, SqliteOpenMode::ReadWrite);
    REQUIRE(sqlite3_exec(other.handle(), "BEGIN IMMEDIATE", nullptr, nullptr, nullptr) ==
            SQLITE_OK);
    SqliteStatement insert(connection.handle(), "INSERT INTO state VALUES('later')");
    const auto busy = failure(insert);
    REQUIRE(busy.has_value());
    CHECK((busy->nativeCode() & 0xFF) == SQLITE_BUSY);
    CHECK(ssa::infra::sqlite::isDatabaseLocked(*busy));
    REQUIRE(sqlite3_exec(other.handle(), "ROLLBACK", nullptr, nullptr, nullptr) == SQLITE_OK);
}

TEST_CASE("sqlite read transaction rolls back on destruction") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = std::filesystem::path{directory.path().toStdString()} / "read.sqlite";
    ssa::infra::sqlite::SqliteConnection connection(
        path, ssa::infra::sqlite::SqliteOpenMode::ReadWriteCreate);

    {
        const ssa::infra::sqlite::SqliteReadTransaction transaction(connection.handle());
        CHECK(transaction.active());
        CHECK(sqlite3_get_autocommit(connection.handle()) == 0);
    }

    CHECK(sqlite3_get_autocommit(connection.handle()) != 0);
}

// Review 2026-12-24: SQLite ends by itself the transaction of an interrupted INSERT, UPDATE or
// DELETE. The ROLLBACK that followed failed with "no transaction is active", so a canceled import
// or cleanup was reported as a failure.
TEST_CASE("sqlite write transaction that SQLite already ended rolls back without an error") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = createDatabase(directory);
    const ssa::infra::sqlite::SqliteConnection connection(
        path, ssa::infra::sqlite::SqliteOpenMode::ReadWrite);
    const auto interruptedInsert = [&connection] {
        // Prepared before the handler: SQLite also calls it while it prepares, and a statement
        // that never ran leaves the transaction open.
        sqlite3_stmt* insert = nullptr;
        REQUIRE(sqlite3_prepare_v2(connection.handle(),
                                   "INSERT INTO state SELECT value || '2' FROM state", -1, &insert,
                                   nullptr) == SQLITE_OK);
        // What the progress handler of a canceled operation answers.
        sqlite3_progress_handler(connection.handle(), 1, [](void*) { return 1; }, nullptr);
        const int rc = sqlite3_step(insert);
        sqlite3_progress_handler(connection.handle(), 0, nullptr, nullptr);
        sqlite3_finalize(insert);
        return rc;
    };
    static QStringList reported;
    reported.clear();
    const auto previous =
        qInstallMessageHandler([](QtMsgType, const QMessageLogContext&, const QString& text) {
            if (text.startsWith("sqlite write transaction")) {
                reported << text;
            }
        });
    const auto restore = qScopeGuard([previous] { qInstallMessageHandler(previous); });

    {
        ssa::infra::sqlite::SqliteWriteTransaction transaction(connection.handle());
        REQUIRE(interruptedInsert() == SQLITE_INTERRUPT);
        REQUIRE(sqlite3_get_autocommit(connection.handle()) != 0);
        CHECK_NOTHROW(transaction.rollback());
        CHECK_FALSE(transaction.active());
    }
    {
        const ssa::infra::sqlite::SqliteWriteTransaction transaction(connection.handle());
        REQUIRE(interruptedInsert() == SQLITE_INTERRUPT);
    } // the destructor has nothing to roll back either
    CHECK(reported.isEmpty());

    ssa::infra::sqlite::SqliteStatement count(connection.handle(), "SELECT COUNT(*) FROM state");
    REQUIRE(count.step());
    CHECK(count.columnInt64(0) == 1);
}

TEST_CASE("sqlite read transaction keeps one WAL snapshot until commit") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = std::filesystem::path{directory.path().toStdString()} / "snapshot.sqlite";
    ssa::infra::sqlite::SqliteConnection writer(
        path, ssa::infra::sqlite::SqliteOpenMode::ReadWriteCreate);
    REQUIRE(sqlite3_exec(writer.handle(),
                         "PRAGMA journal_mode=WAL;"
                         "CREATE TABLE state(value TEXT NOT NULL);"
                         "INSERT INTO state VALUES('before');"
                         "PRAGMA user_version=1;",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    ssa::infra::sqlite::SqliteConnection reader(path, ssa::infra::sqlite::SqliteOpenMode::ReadOnly);

    ssa::infra::sqlite::SqliteReadTransaction transaction(reader.handle());
    {
        ssa::infra::sqlite::SqliteStatement version(reader.handle(), "PRAGMA user_version");
        REQUIRE(version.step());
        REQUIRE(version.columnInt64(0) == 1);
    }
    REQUIRE(sqlite3_exec(writer.handle(),
                         "BEGIN IMMEDIATE;"
                         "UPDATE state SET value='after';"
                         "PRAGMA user_version=2;"
                         "COMMIT;",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    {
        ssa::infra::sqlite::SqliteStatement version(reader.handle(), "PRAGMA user_version");
        REQUIRE(version.step());
        REQUIRE(version.columnInt64(0) == 1);
        ssa::infra::sqlite::SqliteStatement value(reader.handle(), "SELECT value FROM state");
        REQUIRE(value.step());
        REQUIRE(value.columnText(0) == "before");
    }

    transaction.commit();
    ssa::infra::sqlite::SqliteStatement version(reader.handle(), "PRAGMA user_version");
    REQUIRE(version.step());
    REQUIRE(version.columnInt64(0) == 2);
    ssa::infra::sqlite::SqliteStatement value(reader.handle(), "SELECT value FROM state");
    REQUIRE(value.step());
    REQUIRE(value.columnText(0) == "after");
}
