// SpreadsheetImportWorkflowPort: the SSA spreadsheet import (selected files, SAM artifacts and
// rescan of the input folder), from staging and reading to the SQLite write and consolidation.
// Contract: docs/contracts/ssa-import.md.

#pragma once

#include "infra/import/ImportFileConsolidator.h"
#include "infra/import/ImportFileStager.h"
#include "infra/import/SamSpreadsheetAdapter.h"
#include "infra/import/SsaImportConflictResolver.h"
#include "infra/sqlite/SqliteSearchIndex.h"
#include "infra/sqlite/SqliteSsaImportWriter.h"
#include "ports/IWorkflowPorts.h"

#include <cstddef>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace ssa::infra::importing {

    // Stable per database file, whatever path spelling opens it (a symlinked folder included):
    // tags its staging copies so the cleanup of another database sharing the input folder
    // keeps the copies this database's journal still has to move.
    [[nodiscard]] std::string stagingOwnerFor(const std::filesystem::path& databasePath);

    class SpreadsheetImportWorkflowPort final : public ports::IImportWorkflowPort,
                                                public ports::ISamImportPort {
      public:
        using SynchronizationSemaphore = sqlite::SqliteSsaImportWriter::SynchronizationSemaphore;

        struct SynchronizationSignals {
            std::shared_ptr<SynchronizationSemaphore> writerBusyEntered;
            std::shared_ptr<SynchronizationSemaphore> snapshotLocked;
            FileCopyFirstChunkWrittenHook afterFirstChunkWritten;
            std::function<void()> afterFirstSourceChunkRead;
        };

        SpreadsheetImportWorkflowPort(std::filesystem::path inputFolder,
                                      std::filesystem::path databasePath,
                                      std::vector<domain::ColumnDef> columns,
                                      bool consolidateSources = true,
                                      SynchronizationSignals synchronization = {});

        [[nodiscard]] ports::WorkflowResult
        importExternalFiles(const ports::ImportExternalFilesRequest& request,
                            std::stop_token stopToken = {}) override;
        [[nodiscard]] ports::WorkflowResult
        importSamArtifacts(const ports::SamImportRequest& request,
                           std::stop_token stopToken = {}) override;
        [[nodiscard]] ports::WorkflowResult rescan(const ports::RescanRequest& request,
                                                   std::stop_token stopToken = {}) override;

      private:
        struct ProgressContext {
            const ports::WorkflowProgressCallback* callback = nullptr;
            std::size_t fileOffset = 0;
            std::size_t totalFiles = 0;
            std::size_t batchIndex = 0;
            bool rescan = false;
            std::unordered_set<std::string>* reportedNewSamSectors = nullptr;
            // Out, for a run written in several batches: every SSA the write of this batch
            // counted as open after terminal. The run counts and names an SSA once, when it
            // adds the summary of the batch (dropRepeatedOpenAfterTerminal).
            std::vector<std::string>* openAfterTerminalSsas = nullptr;
        };

        [[nodiscard]] ports::WorkflowResult importDiscoveredFiles(
            const ImportStagingResult& files, bool replaceAll, const std::stop_token& stopToken,
            const ports::ImportExecutionOptions& execution,
            const std::vector<ports::SamArtifact>* samArtifacts = nullptr,
            const ProgressContext* progress = nullptr,
            std::unordered_map<std::string, std::size_t>* winningSources = nullptr) const;
        [[nodiscard]] ports::WorkflowResult
        importExternalFilesBatch(const ports::ImportExternalFilesRequest& request,
                                 const std::stop_token& stopToken,
                                 const ProgressContext& progress) const;
        [[nodiscard]] ports::WorkflowResult rescanInternal(const ports::RescanRequest& request,
                                                           const std::stop_token& stopToken,
                                                           ProgressContext& progress);
        static void reportProgress(const ProgressContext& context,
                                   ports::WorkflowProgressStage stage,
                                   ports::WorkflowProgressLevel level, std::size_t currentFile,
                                   int percentage, std::string status, std::string detail = {},
                                   std::string fileName = {}) noexcept;
        // Logs the warnings of one mapped workbook (P96: the real total and at most 20 examples)
        // and reports a new SAM sector or an invalid count on the progress as well; the entries
        // of batch.invalidFieldWarnings move into the log line.
        static void reportWorkbookWarnings(const std::string& fileName, std::size_t fileIndex,
                                           SsaImportBatch& batch, const ProgressContext* progress,
                                           std::unordered_set<std::string>& reportedNewSamSectors);
        [[nodiscard]] std::optional<ports::WorkflowResult> resumePendingConsolidation(
            const std::stop_token& stopToken, std::chrono::milliseconds sqliteBusyWait,
            const ImportStagingResult* selectedStaging = nullptr,
            std::vector<std::size_t>* selectedPendingSummaryIndices = nullptr) const;

        std::filesystem::path inputFolder_;
        std::filesystem::path databasePath_;
        std::vector<domain::ColumnDef> columns_;
        bool consolidateSources_{true};
        std::filesystem::path importLockPath_;
        std::string importLockPathDiagnostic_;
        ImportFileStager stager_;
        ImportFileConsolidator consolidator_;
        SynchronizationSignals synchronization_;
        sqlite::SqliteSsaImportWriter writer_;
        mutable sqlite::SqliteSearchIndex searchIndex_;
    };

} // namespace ssa::infra::importing
