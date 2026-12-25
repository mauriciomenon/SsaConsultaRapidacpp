// SqliteSsaImportWriter: writes resolved import rows to the SSA table inside a write session
// (per-file undo, event records, source values, consolidation journal, analytics capture).
// Contracts: docs/contracts/sqlite-schema.md, docs/contracts/sqlite-atomicity.md.

#pragma once

#include "domain/ColumnCatalog.h"
#include "domain/SsaEventRecords.h"
#include "domain/SsaSourceValues.h"
#include "infra/SsaImportData.h"
#include "infra/import/ImportConsolidation.h"
#include "infra/sqlite/SqliteProgressHandler.h"

#include <chrono>
#include <cstddef>
#include <filesystem>
#include <functional>
#include <memory>
#include <stop_token>
#include <string>
#include <vector>

namespace ssa::infra::importing {
    class SpreadsheetImportWorkflowPort;
}

namespace ssa::infra::sqlite {

    // The wait on a locked database of the two consolidation journal calls when their caller
    // names none, and the most a canceled import waits to look for a pending consolidation.
    inline constexpr std::chrono::milliseconds kConsolidationBusyWait{250};

    class SqliteSsaImportWriterTestAccess;

    class SqliteSsaImportWriterAccess final {
      private:
        SqliteSsaImportWriterAccess() = default;

        friend class ssa::infra::importing::SpreadsheetImportWorkflowPort;
        friend class SqliteSsaImportWriterTestAccess;
    };

    class SqliteSsaImportWriter final {
      public:
        using SynchronizationSemaphore = SqliteSynchronizationSemaphore;
        // The rows of a write done so far and the rows it writes in all.
        using WriteProgress = std::function<void(std::size_t rowsDone, std::size_t totalRows)>;

        struct SynchronizationSignals {
            std::shared_ptr<SynchronizationSemaphore> busyEntered;
        };

        class WriteSession final {
          public:
            ~WriteSession();

            WriteSession(const WriteSession&) = delete;
            WriteSession& operator=(const WriteSession&) = delete;
            WriteSession(WriteSession&&) noexcept;
            WriteSession& operator=(WriteSession&&) noexcept;

            // progress, when set, is called a bounded number of times during the write (never
            // once per row of a large one) and once after its last row; it runs inside the write
            // transaction, so it must be quick, and an exception from it ends the write.
            [[nodiscard]] importing::SsaImportBatchWriteSummary
            write(const importing::ResolvedSsaImportRows& rows, std::size_t fileCount,
                  std::size_t skippedRows, const WriteProgress& progress = {});
            // The hierarchical events of the run, written after its rows as Python does.
            void writeEventRecords(const domain::SsaEventRecordSet& events);
            // Values and sheets of one accepted file, as read (contract in sqlite-schema.md).
            void writeSourceValues(const domain::SsaSourceValueSet& values);
            // Per-file undo unit. Rolling one file back keeps the surrounding batch
            // transaction usable, so a rejected workbook does not discard the rows
            // already accepted from its siblings. Exactly one file scope may be open.
            void beginFile();
            void commitFile();
            void rollbackFile();
            void recordConsolidation(const std::vector<importing::ImportConsolidationMove>& moves);
            [[nodiscard]] importing::SsaImportWriteSummary
            finishWithAnalytics(int observedIsoYearWeek, std::string observedDate);
            [[nodiscard]] importing::SsaImportWriteSummary finish();
            void rollback();

          private:
            friend class SqliteSsaImportWriter;

            struct Storage;

            explicit WriteSession(std::unique_ptr<Storage> storage);

            std::unique_ptr<Storage> storage_;
        };

        explicit SqliteSsaImportWriter(SqliteSsaImportWriterAccess,
                                       std::filesystem::path databasePath,
                                       std::vector<domain::ColumnDef> columns,
                                       std::string tableName = "ssa_table",
                                       SynchronizationSignals synchronization = {});

        static void createEmpty(const std::filesystem::path& databasePath,
                                const std::vector<domain::ColumnDef>& columns,
                                const std::string& tableName = "ssa_table",
                                std::chrono::milliseconds sqliteBusyWait = kDefaultBusyWait);

        // Convenience single-batch write. Multi-file imports should use WriteSession
        // to keep one transaction across batches.
        [[nodiscard]] importing::SsaImportWriteSummary
        write(const importing::ResolvedSsaImportRows& rows, std::size_t fileCount,
              std::size_t skippedRows, bool replaceAll, std::stop_token stopToken = {}) const;
        [[nodiscard]] WriteSession
        startSession(bool replaceAll, std::stop_token stopToken = {},
                     std::chrono::milliseconds sqliteBusyWait = kDefaultBusyWait) const;
        [[nodiscard]] std::vector<importing::ImportConsolidationMove> pendingConsolidation(
            const std::stop_token& stopToken = {},
            std::chrono::milliseconds sqliteBusyWait = kConsolidationBusyWait) const;
        void completeConsolidation(
            const std::vector<importing::ImportConsolidationMove>& moves,
            std::chrono::milliseconds sqliteBusyWait = kConsolidationBusyWait) const;

      private:
        std::filesystem::path databasePath_;
        std::vector<domain::ColumnDef> columns_;
        std::string tableName_;
        SynchronizationSignals synchronization_;
    };

} // namespace ssa::infra::sqlite
