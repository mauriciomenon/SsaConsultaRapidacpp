// Implementation of ImportFileStager: staging names, discovery of input files, copies and
// cleanup of stale staging artifacts.

#include "infra/import/ImportFileStager.h"

#include "infra/import/CancelableFileCopy.h"
#include "infra/import/ImportPathValidation.h"
#include "infra/import/SourceFileCapture.h"
#include "qt/FilesystemPath.h"

#include <QDateTime>
#include <QFileInfo>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <system_error>

namespace ssa::infra::importing {

    namespace {

        constexpr std::uintmax_t kMaxImportBatchBytes = 1024ULL * 1024ULL * 1024ULL;
        static_assert(kMaxSourceFileBytes == 134217728ULL && kMaxImportBatchBytes == 1073741824ULL,
                      "preflightFiles spells both limits in its rejection reasons");

        bool isXlsxFile(const std::filesystem::path& path) {
            return lowercaseExtension(path) == ".xlsx";
        }

        bool isLegacyXlsFile(const std::filesystem::path& path) {
            return lowercaseExtension(path) == ".xls";
        }

        bool isExcelLockFile(const std::filesystem::path& path) {
            return qt::toQString(path.filename()).startsWith(QStringLiteral("~$"));
        }

        // Untagged: .ssa-staged-<stem>_<batch>_<n>.xlsx; tagged: .ssa-staged@<owner>-<stem>_...
        constexpr QLatin1StringView kUntaggedStagingPrefix{".ssa-staged-"};
        constexpr QLatin1StringView kTaggedStagingPrefix{".ssa-staged@"};

        QString stagingPrefixFor(const std::string& owner) {
            return owner.empty() ? QString{kUntaggedStagingPrefix}
                                 : QString{kTaggedStagingPrefix} + QString::fromStdString(owner) +
                                       QLatin1Char('-');
        }

        // The part after the staging prefix (<stem>_<batch>_<n>.xlsx), or empty when the name
        // is not a staging copy.
        QString stagedCopyRemainder(const std::filesystem::path& path) {
            const auto name = qt::toQString(path.filename());
            if (name.startsWith(kUntaggedStagingPrefix)) {
                return name.mid(kUntaggedStagingPrefix.size());
            }
            if (name.startsWith(kTaggedStagingPrefix)) {
                const auto ownerEnd = name.indexOf(QLatin1Char('-'), kTaggedStagingPrefix.size());
                return ownerEnd < 0 ? QString{} : name.mid(ownerEnd + 1);
            }
            return {};
        }

        // A staging copy, or one a crash interrupted: CancelableFileCopy writes it first as
        // <staged name>.XXXXXX.part.
        bool isOwnedStagingArtifact(const std::filesystem::path& path) {
            const bool interruptedCopy =
                lowercaseExtension(path) == ".part" && isXlsxFile(path.stem().stem());
            return (isXlsxFile(path) || interruptedCopy) && !stagedCopyRemainder(path).isEmpty();
        }

        // A tagged copy of another database stays: its journal may still have to move it.
        bool isRemovableStagingArtifact(const std::filesystem::path& path,
                                        const std::string& owner) {
            if (!isOwnedStagingArtifact(path)) {
                return false;
            }
            const auto name = qt::toQString(path.filename());
            return !name.startsWith(kTaggedStagingPrefix) ||
                   name.startsWith(stagingPrefixFor(owner));
        }

        void recordDiscoveredFile(ImportStagingResult& result, const std::filesystem::path& path) {
            if (isExcelLockFile(path)) {
                ++result.unsupported;
                return;
            }
            if (isLegacyXlsFile(path)) {
                ++result.legacyXls;
                return;
            }
            if (!isXlsxFile(path)) {
                ++result.unsupported;
                return;
            }
            result.discoveredXlsxSources.push_back(qt::toUtf8(path.filename()));
        }

        std::string sourceModifiedTimestamp(const std::filesystem::path& source,
                                            std::error_code& error) {
            const QFileInfo information{qt::toQString(source)};
            if (!information.exists()) {
                error = std::make_error_code(std::errc::no_such_file_or_directory);
                return {};
            }
            const auto modified = information.lastModified();
            if (!modified.isValid()) {
                error = std::make_error_code(std::errc::invalid_argument);
                return {};
            }
            const auto encoded =
                modified.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")).toUtf8();
            return {encoded.constData(), static_cast<std::size_t>(encoded.size())};
        }

        std::string sourceCreatedTimestamp(const std::filesystem::path& source) {
            const QFileInfo information{qt::toQString(source)};
            const auto created = information.birthTime();
            if (!created.isValid()) {
                return {};
            }
            const auto encoded =
                created.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")).toUtf8();
            return {encoded.constData(), static_cast<std::size_t>(encoded.size())};
        }

        std::string batchPrefix() {
            static std::atomic_uint64_t sequence{0};
            const auto now = std::chrono::system_clock::now().time_since_epoch();
            return std::to_string(
                       std::chrono::duration_cast<std::chrono::nanoseconds>(now).count()) +
                   "_" + std::to_string(sequence.fetch_add(1, std::memory_order_relaxed));
        }

        // Only external picks carry the total cap: the input and processed folders are the
        // whole corpus, which a full rescan must read without a size limit.
        std::string preflightFiles(const std::vector<std::filesystem::path>& files,
                                   const std::stop_token& stopToken, std::string& diagnostic,
                                   const bool capBatchBytes) {
            if (stopToken.stop_requested()) {
                return "canceled";
            }
            std::uintmax_t totalBytes = 0;
            for (const auto& file : files) {
                if (stopToken.stop_requested()) {
                    return "canceled";
                }
                std::error_code error;
                const auto status = std::filesystem::symlink_status(file, error);
                if (error) {
                    if (error == std::errc::no_such_file_or_directory) {
                        appendDiagnostic(diagnostic,
                                         "cannot read import file size: " + error.message());
                        return "file_size_unavailable";
                    }
                    appendDiagnostic(diagnostic,
                                     "cannot inspect import source: " + error.message());
                    return "source_status_unavailable";
                }
                if (std::filesystem::is_symlink(status)) {
                    return "source_symlink";
                }
                if (!std::filesystem::is_regular_file(status)) {
                    return "source_not_regular";
                }
                const auto fileBytes = std::filesystem::file_size(file, error);
                if (error) {
                    appendDiagnostic(diagnostic,
                                     "cannot read import file size: " + error.message());
                    return "file_size_unavailable";
                }
                if (fileBytes > kMaxSourceFileBytes) {
                    return "file_too_large max_bytes=134217728";
                }
                if (capBatchBytes && totalBytes > kMaxImportBatchBytes - fileBytes) {
                    return "batch_too_large max_bytes=1073741824";
                }
                totalBytes += fileBytes;
            }
            return {};
        }

        std::string cleanupOwnedArtifacts(const ImportStagingResult& result) {
            std::string diagnostic;
            std::error_code error;
            for (const auto& staged : result.files) {
                if (!staged.ownedByStager) {
                    continue;
                }
                std::filesystem::remove(staged.workbookPath, error);
                if (error) {
                    appendDiagnostic(diagnostic,
                                     "staging cleanup failed operation=remove_owned_staging path=" +
                                         qt::toUtf8(staged.workbookPath) +
                                         " error=" + error.message() + " pending=true");
                }
                error.clear();
            }
            return diagnostic;
        }

        void cancelStaging(ImportStagingResult& result) {
            const auto cleanupDiagnostic = cleanupOwnedArtifacts(result);
            appendDiagnostic(result.diagnostic, cleanupDiagnostic);
            result.files.clear();
            if (!cleanupDiagnostic.empty() || result.rejectionReason == "staging_cleanup_failed") {
                result.rejectionReason = "staging_cleanup_failed";
            } else {
                result.rejectionReason = "canceled";
            }
        }

        // Failure texts of one directory scan: the rejection reasons and the diagnostic prefixes.
        struct DirectoryScanTexts final {
            std::string_view entryReason;
            std::string_view symlinkStatusText;
            std::string_view fileStatusText;
            std::string_view scanReason;
            std::string_view scanText;
        };

        using ScannedEntryVisitor = std::function<void(const std::filesystem::directory_entry&,
                                                       bool isSymlink, bool isRegular)>;

        // Visits every entry of the directory. False when the scan stopped: canceled, or an
        // entry or the iteration failed, with the reason and diagnostic in `result`.
        bool scanDirectory(const std::filesystem::directory_iterator& iterator,
                           const std::stop_token& stopToken, const DirectoryScanTexts& texts,
                           ImportStagingResult& result, const ScannedEntryVisitor& visit) {
            const auto fail = [&result](const std::string_view reason, const std::string_view text,
                                        const std::error_code& error) {
                result.failedCopies = 1;
                result.operationalFailure = true;
                result.rejectionReason = reason;
                appendDiagnostic(result.diagnostic, std::string{text} + error.message());
                return false;
            };
            std::error_code error;
            for (auto current = iterator, end = std::filesystem::directory_iterator{};
                 current != end;) {
                if (stopToken.stop_requested()) {
                    result.rejectionReason = "canceled";
                    return false;
                }
                const auto& entry = *current;
                const bool entryIsSymlink = entry.is_symlink(error);
                if (error) {
                    return fail(texts.entryReason, texts.symlinkStatusText, error);
                }
                const bool entryIsRegular = entry.is_regular_file(error);
                if (error) {
                    return fail(texts.entryReason, texts.fileStatusText, error);
                }
                visit(entry, entryIsSymlink, entryIsRegular);
                current.increment(error);
                if (error) {
                    return fail(texts.scanReason, texts.scanText, error);
                }
            }
            return true;
        }

    } // namespace

    bool isStagedCopyOf(const std::filesystem::path& staged,
                        const std::filesystem::path& original) {
        const auto remainder = stagedCopyRemainder(staged);
        return !remainder.isEmpty() &&
               remainder.startsWith(qt::toQString(original.stem()) + QStringLiteral("_")) &&
               staged.extension() == original.extension();
    }

    ImportFileStager::ImportFileStager(std::filesystem::path inputFolder,
                                       FileCopyFirstChunkWrittenHook afterFirstChunkWritten,
                                       std::string stagingOwner)
        : inputFolder_(std::move(inputFolder)),
          afterFirstChunkWritten_(std::move(afterFirstChunkWritten)),
          stagingOwner_(std::move(stagingOwner)) {}

    ImportStagingResult
    ImportFileStager::stageExternalFiles(const std::vector<std::filesystem::path>& files,
                                         const std::stop_token& stopToken) const {
        ImportStagingResult result;
        result.discovered = files.size();
        for (const auto& source : files) {
            recordDiscoveredFile(result, source);
        }
        result.rejectionReason = preflightFiles(files, stopToken, result.diagnostic, true);
        if (!result.rejectionReason.empty()) {
            result.operationalFailure = result.rejectionReason == "file_size_unavailable" ||
                                        result.rejectionReason == "source_status_unavailable";
            return result;
        }
        result.rejectionReason = inputDirectoryRejectionReason(inputFolder_, result.diagnostic);
        if (!result.rejectionReason.empty()) {
            result.failedCopies = files.size();
            result.operationalFailure =
                result.rejectionReason == "input_directory_status_unavailable";
            return result;
        }
        std::error_code error;
        std::filesystem::create_directories(inputFolder_, error);
        if (error) {
            result.failedCopies = files.size();
            result.operationalFailure = true;
            result.rejectionReason = "input_directory_create_failed";
            appendDiagnostic(result.diagnostic,
                             "cannot create input directory: " + error.message());
            return result;
        }

        std::size_t fileIndex = 0;
        std::size_t summaryIndex = 0;
        for (std::size_t batchStart = 0; batchStart < files.size();
             batchStart += kMaxImportFilesPerBatch) {
            const auto prefix = batchPrefix();
            const auto batchEnd = (std::min)(files.size(), batchStart + kMaxImportFilesPerBatch);
            for (std::size_t sourceIndex = batchStart; sourceIndex < batchEnd; ++sourceIndex) {
                const auto& source = files[sourceIndex];
                if (stopToken.stop_requested()) {
                    cancelStaging(result);
                    return result;
                }
                if (isExcelLockFile(source)) {
                    continue;
                }
                const bool isXlsx = isXlsxFile(source);
                const auto currentSummaryIndex = summaryIndex;
                summaryIndex += isXlsx ? 1 : 0;
                const auto filename = source.filename();
                if (!isSafeImportFilename(filename)) {
                    ++result.failedCopies;
                    continue;
                }
                if (isLegacyXlsFile(source) || !isXlsx) {
                    continue;
                }
                const auto destination = stagedDestination({source, prefix, fileIndex});
                ++fileIndex;
                error.clear();
                const auto timestamp = sourceModifiedTimestamp(source, error);
                const auto created = sourceCreatedTimestamp(source);
                if (error) {
                    ++result.failedCopies;
                    result.operationalFailure = true;
                    appendDiagnostic(result.diagnostic,
                                     "cannot read source modification time: " + error.message());
                    continue;
                }
                const auto copy =
                    copyFileAtomically({source, destination, afterFirstChunkWritten_}, stopToken);
                if (copy.status == FileCopyStatus::Canceled) {
                    cancelStaging(result);
                    return result;
                }
                if (copy.status == FileCopyStatus::Deferred) {
                    // Preserve the source and route the deferral through per-file isolation.
                    result.files.push_back({source,
                                            {},
                                            false,
                                            qt::toUtf8(source.filename()),
                                            timestamp,
                                            currentSummaryIndex,
                                            created});
                    auto& deferred = result.files.back();
                    deferred.originalPath = source;
                    deferred.deferredReason = copy.reason;
                    deferred.deferredDiagnostic = copy.diagnostic;
                    continue;
                }
                if (!copy.ok()) {
                    ++result.failedCopies;
                    result.operationalFailure = true;
                    appendDiagnostic(result.diagnostic, copy.diagnostic);
                    if (copy.status == FileCopyStatus::CleanupFailed) {
                        result.rejectionReason = "staging_cleanup_failed";
                        cancelStaging(result);
                        return result;
                    }
                    if (stopToken.stop_requested()) {
                        cancelStaging(result);
                        return result;
                    }
                    continue;
                }
                result.files.push_back({destination,
                                        {destination},
                                        true,
                                        qt::toUtf8(source.filename()),
                                        copy.sourceSnapshot->modifiedTimestamp(),
                                        currentSummaryIndex,
                                        copy.sourceSnapshot->createdTimestamp(),
                                        source.filename()});
                result.files.back().originalPath = source;
            }
        }
        if (stopToken.stop_requested()) {
            cancelStaging(result);
        }
        return result;
    }

    std::string ImportFileStager::discardOwnedArtifacts(const ImportStagingResult& staging) const {
        return cleanupOwnedArtifacts(staging);
    }

    std::string ImportFileStager::retainOwnedSource(const StagedImportFile& file) const {
        if (!file.ownedByStager) {
            return {};
        }
        auto destination =
            inputFolder_ / qt::toFileSystemPath(QString::fromStdString(file.originalFilename));
        if (QFileInfo::exists(qt::toQString(destination))) {
            destination =
                inputFolder_ / qt::toFileSystemPath(stagedCopyRemainder(file.workbookPath));
        }
        QFile source(qt::toQString(file.workbookPath));
        if (!source.rename(qt::toQString(destination))) {
            return "cannot retain imported source " + file.originalFilename + ": " +
                   source.errorString().toStdString();
        }
        return {};
    }

    ImportStagingResult
    ImportFileStager::validateInputDirectory(const std::stop_token& stopToken) const {
        ImportStagingResult result;
        if (stopToken.stop_requested()) {
            result.rejectionReason = "canceled";
            return result;
        }
        result.rejectionReason = inputDirectoryRejectionReason(inputFolder_, result.diagnostic);
        if (!result.rejectionReason.empty()) {
            result.failedCopies = 1;
            result.operationalFailure =
                result.rejectionReason == "input_directory_status_unavailable";
        }
        return result;
    }

    ImportStagingResult ImportFileStager::stageInputFiles(const std::stop_token& stopToken,
                                                          const bool includeProcessed) const {
        auto result = validateInputDirectory(stopToken);
        if (!result.rejectionReason.empty()) {
            return result;
        }
        std::error_code error;
        const bool inputExists = std::filesystem::exists(inputFolder_, error);
        if (error) {
            result.failedCopies = 1;
            result.operationalFailure = true;
            result.rejectionReason = "input_directory_status_unavailable";
            appendDiagnostic(result.diagnostic,
                             "cannot inspect input directory existence: " + error.message());
            return result;
        }
        if (!inputExists) {
            return result;
        }
        const bool inputIsDirectory = std::filesystem::is_directory(inputFolder_, error);
        if (error || !inputIsDirectory) {
            result.failedCopies = 1;
            result.operationalFailure = static_cast<bool>(error);
            if (error) {
                result.rejectionReason = "input_directory_status_unavailable";
                appendDiagnostic(result.diagnostic,
                                 "cannot inspect input directory type: " + error.message());
            } else {
                result.rejectionReason = "input_directory_not_directory";
            }
            return result;
        }
        std::filesystem::directory_iterator staleIterator(inputFolder_, error);
        if (error) {
            result.failedCopies = 1;
            result.operationalFailure = true;
            result.rejectionReason = "input_directory_unreadable";
            appendDiagnostic(result.diagnostic,
                             "cannot scan stale staging artifacts: " + error.message());
            return result;
        }
        for (auto iterator = staleIterator, end = std::filesystem::directory_iterator{};
             iterator != end;) {
            if (stopToken.stop_requested()) {
                result.rejectionReason = "canceled";
                return result;
            }
            const auto& entry = *iterator;
            // Only a regular file: a folder that happens to carry a staging name is the user's.
            std::error_code statusError;
            const bool regularFile =
                std::filesystem::is_regular_file(entry.symlink_status(statusError)) && !statusError;
            if (!regularFile || !isRemovableStagingArtifact(entry.path(), stagingOwner_)) {
                iterator.increment(error);
                if (error) {
                    result.failedCopies = 1;
                    result.operationalFailure = true;
                    result.rejectionReason = "staging_cleanup_scan_failed";
                    appendDiagnostic(result.diagnostic,
                                     "cannot continue scanning stale staging artifacts: " +
                                         error.message());
                    return result;
                }
                continue;
            }
            std::error_code removeError;
            if (!std::filesystem::remove(entry.path(), removeError) && removeError) {
                result.failedCopies = 1;
                result.operationalFailure = true;
                result.rejectionReason = "staging_cleanup_failed";
                appendDiagnostic(result.diagnostic,
                                 "staging cleanup failed operation=remove_abandoned_staging path=" +
                                     qt::toUtf8(entry.path()) + " error=" + removeError.message() +
                                     " pending=true");
                return result;
            }
            iterator.increment(error);
            if (error) {
                result.failedCopies = 1;
                result.operationalFailure = true;
                result.rejectionReason = "staging_cleanup_scan_failed";
                appendDiagnostic(result.diagnostic,
                                 "cannot continue scanning stale staging artifacts: " +
                                     error.message());
                return result;
            }
        }
        error.clear();
        std::vector<std::filesystem::path> candidates;
        std::filesystem::directory_iterator iterator(inputFolder_, error);
        if (error) {
            result.failedCopies = 1;
            result.operationalFailure = true;
            result.rejectionReason = "input_directory_unreadable";
            appendDiagnostic(result.diagnostic, "cannot scan input directory: " + error.message());
            return result;
        }
        constexpr DirectoryScanTexts kInputScanTexts{
            .entryReason = "input_entry_status_unavailable",
            .symlinkStatusText = "cannot inspect input entry symlink status: ",
            .fileStatusText = "cannot inspect input entry file status: ",
            .scanReason = "input_directory_scan_failed",
            .scanText = "cannot continue scanning input directory: ",
        };
        const bool inputScanned =
            scanDirectory(iterator, stopToken, kInputScanTexts, result,
                          [&](const std::filesystem::directory_entry& entry,
                              const bool entryIsSymlink, const bool entryIsRegular) {
                              if (entryIsSymlink) {
                                  ++result.discovered;
                                  ++result.unsupported;
                              } else if (entryIsRegular && !isOwnedStagingArtifact(entry.path())) {
                                  // Staging copies left by the cleanup belong to another database's
                                  // journal; importing them here would also move them away from it.
                                  ++result.discovered;
                                  candidates.push_back(entry.path());
                                  recordDiscoveredFile(result, entry.path());
                              }
                          });
        if (!inputScanned) {
            return result;
        }
        std::ranges::sort(candidates);

        std::vector<std::filesystem::path> processedWorkbooks;
        const auto processedDirectory = inputFolder_ / "processadas";
        const auto processedStatus = std::filesystem::symlink_status(processedDirectory, error);
        if (includeProcessed && error && error != std::errc::no_such_file_or_directory) {
            result.failedCopies = 1;
            result.operationalFailure = true;
            result.rejectionReason = "processed_directory_status_unavailable";
            appendDiagnostic(result.diagnostic,
                             "cannot inspect processed directory: " + error.message());
            return result;
        }
        error.clear();
        if (includeProcessed && std::filesystem::is_symlink(processedStatus)) {
            result.rejectionReason = "processed_directory_symlink";
            return result;
        } else if (includeProcessed && std::filesystem::exists(processedStatus)) {
            if (!std::filesystem::is_directory(processedStatus)) {
                result.failedCopies = 1;
                result.rejectionReason = "processed_directory_not_directory";
                return result;
            }
            std::filesystem::directory_iterator processedIterator(processedDirectory, error);
            if (error) {
                result.failedCopies = 1;
                result.operationalFailure = true;
                result.rejectionReason = "processed_directory_unreadable";
                appendDiagnostic(result.diagnostic,
                                 "cannot scan processed directory: " + error.message());
                return result;
            }
            constexpr DirectoryScanTexts kProcessedScanTexts{
                .entryReason = "processed_entry_status_unavailable",
                .symlinkStatusText = "cannot inspect processed entry: ",
                .fileStatusText = "cannot inspect processed entry: ",
                .scanReason = "processed_directory_scan_failed",
                .scanText = "cannot continue scanning processed directory: ",
            };
            const bool processedScanned = scanDirectory(
                processedIterator, stopToken, kProcessedScanTexts, result,
                [&](const std::filesystem::directory_entry& entry, const bool entryIsSymlink,
                    const bool entryIsRegular) {
                    if (!entryIsSymlink && entryIsRegular && isXlsxFile(entry.path())) {
                        ++result.discovered;
                        processedWorkbooks.push_back(entry.path());
                        recordDiscoveredFile(result, entry.path());
                    }
                });
            if (!processedScanned) {
                return result;
            }
            std::ranges::sort(processedWorkbooks);
        }

        std::vector<std::filesystem::path> importCandidates;
        std::ranges::copy_if(
            candidates, std::back_inserter(importCandidates),
            [](const auto& path) { return !isExcelLockFile(path) && isXlsxFile(path); });
        importCandidates.insert(importCandidates.end(), processedWorkbooks.begin(),
                                processedWorkbooks.end());
        result.discoveredXlsxSources.clear();
        result.discoveredXlsxSources.reserve(importCandidates.size());
        for (const auto& path : importCandidates) {
            result.discoveredXlsxSources.push_back(qt::toUtf8(path.filename()));
        }
        result.rejectionReason =
            preflightFiles(importCandidates, stopToken, result.diagnostic, false);
        if (!result.rejectionReason.empty()) {
            result.operationalFailure = result.rejectionReason == "file_size_unavailable" ||
                                        result.rejectionReason == "source_status_unavailable";
            return result;
        }

        std::size_t summaryIndex = 0;
        for (const auto& path : candidates) {
            if (stopToken.stop_requested()) {
                cancelStaging(result);
                return result;
            }
            if (isExcelLockFile(path)) {
                continue;
            }
            if (isLegacyXlsFile(path)) {
                continue;
            }
            if (isXlsxFile(path)) {
                const auto currentSummaryIndex = summaryIndex++;
                error.clear();
                const auto timestamp = sourceModifiedTimestamp(path, error);
                const auto created = sourceCreatedTimestamp(path);
                std::optional<FileIdentitySnapshot> identity;
                std::filesystem::file_time_type modified;
                if (!error) {
                    identity = inspectFileIdentity(path, error);
                }
                if (!error) {
                    modified = std::filesystem::last_write_time(path, error);
                }
                if (error || !identity) {
                    ++result.failedCopies;
                    result.operationalFailure = true;
                    appendDiagnostic(result.diagnostic,
                                     "cannot read source identity or modification time: " +
                                         error.message());
                    continue;
                }
                result.files.push_back({path,
                                        {path},
                                        false,
                                        qt::toUtf8(path.filename()),
                                        timestamp,
                                        currentSummaryIndex,
                                        created,
                                        path.filename(),
                                        {{identity->value, identity->size, modified}}});
                result.files.back().originalPath = path;
                continue;
            }
        }
        for (const auto& path : processedWorkbooks) {
            error.clear();
            const auto timestamp = sourceModifiedTimestamp(path, error);
            const auto created = sourceCreatedTimestamp(path);
            if (error) {
                ++result.failedCopies;
                result.operationalFailure = true;
                appendDiagnostic(result.diagnostic,
                                 "cannot read source modification time: " + error.message());
                continue;
            }
            result.files.push_back({path, {}, false, qt::toUtf8(path.filename()), timestamp});
            result.files.back().sourceCreatedTimestamp = created;
            result.files.back().summaryIndex = summaryIndex++;
            result.files.back().consolidationFilename = path.filename();
            result.files.back().originalPath = path;
        }
        if (stopToken.stop_requested()) {
            cancelStaging(result);
            return result;
        }
        std::ranges::sort(result.files, {}, &StagedImportFile::workbookPath);
        return result;
    }

    std::filesystem::path
    ImportFileStager::stagedDestination(const StagedDestinationRequest& request) const {
        std::filesystem::path candidateName = qt::toFileSystemPath(stagingPrefixFor(stagingOwner_));
        candidateName += request.source.stem();
        candidateName += "_";
        candidateName += request.batchPrefix;
        candidateName += "_";
        candidateName += std::to_string(request.fileIndex);
        candidateName += request.source.extension();
        return inputFolder_ / candidateName;
    }

} // namespace ssa::infra::importing
