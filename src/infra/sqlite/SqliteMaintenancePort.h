// SqliteMaintenancePort: ports::IDatabaseMaintenancePort with the database maintenance actions
// (reset, reset keeping history, data cleanup, vacuum/analyze) and the write lock check.

#pragma once

#include "ports/IWorkflowPorts.h"

#include <atomic>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>

struct sqlite3;

namespace ssa::infra::sqlite {

    class SqliteConnection;
    enum class SqliteWriteBegin;

    class SqliteMaintenancePort final : public ports::IDatabaseMaintenancePort {
      public:
        // Called after the transaction commits and before optional optimization. Must not throw.
        using PostCommitHook = std::function<void()>;

        explicit SqliteMaintenancePort(std::filesystem::path databasePath);
        SqliteMaintenancePort(std::filesystem::path databasePath, PostCommitHook postCommitHook);

        [[nodiscard]] ports::WorkflowResult resetDatabase(std::stop_token stopToken = {}) override;
        [[nodiscard]] ports::WorkflowResult
        resetDatabaseKeepingHistory(std::stop_token stopToken = {}) override;
        [[nodiscard]] ports::WorkflowResult cleanData(std::stop_token stopToken = {}) override;
        [[nodiscard]] ports::WorkflowResult vacuumAnalyze(std::stop_token stopToken = {}) override;
        // Tries the write lock and SQLite's own once, without waiting; rolls back at once.
        [[nodiscard]] ports::WorkflowResult checkWriteLock(std::stop_token stopToken = {}) override;

      private:
        // Builds the mutation inside the write transaction; empty means no mutation.
        using MutationSql = std::function<std::string(sqlite3*)>;

        // `begin` Deferred for a mutation of main only, or none: its COMMIT then waits only for
        // the readers of what it wrote (lock audit 2026-12-10, R5).
        [[nodiscard]] ports::WorkflowResult
        runCommittedMaintenance(const MutationSql& mutationSql, const std::stop_token& stopToken,
                                const char* successMessage, SqliteWriteBegin begin);
        [[nodiscard]] static std::optional<ports::WorkflowResult>
        executeMaintenanceSql(SqliteConnection& connection, const char* sql,
                              const std::atomic_bool* busyCancellationObserved = nullptr);

        std::filesystem::path databasePath_;
        PostCommitHook postCommitHook_;
    };

} // namespace ssa::infra::sqlite
