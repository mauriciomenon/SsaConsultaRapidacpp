// Ports and request/result types of the long workflows: import and rescan, SAM refresh and import,
// export, database maintenance and derivadas, plus the progress reporting types.
#pragma once

#include "domain/SsaTypes.h"
#include "ports/UserPreferenceDefaults.h"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <stop_token>
#include <string>
#include <utility>
#include <vector>

namespace ssa::ports {

    enum class WorkflowStatus {
        Succeeded,
        NoChanges,
        Canceled,
        NotImplemented,
        Rejected,
        Failed,
    };

    enum class ImportFileStatus {
        Applied,
        NoChanges,
        NoValidRows,
        Ignored,
        Rejected,
        Failed,
        Canceled,
    };

    struct ImportDerivadasResult {
        std::size_t acceptedEdges = 0;
        std::size_t droppedEdges = 0;
    };

    struct ImportFileResult {
        std::string source;
        ImportFileStatus status = ImportFileStatus::Rejected;
        std::size_t validRows = 0;
        std::size_t invalidRows = 0;
        std::size_t invalidNumberRows = 0;
        std::size_t invalidDescriptionRows = 0;
        std::size_t invalidDateRows = 0;
        // Of invalidDateRows, the SSAs in SCC, ASE or ADI (owner 2026-12-17, P184 "b"): they
        // stay in the summary count and are no warning of the file.
        std::size_t expectedNoDateRows = 0;
        std::size_t inserts = 0;
        std::size_t updates = 0;
        std::size_t verified = 0;
        std::size_t unchangedRows = 0;
        std::size_t conflicts = 0;
        bool consolidated = false;
        bool noSurvivor = false;
        std::string reason;
        // Cause behind a failed or rejected file (e.g. the reader error); empty otherwise.
        std::string detail;
        // Local "yyyy-MM-dd HH:mm:ss" of the source file; empty when the file was not staged.
        std::string sourceModified;
        std::uintmax_t sizeBytes = 0;
        std::chrono::milliseconds duration{0};
        std::optional<ImportDerivadasResult> derivadas;
    };

    // One open row dated after a terminal (STE/SCA) row of the same SSA: the situation and the
    // file of each, for the import report (owner 2026-12-24, P204). finalSituation is the one
    // the SSA ends the run with: the newest terminal row decides it, and that is not always
    // the row compared here (STE, then the open row, then SCA). It is empty when a run written
    // in several batches could not read it from the database at its end.
    struct ImportOpenAfterTerminal {
        std::string ssa;
        std::string openSituation;
        std::string openFile;
        std::string terminalSituation;
        std::string terminalFile;
        std::string finalSituation;
    };

    struct ImportSummary {
        // The report names at most this many of a kind; the counter holds the real total (P96).
        static constexpr std::size_t kMaxExamples = 20;

        std::size_t discovered = 0;
        std::size_t accepted = 0;
        std::size_t rejected = 0;
        std::size_t ignored = 0;
        std::size_t failed = 0;
        std::size_t pending = 0;
        std::size_t preserved = 0;
        std::size_t validRows = 0;
        std::size_t invalidRows = 0;
        std::size_t invalidNumberRows = 0;
        std::size_t invalidDescriptionRows = 0;
        std::size_t invalidDateRows = 0;
        std::size_t skippedRows = 0;
        std::size_t duplicateRows = 0;
        std::size_t inserts = 0;
        std::size_t updates = 0;
        std::size_t verified = 0;
        std::size_t unchangedRows = 0;
        std::size_t conflicts = 0;
        // Open rows dated after a terminal row of the same SSA: a stale file or a wrong date.
        std::size_t openAfterTerminalRows = 0;
        // The first kMaxExamples of openAfterTerminalRows.
        std::vector<ImportOpenAfterTerminal> openAfterTerminalExamples;
        std::size_t consolidated = 0;
        std::size_t noSurvivor = 0;
        // SSAs in the database when the run started and ended; empty when counting failed.
        std::optional<std::size_t> databaseSsasBefore;
        std::optional<std::size_t> databaseSsasAfter;
        // Active derivation relations after an import of derivadas sheets only; empty when the
        // graph was already stored (the unchanged sync does not count) or no sync ran.
        std::optional<std::size_t> activeDerivations;
        std::vector<ImportFileResult> files;
    };

    struct WorkflowResult {
        WorkflowStatus status = WorkflowStatus::NotImplemented;
        std::string message;
        bool warning = false;
        std::string diagnostic;
        std::optional<ImportSummary> importSummary;
        // Opt in only when every warning is informational; unknown warnings still block setup.
        bool informationalWarningOnly = false;
        // Owner 2026-12-17 (P189 c): the SSAs whose derivada_de names an SSA outside the
        // database; set by the orphan check only, for the status bar.
        std::optional<std::int64_t> orphanReferences;
        // Owner 2026-12-17 (P189 e): bytes of the database files before and after a compaction.
        struct CompactionBytes {
            std::uintmax_t before = 0;
            std::uintmax_t after = 0;
        };
        std::optional<CompactionBytes> compaction;
        // Owner 2026-12-17 (P191): the preview of "Substituir relacoes pela planilha" - active
        // relations that stay, relations of the files not active yet, and the (parent, child)
        // relations that would leave, sorted.
        struct DerivationsReplacement {
            std::size_t kept = 0;
            std::size_t added = 0;
            std::vector<std::pair<std::string, std::string>> removed;
            // Other relation reports of docs_entrada and processadas that the replacement moves
            // to docs_entrada/derivadas/substituidos, so "Reimportar tudo" no longer reads them.
            std::size_t reportsRetired = 0;
            // How many of `removed` each relation type of the report has; "" = stored without
            // type.
            std::map<std::string, std::size_t> removedByType;
        };
        std::optional<DerivationsReplacement> derivationsReplacement;

        [[nodiscard]] bool ok() const {
            return status == WorkflowStatus::Succeeded || status == WorkflowStatus::NoChanges;
        }
    };

    struct ImportExecutionOptions final {
        static constexpr std::size_t kDefaultRowsPerChunk = 1'000;
        static constexpr std::size_t kMaxRowsPerChunk = 1'000;
        static constexpr auto kDefaultSqliteBusyWait = std::chrono::milliseconds{3'000};
        static constexpr auto kMaxSqliteBusyWait = std::chrono::milliseconds{3'000};
        static constexpr auto kSqliteBusyRetryGranularity = std::chrono::milliseconds{5};

        std::size_t rowsPerChunk{kDefaultRowsPerChunk};
        std::chrono::milliseconds sqliteBusyWait{kDefaultSqliteBusyWait};

        [[nodiscard]] std::string validationError() const {
            if (rowsPerChunk == 0 || rowsPerChunk > kMaxRowsPerChunk) {
                return "rows_per_chunk must be between 1 and 1000";
            }
            if (sqliteBusyWait.count() < 0 || sqliteBusyWait > kMaxSqliteBusyWait) {
                return "sqlite_busy_wait_ms must be between 0 and 3000";
            }
            if (sqliteBusyWait.count() % kSqliteBusyRetryGranularity.count() != 0) {
                return "sqlite_busy_wait_ms must be a multiple of 5";
            }
            return {};
        }
    };

    enum class WorkflowProgressStage {
        Preparing,
        Discovering,
        CopyingDatabase,
        ProcessingFile,
        UpdatingAnalytics,
        Committing,
        PublishingDatabase,
        Consolidating,
        Completed,
    };

    enum class WorkflowProgressLevel { Information, Warning, Error };

    struct WorkflowProgress {
        WorkflowProgressStage stage = WorkflowProgressStage::Preparing;
        WorkflowProgressLevel level = WorkflowProgressLevel::Information;
        std::size_t currentFile = 0;
        std::size_t totalFiles = 0;
        int percentage = 0;
        std::string fileName;
        std::string status;
        std::string detail;
    };

    using WorkflowProgressCallback = std::function<void(const WorkflowProgress&)>;

    struct ImportExternalFilesRequest {
        std::vector<std::filesystem::path> files;
        ImportExecutionOptions execution;
        WorkflowProgressCallback progress;
    };

    // Owner 2026-12-17 (P191): "Importar derivadas" only adds relations (P189 d); "Substituir
    // relacoes pela planilha" first previews what would leave (writes nothing), then replaces the
    // relation report edges with the ones of the files.
    enum class DerivationsSheetMode { Add, PreviewReplace, Replace };

    struct ImportDerivationsRequest {
        std::vector<std::filesystem::path> files;
        ImportExecutionOptions execution;
        WorkflowProgressCallback progress;
        DerivationsSheetMode mode = DerivationsSheetMode::Add;
    };

    struct SamArtifact {
        std::filesystem::path path;
        std::string executorSector;
        std::size_t manifestRows = 0;
        std::size_t detailRows = 0;
        std::size_t withoutDetailRows = 0;
    };

    struct SamImportRequest {
        std::vector<SamArtifact> artifacts;
        std::size_t rowsPerChunk{ImportExecutionOptions::kDefaultRowsPerChunk};
        std::chrono::milliseconds sqliteBusyWait{ImportExecutionOptions::kDefaultSqliteBusyWait};
    };

    struct SamRefreshRequest {
        bool enabled = false;
        std::filesystem::path scrapReportRoot;
        std::filesystem::path caFile;
        std::string baseUrl;
        std::vector<std::string> executorSectors;
        std::string scope = "consulta";
        int intervalMinutes = kDefaultSamRefreshIntervalMinutes;
        std::chrono::milliseconds processTimeout{180'000};
        std::size_t rowsPerChunk{ImportExecutionOptions::kDefaultRowsPerChunk};
        std::chrono::milliseconds sqliteBusyWait{ImportExecutionOptions::kDefaultSqliteBusyWait};
    };

    struct SamFetchResult {
        WorkflowStatus status = WorkflowStatus::NotImplemented;
        std::string message;
        std::vector<SamArtifact> artifacts;
        std::string diagnostic;

        [[nodiscard]] bool ok() const {
            return status == WorkflowStatus::Succeeded;
        }
    };

    enum class RescanMode {
        Incremental,
        Full,
    };

    struct RescanRequest {
        RescanMode mode = RescanMode::Incremental;
        ImportExecutionOptions execution;
        WorkflowProgressCallback progress;
    };

    struct ExportFilteredListRequest {
        domain::SsaPageRequest query;
        std::vector<std::string> headerLabels;
        std::filesystem::path outputPath;
    };

    class IImportWorkflowPort {
      public:
        virtual ~IImportWorkflowPort() = default;

        [[nodiscard]] virtual WorkflowResult
        importExternalFiles(const ImportExternalFilesRequest& request,
                            std::stop_token stopToken = {}) = 0;
        [[nodiscard]] virtual WorkflowResult rescan(const RescanRequest& request,
                                                    std::stop_token stopToken = {}) = 0;
    };

    class ISamRefreshPort {
      public:
        virtual ~ISamRefreshPort() = default;

        [[nodiscard]] virtual SamFetchResult fetch(const SamRefreshRequest& request,
                                                   std::stop_token stopToken = {}) = 0;
        virtual bool discardArtifacts() = 0;
    };

    class ISamImportPort {
      public:
        virtual ~ISamImportPort() = default;

        [[nodiscard]] virtual WorkflowResult importSamArtifacts(const SamImportRequest& request,
                                                                std::stop_token stopToken = {}) = 0;
    };

    class IExportPort {
      public:
        virtual ~IExportPort() = default;

        [[nodiscard]] virtual WorkflowResult
        exportFilteredList(const ExportFilteredListRequest& request,
                           std::stop_token stopToken = {}) = 0;
    };

    class IDatabaseMaintenancePort {
      public:
        virtual ~IDatabaseMaintenancePort() = default;

        // Total: every imported table (SSAs, history, derivadas, import registry) and analytics.
        [[nodiscard]] virtual WorkflowResult resetDatabase(std::stop_token stopToken = {}) = 0;
        // Only the SSA table and analytics; history and derivadas stay (reset before 2026-11-11).
        [[nodiscard]] virtual WorkflowResult
        resetDatabaseKeepingHistory(std::stop_token stopToken = {}) = 0;
        [[nodiscard]] virtual WorkflowResult cleanData(std::stop_token stopToken = {}) = 0;
        [[nodiscard]] virtual WorkflowResult vacuumAnalyze(std::stop_token stopToken = {}) = 0;
        // Owner 2026-12-17 ("de banco travado etc tambem ali"): whether another writer holds the
        // database - the program's write lock (message database_write_lock_failed with its
        // holder) or a SQLite write lock of another program (database_sqlite_busy) - else
        // NoChanges; database_lock_unavailable when the lock file cannot be created. Writes
        // nothing; a write lock left by a process that died is taken over.
        [[nodiscard]] virtual WorkflowResult checkWriteLock(std::stop_token stopToken = {}) = 0;
    };

    class IDerivadasPort {
      public:
        virtual ~IDerivadasPort() = default;

        [[nodiscard]] virtual bool legacySpreadsheetConverterAvailable() const = 0;
        [[nodiscard]] virtual WorkflowResult
        importDerivations(const ImportDerivationsRequest& request,
                          std::stop_token stopToken = {}) = 0;
        [[nodiscard]] virtual WorkflowResult
        cleanOrphanDerivations(std::stop_token stopToken = {}) = 0;
    };

} // namespace ssa::ports
