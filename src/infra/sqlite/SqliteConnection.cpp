// Implementation of the SQLite wrappers: open flags, error and cancel mapping to exceptions,
// statement binding and stepping, transaction begin/commit/rollback.

#include "infra/sqlite/SqliteConnection.h"

#include "domain/SamDuration.h"
#include "infra/sqlite/SqliteProgressHandler.h"
#include "ports/IWorkflowPorts.h"
#include "ports/OperationError.h"
#include "qt/FilesystemPath.h"

#include <QDebug>
#include <QString>

#include <algorithm>
#include <exception>
#include <new>
#include <stdexcept>
#include <system_error>

namespace ssa::infra::sqlite {

    namespace {

        int openFlags(const SqliteOpenMode mode) {
            switch (mode) {
            case SqliteOpenMode::QueryOnly:
                return SQLITE_OPEN_READWRITE;
            case SqliteOpenMode::ReadOnly:
                return SQLITE_OPEN_READONLY;
            case SqliteOpenMode::ReadWrite:
                return SQLITE_OPEN_READWRITE;
            case SqliteOpenMode::ReadWriteCreate:
                return SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE;
            }
            throw std::invalid_argument("unknown sqlite open mode");
        }

        // ssa_fold(x): Unicode case folding for search terms with non-ASCII letters, as the
        // Python GUI's casefold (SQLite NOCASE folds only A-Z). An ASCII value is returned as
        // is, with no copy: its letters keep their case, so the comparison that uses the result
        // ignores ASCII case itself (LIKE, or = COLLATE NOCASE in TextFilterSqlCompiler).
        void foldCase(sqlite3_context* context, const int, sqlite3_value** arguments) {
            if (sqlite3_value_type(arguments[0]) == SQLITE_NULL) {
                sqlite3_result_null(context);
                return;
            }
            const auto* text = sqlite3_value_text(arguments[0]);
            // Null for a value that is not NULL: SQLite had no memory to read the text.
            if (text == nullptr) {
                sqlite3_result_error_nomem(context);
                return;
            }
            const int size = sqlite3_value_bytes(arguments[0]);
            if (std::all_of(text, text + size, [](const unsigned char ch) { return ch < 0x80; })) {
                sqlite3_result_value(context, arguments[0]);
                return;
            }
            const auto folded = QString::fromUtf8(reinterpret_cast<const char*>(text), size)
                                    .toCaseFolded()
                                    .toUtf8();
            sqlite3_result_text(context, folded.constData(), static_cast<int>(folded.size()),
                                SQLITE_TRANSIENT);
        }

        // ssa_duration_minutes(x): the minutes of a duration SAM writes as text, only to sort
        // (domain::samDurationMinutes, P197); NULL for any other text.
        void durationMinutes(sqlite3_context* context, const int, sqlite3_value** arguments) {
            if (sqlite3_value_type(arguments[0]) == SQLITE_NULL) {
                sqlite3_result_null(context);
                return;
            }
            const auto* text = reinterpret_cast<const char*>(sqlite3_value_text(arguments[0]));
            if (text == nullptr) { // out of memory, as in foldCase
                sqlite3_result_error_nomem(context);
                return;
            }
            const auto minutes = domain::samDurationMinutes(
                {text, static_cast<std::size_t>(sqlite3_value_bytes(arguments[0]))});
            if (minutes) {
                sqlite3_result_double(context, *minutes);
            } else {
                sqlite3_result_null(context);
            }
        }

        // SQLite calls a registered function from its C frames, which an exception must not
        // cross (the two functions above may allocate): any exception becomes the error of the
        // statement, which its step then reports.
        template <void (*function)(sqlite3_context*, int, sqlite3_value**)>
        void exceptionAsSqlError(sqlite3_context* context, const int count,
                                 sqlite3_value** arguments) noexcept {
            try {
                function(context, count, arguments);
            } catch (const std::bad_alloc&) {
                sqlite3_result_error_nomem(context);
            } catch (const std::exception& error) {
                sqlite3_result_error(context, error.what(), -1);
            } catch (...) {
                sqlite3_result_error(context, "unknown exception in an SQL function", -1);
            }
        }

        void closeHandle(sqlite3*& db) {
            if (db == nullptr) {
                return;
            }
            // sqlite3_close releases FTS5's cached internal statements before deciding BUSY.
            // sqlite3_next_stmt also lists those caches, so it cannot diagnose leaked readers.
            int rc = sqlite3_close(db);
            if (rc == SQLITE_BUSY) {
                qWarning().noquote() << "sqlite close deferred: statements remain open";
                rc = sqlite3_close_v2(db);
            }
            if (rc != SQLITE_OK) {
                qWarning().noquote()
                    << "sqlite close failed: rc=" << rc << "message=" << sqlite3_errmsg(db);
            }
            db = nullptr;
        }

        // SQLite ends a transaction by itself after some errors (an interrupted INSERT, UPDATE or
        // DELETE, a full disk): a ROLLBACK would then fail with "no transaction is active".
        bool endedBySqlite(sqlite3* db) {
            return sqlite3_get_autocommit(db) != 0;
        }

        // The rollback of a transaction that its destructor finds open.
        void rollbackOnDestruction(sqlite3* db, const char* transaction) {
            if (endedBySqlite(db)) {
                return;
            }
            char* error = nullptr;
            if (sqlite3_exec(db, "ROLLBACK", nullptr, nullptr, &error) != SQLITE_OK) {
                qWarning().noquote()
                    << transaction
                    << "rollback failed:" << (error == nullptr ? sqlite3_errmsg(db) : error);
            } else if (sqlite3_get_autocommit(db) == 0) {
                qWarning().noquote() << transaction << "rollback left the transaction active";
            }
            sqlite3_free(error);
        }

        // A one-argument deterministic function of the program; a failure closes the handle.
        void registerFunction(sqlite3*& db, const char* name,
                              void (*function)(sqlite3_context*, int, sqlite3_value**)) {
            if (sqlite3_create_function_v2(
                    db, name, 1, SQLITE_UTF8 | SQLITE_DETERMINISTIC | SQLITE_INNOCUOUS, nullptr,
                    function, nullptr, nullptr, nullptr) != SQLITE_OK) {
                const std::string message = sqlite3_errmsg(db);
                closeHandle(db);
                throw std::runtime_error("cannot register sqlite function " + std::string{name} +
                                         ": " + message);
            }
        }

        bool isCanceledResult(const int rc, const std::atomic_bool* busyCancellationObserved) {
            if (rc == SQLITE_INTERRUPT) {
                return true;
            }
            const bool isBusy = rc == SQLITE_BUSY || rc == SQLITE_LOCKED;
            return isBusy && busyCancellationObserved != nullptr &&
                   busyCancellationObserved->load(std::memory_order_relaxed);
        }

        std::string sqliteErrorMessage(sqlite3* db, const std::string_view operation,
                                       const int rc) {
            return std::string{operation} + " failed: rc=" + std::to_string(rc) +
                   " extended_rc=" + std::to_string(sqlite3_extended_errcode(db)) +
                   " errno=" + std::to_string(sqlite3_system_errno(db)) +
                   " message=" + sqlite3_errmsg(db);
        }

        void executeReadTransactionCommand(sqlite3* db, const std::string_view command,
                                           const std::atomic_bool* busyCancellationObserved) {
            char* error = nullptr;
            const int rc = sqlite3_exec(db, std::string{command}.c_str(), nullptr, nullptr, &error);
            const std::string detail = error == nullptr ? sqlite3_errmsg(db) : error;
            sqlite3_free(error);
            if (isCanceledResult(rc, busyCancellationObserved)) {
                throw std::system_error(std::make_error_code(std::errc::operation_canceled),
                                        "sqlite read transaction canceled");
            }
            if (rc != SQLITE_OK) {
                throw ports::OperationError(
                    "Falha ao acessar o banco de dados",
                    sqliteErrorMessage(db, "sqlite read transaction " + std::string{command}, rc) +
                        " detail=" + detail,
                    rc);
            }
        }

    } // namespace

    SqliteConnection::SqliteConnection(const std::filesystem::path& dbPath,
                                       const SqliteOpenMode mode,
                                       const std::chrono::milliseconds busyTimeout) {
        const auto path = qt::toUtf8(dbPath);
        const int rc = sqlite3_open_v2(path.c_str(), &db_, openFlags(mode), nullptr);
        if (rc != SQLITE_OK) {
            std::string message =
                db_ == nullptr ? "unknown sqlite open error" : sqlite3_errmsg(db_);
            closeHandle(db_);
            throw std::runtime_error("cannot open sqlite database " + path + ": " + message);
        }
        if (db_ == nullptr) {
            throw std::runtime_error("cannot open sqlite database: null handle");
        }
        sqlite3_busy_timeout(db_, static_cast<int>(busyTimeout.count()));
        // The FreeBSD package is built with SQLITE_DQS=0 and refuses the quoted name of a column
        // that an older database lacks; every other SQLite in use reads it as text. One behavior.
        sqlite3_db_config(db_, SQLITE_DBCONFIG_DQS_DML, 1, nullptr);
        registerFunction(db_, "ssa_fold", &exceptionAsSqlError<&foldCase>);
        registerFunction(db_, "ssa_duration_minutes", &exceptionAsSqlError<&durationMinutes>);
        if (mode == SqliteOpenMode::QueryOnly &&
            sqlite3_exec(db_, "PRAGMA query_only=ON", nullptr, nullptr, nullptr) != SQLITE_OK) {
            const std::string message = sqlite3_errmsg(db_);
            closeHandle(db_);
            throw std::runtime_error("cannot enable sqlite query_only: " + message);
        }
    }

    SqliteConnection::~SqliteConnection() {
        closeHandle(db_);
    }

    sqlite3* SqliteConnection::handle() const noexcept {
        return db_;
    }

    SqliteStatement::SqliteStatement(sqlite3* db, const std::string& sql,
                                     const std::atomic_bool* busyCancellationObserved)
        : db_(db), busyCancellationObserved_(busyCancellationObserved) {
        const int rc = sqlite3_prepare_v2(db, sql.c_str(), -1, &statement_, nullptr);
        if (rc != SQLITE_OK) {
            if (isCanceledResult(rc, busyCancellationObserved_)) {
                throw std::system_error(std::make_error_code(std::errc::operation_canceled),
                                        "sqlite query canceled");
            }
            throw ports::OperationError("Falha ao acessar o banco de dados",
                                        sqliteErrorMessage(db_, "sqlite prepare", rc), rc);
        }
    }

    SqliteStatement::~SqliteStatement() {
        if (statement_ != nullptr) {
            sqlite3_finalize(statement_);
        }
    }

    void SqliteStatement::bindTextOneBased(const int index, const std::string& value) {
        if (index < 1) {
            throw std::invalid_argument("sqlite bind index must be one-based");
        }
        const int rc = sqlite3_bind_text(statement_, index, value.c_str(),
                                         static_cast<int>(value.size()), SQLITE_TRANSIENT);
        if (rc != SQLITE_OK) {
            throw std::runtime_error("cannot bind sqlite parameter");
        }
    }

    void SqliteStatement::bindNullOneBased(const int index) {
        if (index < 1) {
            throw std::invalid_argument("sqlite bind index must be one-based");
        }
        const int rc = sqlite3_bind_null(statement_, index);
        if (rc != SQLITE_OK) {
            throw std::runtime_error("cannot bind sqlite null parameter");
        }
    }

    void SqliteStatement::bindInt64OneBased(const int index, const long long value) {
        if (index < 1) {
            throw std::invalid_argument("sqlite bind index must be one-based");
        }
        const int rc = sqlite3_bind_int64(statement_, index, value);
        if (rc != SQLITE_OK) {
            throw std::runtime_error("cannot bind sqlite int64 parameter");
        }
    }

    bool SqliteStatement::step() {
        const int rc = sqlite3_step(statement_);
        if (rc == SQLITE_ROW) {
            hasCurrentRow_ = true;
            return true;
        }
        hasCurrentRow_ = false;
        if (rc == SQLITE_DONE) {
            return false;
        }
        if (isCanceledResult(rc, busyCancellationObserved_)) {
            throw std::system_error(std::make_error_code(std::errc::operation_canceled),
                                    "sqlite query canceled");
        }
        throw ports::OperationError("Falha ao acessar o banco de dados",
                                    sqliteErrorMessage(db_, "sqlite step", rc), rc);
    }

    void SqliteStatement::executeAndReset() {
        const int rc = sqlite3_step(statement_);
        const auto stepError = rc == SQLITE_DONE || isCanceledResult(rc, busyCancellationObserved_)
                                   ? std::string{}
                                   : sqliteErrorMessage(db_, "sqlite statement execution", rc);
        hasCurrentRow_ = false;
        std::exception_ptr resetError;
        try {
            resetAndClearBindings();
        } catch (...) {
            resetError = std::current_exception();
        }
        if (isCanceledResult(rc, busyCancellationObserved_)) {
            throw std::system_error(std::make_error_code(std::errc::operation_canceled),
                                    "sqlite query canceled");
        }
        if (rc != SQLITE_DONE) {
            throw ports::OperationError("Falha ao acessar o banco de dados", stepError, rc);
        }
        if (resetError) {
            std::rethrow_exception(resetError);
        }
    }

    void SqliteStatement::resetAndClearBindings() {
        hasCurrentRow_ = false;
        const int resetRc = sqlite3_reset(statement_);
        const int clearRc = sqlite3_clear_bindings(statement_);
        if (resetRc != SQLITE_OK) {
            throw std::runtime_error("sqlite statement reset failed");
        }
        if (clearRc != SQLITE_OK) {
            throw std::runtime_error("sqlite statement binding clear failed");
        }
    }

    sqlite3_stmt* SqliteStatement::handle() const noexcept {
        return statement_;
    }

    int SqliteStatement::columnCount() const {
        return sqlite3_column_count(statement_);
    }

    std::string SqliteStatement::columnName(const int column) const {
        if (column < 0 || column >= sqlite3_column_count(statement_)) {
            throw std::out_of_range("sqlite column index is out of range");
        }
        const char* name = sqlite3_column_name(statement_, column);
        if (name == nullptr) {
            throw std::runtime_error("cannot read sqlite column name");
        }
        return std::string{name};
    }

    std::string SqliteStatement::columnText(const int column) const {
        requireCurrentRow();
        const auto* text = reinterpret_cast<const char*>(sqlite3_column_text(statement_, column));
        if (text == nullptr) {
            return {};
        }
        const auto size = static_cast<std::size_t>(sqlite3_column_bytes(statement_, column));
        return std::string{text, size};
    }

    long long SqliteStatement::columnInt64(const int column) const {
        requireCurrentRow();
        return sqlite3_column_int64(statement_, column);
    }

    void SqliteStatement::requireCurrentRow() const {
        if (!hasCurrentRow_) {
            throw std::logic_error("sqlite column access requires current row");
        }
    }

    SqliteReadTransaction::SqliteReadTransaction(sqlite3* db, std::stop_token stopToken,
                                                 const std::atomic_bool* busyCancellationObserved)
        : db_(db), stopToken_(std::move(stopToken)),
          busyCancellationObserved_(busyCancellationObserved) {
        if (db_ == nullptr) {
            throw std::invalid_argument("sqlite read transaction requires a connection");
        }
        throwIfCanceled(stopToken_);
        executeReadTransactionCommand(db_, "BEGIN", busyCancellationObserved_);
        if (sqlite3_get_autocommit(db_) != 0) {
            throw ports::OperationError("Falha ao acessar o banco de dados",
                                        "sqlite read transaction begin left autocommit enabled");
        }
        active_ = true;
    }

    SqliteReadTransaction::~SqliteReadTransaction() {
        if (active_) {
            rollbackOnDestruction(db_, "sqlite read transaction");
        }
    }

    void SqliteReadTransaction::commit() {
        if (!active_) {
            throw std::logic_error("sqlite read transaction is not active");
        }
        throwIfCanceled(stopToken_);
        executeReadTransactionCommand(db_, "COMMIT", busyCancellationObserved_);
        if (sqlite3_get_autocommit(db_) == 0) {
            throw ports::OperationError("Falha ao acessar o banco de dados",
                                        "sqlite read transaction commit left transaction active");
        }
        active_ = false;
    }

    bool SqliteReadTransaction::active() const noexcept {
        return active_;
    }

    SqliteWriteTransaction::SqliteWriteTransaction(sqlite3* db,
                                                   const std::atomic_bool* busyCancellationObserved,
                                                   const SqliteWriteBegin begin)
        : db_(db), busyCancellationObserved_(busyCancellationObserved) {
        if (db_ == nullptr) {
            throw std::invalid_argument("sqlite transaction requires a connection");
        }
        char* error = nullptr;
        const int rc =
            sqlite3_exec(db_, begin == SqliteWriteBegin::Deferred ? "BEGIN" : "BEGIN IMMEDIATE",
                         nullptr, nullptr, &error);
        const std::string detail = error == nullptr ? sqlite3_errmsg(db_) : error;
        sqlite3_free(error);
        if (isCanceledResult(rc, busyCancellationObserved_)) {
            throw std::system_error(std::make_error_code(std::errc::operation_canceled),
                                    "sqlite transaction canceled");
        }
        if (rc != SQLITE_OK) {
            throw ports::OperationError(
                "Falha ao iniciar a opera\xC3\xA7\xC3\xA3o no banco de dados",
                sqliteErrorMessage(db_, "sqlite transaction begin", rc) + " detail=" + detail, rc);
        }
        if (sqlite3_get_autocommit(db_) != 0) {
            throw ports::OperationError(
                "Falha ao iniciar a opera\xC3\xA7\xC3\xA3o no banco de dados",
                "sqlite transaction begin left autocommit enabled");
        }
        active_ = true;
    }

    SqliteWriteTransaction::~SqliteWriteTransaction() {
        if (active_) {
            rollbackOnDestruction(db_, "sqlite write transaction");
        }
    }

    void SqliteWriteTransaction::commit() {
        if (!active_) {
            throw std::logic_error("sqlite transaction is not active");
        }
        char* error = nullptr;
        const int rc = sqlite3_exec(db_, "COMMIT", nullptr, nullptr, &error);
        const std::string detail = error == nullptr ? sqlite3_errmsg(db_) : error;
        sqlite3_free(error);
        if (sqlite3_get_autocommit(db_) != 0) {
            active_ = false;
        }
        if (isCanceledResult(rc, busyCancellationObserved_)) {
            throw std::system_error(std::make_error_code(std::errc::operation_canceled),
                                    "sqlite transaction commit canceled");
        }
        if (rc != SQLITE_OK) {
            throw ports::OperationError(
                "Falha ao confirmar a opera\xC3\xA7\xC3\xA3o no banco de dados",
                sqliteErrorMessage(db_, "sqlite transaction commit", rc) + " detail=" + detail, rc);
        }
        if (sqlite3_get_autocommit(db_) == 0) {
            throw ports::OperationError(
                "Falha ao confirmar a opera\xC3\xA7\xC3\xA3o no banco de dados",
                "sqlite transaction commit left transaction active");
        }
        active_ = false;
    }

    void SqliteWriteTransaction::rollback() {
        if (!active_) {
            return;
        }
        // Review 2026-12-24: a canceled import or cleanup was reported as a failed rollback.
        if (endedBySqlite(db_)) {
            active_ = false;
            return;
        }
        char* error = nullptr;
        const int rc = sqlite3_exec(db_, "ROLLBACK", nullptr, nullptr, &error);
        const std::string detail = error == nullptr ? sqlite3_errmsg(db_) : error;
        sqlite3_free(error);
        if (sqlite3_get_autocommit(db_) != 0) {
            active_ = false;
        }
        if (rc != SQLITE_OK) {
            throw ports::OperationError(
                "Falha ao reverter a opera\xC3\xA7\xC3\xA3o no banco de dados",
                sqliteErrorMessage(db_, "sqlite transaction rollback", rc) + " detail=" + detail);
        }
        if (sqlite3_get_autocommit(db_) == 0) {
            throw ports::OperationError(
                "Falha ao reverter a opera\xC3\xA7\xC3\xA3o no banco de dados",
                "sqlite transaction rollback left transaction active");
        }
        active_ = false;
    }

    bool SqliteWriteTransaction::active() const noexcept {
        return active_;
    }

    bool isDatabaseLocked(const ports::OperationError& error) noexcept {
        return (error.nativeCode() & 0xFF) == SQLITE_BUSY;
    }

    bool isDatabaseReadonly(const ports::OperationError& error) noexcept {
        return (error.nativeCode() & 0xFF) == SQLITE_READONLY;
    }

    ports::WorkflowResult workflowResultForError(const std::exception& error,
                                                 const ports::WorkflowResult& canceled,
                                                 ports::WorkflowResult (*failed)(std::string)) {
        if (const auto* systemError = dynamic_cast<const std::system_error*>(&error)) {
            if (systemError->code() == std::make_error_code(std::errc::operation_canceled)) {
                return canceled;
            }
            return failed(error.what());
        }
        if (const auto* operationError = dynamic_cast<const ports::OperationError*>(&error)) {
            return failed(operationError->diagnostic());
        }
        return failed(error.what());
    }

    bool tableExists(sqlite3* db, const std::string& name,
                     const std::atomic_bool* busyCancellationObserved) {
        SqliteStatement statement(db, "SELECT 1 FROM sqlite_master WHERE type='table' AND name=?",
                                  busyCancellationObserved);
        statement.bindTextOneBased(1, name);
        return statement.step();
    }

    void executeSqlScript(sqlite3* db, const std::string& script,
                          const std::atomic_bool* busyCancellationObserved,
                          const std::string_view operation, const char* userMessage) {
        char* error = nullptr;
        const int rc = sqlite3_exec(db, script.c_str(), nullptr, nullptr, &error);
        const std::string detail = error == nullptr ? sqlite3_errmsg(db) : error;
        sqlite3_free(error);
        if (isCanceledResult(rc, busyCancellationObserved)) {
            throw std::system_error(std::make_error_code(std::errc::operation_canceled),
                                    std::string{operation} + " canceled");
        }
        if (rc != SQLITE_OK) {
            throw ports::OperationError(
                userMessage, sqliteErrorMessage(db, operation, rc) + " detail=" + detail, rc);
        }
    }

} // namespace ssa::infra::sqlite
