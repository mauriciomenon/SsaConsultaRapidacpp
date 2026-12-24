// ImportFileStager: finds the spreadsheets of an import (selected files or the input folder),
// checks them and makes the private staging copies the import reads; also cleans those copies.

#pragma once

#include "infra/import/CancelableFileCopy.h"
#include "infra/import/ImportConsolidation.h"

#include <filesystem>
#include <stop_token>
#include <string>
#include <string_view>
#include <vector>

namespace ssa::infra::importing {

    // The most files in one import batch. The stager and the workflow port cut a larger request
    // into batches of this size.
    inline constexpr std::size_t kMaxImportFilesPerBatch = 64;

    struct StagedImportFile {
        std::filesystem::path workbookPath;
        std::vector<std::filesystem::path> consolidationSources;
        bool ownedByStager = false;
        std::string originalFilename;
        std::string sourceModifiedTimestamp;
        std::size_t summaryIndex = 0;
        std::string sourceCreatedTimestamp;
        std::filesystem::path consolidationFilename;
        // Root files of docs_entrada only: their state when found, checked again by the plan.
        std::vector<ImportSourceSnapshot> sourceSnapshots;
        // The file as found (selected file, docs_entrada or processadas), never the staged
        // copy whose name carries the read order: a stable identity of the source.
        std::filesystem::path originalPath;
        std::string deferredReason;
        std::string deferredDiagnostic;
    };

    struct ImportStagingResult {
        std::vector<StagedImportFile> files;
        std::vector<std::string> discoveredXlsxSources;
        std::size_t discovered = 0;
        std::size_t legacyXls = 0;
        std::size_t convertedXls = 0;
        std::size_t failedLegacyXls = 0;
        std::size_t unsupported = 0;
        std::size_t failedCopies = 0;
        bool warning = false;
        bool operationalFailure = false;
        std::string rejectionReason;
        std::string diagnostic;
    };

    // True when `staged` is a private staging copy (tagged or untagged) of `original`.
    [[nodiscard]] bool isStagedCopyOf(const std::filesystem::path& staged,
                                      const std::filesystem::path& original);

    class ImportFileStager final {
      public:
        // `stagingOwner` tags the private copies with the database whose journal moves them,
        // so the cleanup of another database sharing this input folder leaves them alone.
        // Empty keeps untagged names, removed by any cleanup.
        explicit ImportFileStager(std::filesystem::path inputFolder,
                                  FileCopyFirstChunkWrittenHook afterFirstChunkWritten = {},
                                  std::string stagingOwner = {});

        [[nodiscard]] ImportStagingResult
        stageExternalFiles(const std::vector<std::filesystem::path>& files,
                           const std::stop_token& stopToken = {}) const;
        [[nodiscard]] ImportStagingResult
        validateInputDirectory(const std::stop_token& stopToken = {}) const;
        [[nodiscard]] ImportStagingResult stageInputFiles(const std::stop_token& stopToken = {},
                                                          bool includeProcessed = false) const;
        [[nodiscard]] std::string discardOwnedArtifacts(const ImportStagingResult& staging) const;
        // Keep a successfully consumed copy as an input source, outside stale staging cleanup.
        [[nodiscard]] std::string retainOwnedSource(const StagedImportFile& file) const;

      private:
        struct StagedDestinationRequest {
            std::filesystem::path source;
            std::string_view batchPrefix;
            std::size_t fileIndex = 0;
        };

        [[nodiscard]] std::filesystem::path
        stagedDestination(const StagedDestinationRequest& request) const;

        std::filesystem::path inputFolder_;
        FileCopyFirstChunkWrittenHook afterFirstChunkWritten_;
        std::string stagingOwner_;
    };

} // namespace ssa::infra::importing
