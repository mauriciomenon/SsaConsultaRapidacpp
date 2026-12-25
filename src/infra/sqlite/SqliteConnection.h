// RAII wrappers over the SQLite C API: connection with open mode and busy timeout, prepared
// statement, read and write transactions, and script execution with cancellation.

#pragma once

#include "infra/sqlite/SqliteProgressHandler.h"

#include <sqlite3.h>

#include <atomic>
#include <chrono>
#include <exception>
#include <filesystem>
#include <stop_token>
#include <string>
#include <string_view>

namespace ssa::ports {
    class OperationError;
    struct WorkflowResult;
} // namespace ssa::ports

namespace ssa::infra::sqlite {

    enum class SqliteOpenMode {
        // Reads of the working database: opened read-write with PRAGMA query_only=ON.
        // The macOS system SQLite (3.54.0) fails BEGIN IMMEDIATE with SQLITE_IOERR_LOCK
        // (EBADF) while read-only descriptors of the same file open and close in the process.
        QueryOnly,
        // A file that must not be touched at all (user-selected database, backup source).
        ReadOnly,
        ReadWrite,
        ReadWriteCreate,
    };

    class SqliteConnection final {
      public:
        explicit SqliteConnection(const std::filesystem::path& dbPath,
                                  SqliteOpenMode mode = SqliteOpenMode::QueryOnly,
                                  std::chrono::milliseconds busyTimeout = kDefaultBusyWait);
        ~SqliteConnection();

        SqliteConnection(const SqliteConnection&) = delete;
        SqliteConnection& operator=(const SqliteConnection&) = delete;
        SqliteConnection(SqliteConnection&&) = delete;
        SqliteConnection& operator=(SqliteConnection&&) = delete;

        [[nodiscard]] sqlite3* handle() const noexcept;

      private:
        sqlite3* db_{nullptr};
    };

    class SqliteStatement final {
      public:
        SqliteStatement(sqlite3* db, const std::string& sql,
                        const std::atomic_bool* busyCancellationObserved = nullptr);
        ~SqliteStatement();

        SqliteStatement(const SqliteStatement&) = delete;
        SqliteStatement& operator=(const SqliteStatement&) = delete;
        SqliteStatement(SqliteStatement&&) = delete;
        SqliteStatement& operator=(SqliteStatement&&) = delete;

        void bindTextOneBased(int index, const std::string& value);
        void bindNullOneBased(int index);
        void bindInt64OneBased(int index, long long value);
        [[nodiscard]] bool step();
        void executeAndReset();
        void resetAndClearBindings();
        [[nodiscard]] sqlite3_stmt* handle() const noexcept;
        [[nodiscard]] int columnCount() const;
        [[nodiscard]] std::string columnName(int column) const;
        [[nodiscard]] std::string columnText(int column) const;
        [[nodiscard]] long long columnInt64(int column) const;

      private:
        void requireCurrentRow() const;

        sqlite3* db_{nullptr};
        sqlite3_stmt* statement_{nullptr};
        const std::atomic_bool* busyCancellationObserved_{nullptr};
        bool hasCurrentRow_ = false;
    };

    class SqliteReadTransaction final {
      public:
        explicit SqliteReadTransaction(sqlite3* db, std::stop_token stopToken = {},
                                       const std::atomic_bool* busyCancellationObserved = nullptr);
        ~SqliteReadTransaction();

        SqliteReadTransaction(const SqliteReadTransaction&) = delete;
        SqliteReadTransaction& operator=(const SqliteReadTransaction&) = delete;
        SqliteReadTransaction(SqliteReadTransaction&&) = delete;
        SqliteReadTransaction& operator=(SqliteReadTransaction&&) = delete;

        void commit();
        [[nodiscard]] bool active() const noexcept;

      private:
        sqlite3* db_{nullptr};
        std::stop_token stopToken_;
        const std::atomic_bool* busyCancellationObserved_{nullptr};
        bool active_{false};
    };

    // Owner 2026-12-09: analytics locked at startup, third time. Immediate (BEGIN IMMEDIATE)
    // reserves the main database and every attached one at once, and its COMMIT then needs the
    // exclusive lock on all of them, written or not: a reader of any of them refuses it. Deferred
    // (BEGIN) locks a database for writing at the first write to it, so its COMMIT needs the
    // exclusive lock only on the databases it wrote. Deferred is for a writer that holds
    // SqliteDatabaseWriteLock and reads one database to write another.
    enum class SqliteWriteBegin { Immediate, Deferred };

    class SqliteWriteTransaction final {
      public:
        explicit SqliteWriteTransaction(sqlite3* db,
                                        const std::atomic_bool* busyCancellationObserved = nullptr,
                                        SqliteWriteBegin begin = SqliteWriteBegin::Immediate);
        ~SqliteWriteTransaction();

        SqliteWriteTransaction(const SqliteWriteTransaction&) = delete;
        SqliteWriteTransaction& operator=(const SqliteWriteTransaction&) = delete;
        SqliteWriteTransaction(SqliteWriteTransaction&&) = delete;
        SqliteWriteTransaction& operator=(SqliteWriteTransaction&&) = delete;

        void commit();
        void rollback();
        [[nodiscard]] bool active() const noexcept;

      private:
        sqlite3* db_{nullptr};
        const std::atomic_bool* busyCancellationObserved_{nullptr};
        bool active_{false};
    };

    // True when the failing call gave up waiting for another connection that holds the file
    // (SQLITE_BUSY after the busy wait): the same work can succeed later. Audit 2026-12-10: not
    // SQLITE_LOCKED, which without a shared cache (never enabled here) comes from this same
    // connection, a statement still open, and is a bug to report, not a database in use.
    [[nodiscard]] bool isDatabaseLocked(const ports::OperationError& error) noexcept;

    // True when the failing call had to write and the file, or its folder, is write protected
    // (SQLITE_READONLY, with its extended codes).
    [[nodiscard]] bool isDatabaseReadonly(const ports::OperationError& error) noexcept;

    // Result of a workflow that ended on `error`: `canceled` when SQLite was canceled
    // (operation_canceled), else `failed` with the diagnostic of an OperationError or the text of
    // any other error.
    [[nodiscard]] ports::WorkflowResult
    workflowResultForError(const std::exception& error, const ports::WorkflowResult& canceled,
                           ports::WorkflowResult (*failed)(std::string diagnostic));

    // True when the main database has a table with this name: it reads sqlite_master, so attached
    // schemas are not searched and views do not match. Errors are those of SqliteStatement
    // (prepare and step) with busyCancellationObserved (PR #19 review, cubic).
    [[nodiscard]] bool tableExists(sqlite3* db, const std::string& name,
                                   const std::atomic_bool* busyCancellationObserved = nullptr);

    // Runs every statement of a script (sqlite3_exec). A cancel observed by SQLite surfaces as
    // operation_canceled, any other error as ports::OperationError(userMessage) whose diagnostic
    // starts with `operation`, with SQLite's result code as its native code.
    void executeSqlScript(sqlite3* db, const std::string& script,
                          const std::atomic_bool* busyCancellationObserved = nullptr,
                          std::string_view operation = "sqlite script",
                          const char* userMessage = "Falha ao atualizar o banco de dados");

} // namespace ssa::infra::sqlite
