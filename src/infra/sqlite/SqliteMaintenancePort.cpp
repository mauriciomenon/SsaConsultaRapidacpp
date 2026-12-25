// Implementation of SqliteMaintenancePort: each action as a mutation committed under the write
// lock, followed by the optional optimization.

#include "infra/sqlite/SqliteMaintenancePort.h"

#include "infra/sqlite/SqliteActivityAnalyticsProjection.h"
#include "infra/sqlite/SqliteConnection.h"
#include "infra/sqlite/SqliteDatabaseWriteLock.h"
#include "infra/sqlite/SqliteImportRegistry.h"
#include "infra/sqlite/SqliteProgressHandler.h"
#include "ports/OperationError.h"
#include "ports/WorkflowCodes.h"
#include "query/SqlQueryText.h"

#include <sqlite3.h>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <string>
#include <system_error>
#include <utility>

namespace ssa::infra::sqlite {

    namespace {

        ports::WorkflowResult succeeded(const std::string& message, const bool warning = false,
                                        std::string diagnostic = {}) {
            return {ports::WorkflowStatus::Succeeded, message, warning, std::move(diagnostic)};
        }

        ports::WorkflowResult canceled() {
            return {ports::WorkflowStatus::Canceled, "sqlite maintenance canceled"};
        }

        ports::WorkflowResult failed(std::string diagnostic) {
            return {ports::WorkflowStatus::Failed, "sqlite maintenance failed", false,
                    std::move(diagnostic)};
        }

        // Bytes of the files a compaction rewrites: the database, the analytics file and the
        // import database (P189 e); a file that does not exist counts 0.
        std::uintmax_t databaseFilesBytes(const std::filesystem::path& databasePath) {
            std::uintmax_t total = 0;
            for (const auto& file :
                 {databasePath, SqliteActivityAnalyticsProjection::sidecarPath(databasePath),
                  SqliteImportRegistry::sidecarPath(databasePath)}) {
                std::error_code error;
                const auto size = std::filesystem::file_size(file, error);
                total += error ? 0 : size;
            }
            return total;
        }

    } // namespace

    SqliteMaintenancePort::SqliteMaintenancePort(std::filesystem::path databasePath)
        : SqliteMaintenancePort(std::move(databasePath), []() noexcept {}) {}

    SqliteMaintenancePort::SqliteMaintenancePort(std::filesystem::path databasePath,
                                                 PostCommitHook postCommitHook)
        : databasePath_(std::move(databasePath)), postCommitHook_(std::move(postCommitHook)) {
        if (!postCommitHook_) {
            postCommitHook_ = []() noexcept {};
        }
    }

    ports::WorkflowResult SqliteMaintenancePort::resetDatabase(const std::stop_token stopToken) {
        // Every imported table is named ssa_*: SSAs, history, source values, derivadas, derived
        // counts, the consolidation journal and ssa_import_link. Emptying the link makes the
        // import database start over on the next import (generation mismatch).
        return runCommittedMaintenance(
            [](sqlite3* db) {
                std::string sql;
                SqliteStatement tables(db, "SELECT name FROM main.sqlite_master WHERE "
                                           "type='table' AND name LIKE 'ssa\\_%' ESCAPE '\\'");
                while (tables.step()) {
                    sql += "DELETE FROM main." + query::quoteTableIdentifier(tables.columnText(0)) +
                           "; ";
                }
                // P103 step 3: the source values of the spreadsheets live in the import database;
                // the total reset empties them too, as it did when they were in main (0.9.99).
                SqliteStatement attached(
                    db, "SELECT 1 FROM pragma_database_list WHERE name = 'import_db'");
                if (attached.step()) {
                    SqliteStatement sources(db,
                                            "SELECT name FROM import_db.sqlite_master WHERE "
                                            "type='table' AND name LIKE 'source\\_%' ESCAPE '\\'");
                    while (sources.step()) {
                        sql += "DELETE FROM import_db." +
                               query::quoteTableIdentifier(sources.columnText(0)) + "; ";
                    }
                }
                return sql + SqliteActivityAnalyticsProjection::resetSidecarSql(db);
            },
            stopToken, "database reset completed", SqliteWriteBegin::Immediate);
    }

    ports::WorkflowResult
    SqliteMaintenancePort::resetDatabaseKeepingHistory(const std::stop_token stopToken) {
        return runCommittedMaintenance(
            [](sqlite3* db) {
                return "DELETE FROM ssa_table; " +
                       SqliteActivityAnalyticsProjection::resetSidecarSql(db);
            },
            stopToken, "database reset completed; history kept", SqliteWriteBegin::Immediate);
    }

    ports::WorkflowResult SqliteMaintenancePort::cleanData(const std::stop_token stopToken) {
        return runCommittedMaintenance(
            [](sqlite3*) {
                return std::string{
                    "DELETE FROM ssa_table WHERE TRIM(COALESCE(numero_ssa, '')) = ''"};
            },
            stopToken, "data cleanup completed", SqliteWriteBegin::Deferred);
    }

    ports::WorkflowResult SqliteMaintenancePort::vacuumAnalyze(const std::stop_token stopToken) {
        const auto before = databaseFilesBytes(databasePath_);
        auto result = runCommittedMaintenance({}, stopToken, "vacuum/analyze completed",
                                              SqliteWriteBegin::Deferred);
        if (result.ok()) {
            result.compaction =
                ports::WorkflowResult::CompactionBytes{before, databaseFilesBytes(databasePath_)};
        }
        return result;
    }

    ports::WorkflowResult SqliteMaintenancePort::checkWriteLock(const std::stop_token stopToken) {
        // No wait anywhere: the check tells the state now.
        constexpr std::chrono::milliseconds kNoBusyWait{0};
        try {
            if (stopToken.stop_requested()) {
                return canceled();
            }
            const SqliteDatabaseWriteLock writeLock(databasePath_);
            if (!writeLock.acquired()) {
                return {ports::WorkflowStatus::Failed, writeLock.failureMessage(), false,
                        writeLock.diagnosticWithHolder()};
            }
            // A program that writes without the lock above (another copy of SQLite, the Python
            // program) holds SQLite's own write lock: BEGIN IMMEDIATE answers busy at once.
            SqliteConnection connection(databasePath_, SqliteOpenMode::ReadWrite, kNoBusyWait);
            const int beginRc =
                sqlite3_exec(connection.handle(), "BEGIN IMMEDIATE", nullptr, nullptr, nullptr);
            if (beginRc == SQLITE_BUSY || beginRc == SQLITE_LOCKED) {
                return {ports::WorkflowStatus::Failed, ports::lock_failure::kDatabaseBusy, false,
                        "sqlite write lock is held by another connection"};
            }
            if (beginRc != SQLITE_OK || sqlite3_exec(connection.handle(), "ROLLBACK", nullptr,
                                                     nullptr, nullptr) != SQLITE_OK) {
                return failed("write lock check failed: " +
                              std::string{sqlite3_errmsg(connection.handle())});
            }
            return {ports::WorkflowStatus::NoChanges, "database write lock free"};
        } catch (const std::exception& error) {
            return workflowResultForError(error, canceled(), failed);
        }
    }

    ports::WorkflowResult SqliteMaintenancePort::runCommittedMaintenance(
        const MutationSql& mutationSql, const std::stop_token& stopToken,
        const char* successMessage, const SqliteWriteBegin begin) {
        try {
            const SqliteDatabaseWriteLock writeLock(databasePath_, kWriterLockWait, stopToken);
            if (!writeLock.acquired()) {
                if (stopToken.stop_requested()) {
                    return canceled();
                }
                // The code the screen turns into "espere terminar e tente de novo", as the import.
                return {ports::WorkflowStatus::Failed, writeLock.failureMessage(), false,
                        std::string{writeLock.diagnostic()}};
            }
            SqliteConnection connection(databasePath_, SqliteOpenMode::ReadWrite);
            SqliteBusyHandler busy(connection.handle(), stopToken);
            SqliteProgressHandler progress(connection.handle(), stopToken);
            SqliteActivityAnalyticsProjection::attachSidecar(connection.handle(),
                                                             busy.cancellationObserved());
            // Only when it exists: maintenance never creates an import database.
            if (std::filesystem::exists(SqliteImportRegistry::sidecarPath(databasePath_))) {
                SqliteImportRegistry::attach(connection.handle(), busy.cancellationObserved());
            }
            // A bare VACUUM compacts main only: each attached file (import database, analytics)
            // is named so it shrinks too; temp is no file to compact.
            std::string optimizationSql;
            {
                SqliteStatement schemas(
                    connection.handle(),
                    "SELECT name FROM pragma_database_list WHERE name <> 'temp'",
                    busy.cancellationObserved());
                while (schemas.step()) {
                    optimizationSql +=
                        "VACUUM " + query::quoteTableIdentifier(schemas.columnText(0)) + "; ";
                }
            } // finalized here: VACUUM fails while a statement of the connection is pending
            optimizationSql += "ANALYZE";
            SqliteWriteTransaction transaction(connection.handle(), busy.cancellationObserved(),
                                               begin);

            auto rollback = [&](ports::WorkflowResult result) {
                progress.disable();
                busy.disable();
                try {
                    transaction.rollback();
                } catch (const ports::OperationError& error) {
                    result.status = ports::WorkflowStatus::Failed;
                    result.message = "sqlite maintenance failed";
                    result.diagnostic += "; " + error.diagnostic();
                }
                return result;
            };

            if (mutationSql) {
                if (auto result =
                        executeMaintenanceSql(connection, mutationSql(connection.handle()).c_str(),
                                              busy.cancellationObserved())) {
                    return rollback(std::move(*result));
                }
            }
            if (stopToken.stop_requested()) {
                return rollback(canceled());
            }
            try {
                transaction.commit();
                postCommitHook_();
            } catch (const std::system_error& error) {
                if (error.code() == std::make_error_code(std::errc::operation_canceled)) {
                    return rollback(canceled());
                }
                return rollback(failed(error.what()));
            } catch (const ports::OperationError& error) {
                return rollback(failed(error.diagnostic()));
            }

            auto unoptimized = stopToken.stop_requested()
                                   ? std::optional{canceled()}
                                   : executeMaintenanceSql(connection, optimizationSql.c_str(),
                                                           busy.cancellationObserved());
            if (!unoptimized) {
                return succeeded(successMessage);
            }
            // With nothing written before it, the compaction is the whole operation (review
            // 2026-12-24: canceled or failed, it answered "completed").
            if (!mutationSql) {
                return *std::move(unoptimized);
            }
            const auto suffix = unoptimized->status == ports::WorkflowStatus::Canceled
                                    ? "; optimization canceled"
                                    : "; optimization failed";
            return succeeded(std::string{successMessage} + suffix, true,
                             std::move(unoptimized->diagnostic));
        } catch (const std::exception& error) {
            return workflowResultForError(error, canceled(), failed);
        }
    }

    std::optional<ports::WorkflowResult>
    SqliteMaintenancePort::executeMaintenanceSql(SqliteConnection& connection, const char* sql,
                                                 const std::atomic_bool* busyCancellationObserved) {
        char* error = nullptr;
        const int execRc = sqlite3_exec(connection.handle(), sql, nullptr, nullptr, &error);
        const std::string message = error == nullptr ? std::string{} : std::string{error};
        if (error != nullptr) {
            sqlite3_free(error);
        }
        const bool busyCanceled = (execRc == SQLITE_BUSY || execRc == SQLITE_LOCKED) &&
                                  busyCancellationObserved != nullptr &&
                                  busyCancellationObserved->load(std::memory_order_relaxed);
        if (execRc == SQLITE_INTERRUPT || busyCanceled) {
            return canceled();
        }
        if (execRc != SQLITE_OK) {
            return failed(
                "sqlite maintenance failed: rc=" + std::to_string(execRc) +
                " extended_rc=" + std::to_string(sqlite3_extended_errcode(connection.handle())) +
                " message=" + message);
        }
        return std::nullopt;
    }

} // namespace ssa::infra::sqlite
