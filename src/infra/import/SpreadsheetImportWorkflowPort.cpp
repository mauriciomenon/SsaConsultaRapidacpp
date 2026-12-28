// Implementation of SpreadsheetImportWorkflowPort: the import, SAM import and rescan flows, with
// the import lock, progress reports and the resume of a pending consolidation.

#include "infra/import/SpreadsheetImportWorkflowPort.h"

#include "domain/SsaTypes.h"
#include "domain/WhitespaceTrim.h"
#include "infra/LockFileWait.h"
#include "infra/import/DerivadasSourceReader.h"
#include "infra/import/ImportPathValidation.h"
#include "infra/import/SourceFileCapture.h"
#include "infra/import/SsaSpreadsheetMapper.h"
#include "infra/import/XlsxPackage.h"
#include "infra/import/XlsxWorkbookReader.h"
#include "infra/sqlite/SqliteActivityAnalyticsProjection.h"
#include "infra/sqlite/SqliteConnection.h"
#include "infra/sqlite/SqliteDatabaseBackup.h"
#include "infra/sqlite/SqliteDatabaseWriteLock.h"
#include "infra/sqlite/SqliteDerivadasSync.h"
#include "infra/sqlite/SqliteImportRegistry.h"
#include "infra/sqlite/SqliteProgressHandler.h"
#include "infra/sqlite/SqliteRescanChangeClassifier.h"
#include "ports/OperationError.h"
#include "ports/WorkflowCodes.h"
#include "qt/FilesystemPath.h"

#include <QByteArray>
#include <QCryptographicHash>
#include <QDate>
#include <QDateTime>
#include <QDebug>
#include <QFileInfo>
#include <QLockFile>
#include <QTemporaryDir>

#include <sqlite3.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <fstream>
#include <iterator>
#include <memory>
#include <sstream>
#include <string_view>
#include <system_error>
#include <thread>
#include <tuple>
#include <utility>

namespace ssa::infra::importing {

    namespace {

        namespace reasons = ports::import_reason;

        struct WorkflowFailure {
            std::size_t failedFiles = 0;
            std::string_view error = {};
        };

        struct PendingImportOutcome {
            const StagedImportFile* file = nullptr;
            bool hasValidRows = false;
            std::size_t summaryIndex = 0;
        };

        constexpr std::size_t kFileComparisonBlockBytes = std::size_t{64} * 1024;
        // Lock review 2026-12-17 (P2-2): the import lock file Windows is still deleting after the
        // previous batch of the same run released it is tried again for a moment; another import
        // holds it for minutes, so the wait stays short.
        constexpr std::chrono::milliseconds kImportLockWait{1000};

        // Percent of the progress bar at each step of an import or a rescan. The files of a run
        // share kProgressFilesStart .. kProgressFilesStart + kProgressFilesSpan, one part per
        // file; the write of their SSAs takes the next kProgressWritingSpan (P180 (d), owner
        // 2026-12-16: the bar moves during the write); kProgressOfCurrentFile asks
        // reportProgress for the part of the current file, kProgressOfWrittenRun for the part
        // of the run whose files are read and written.
        constexpr int kProgressOfWrittenRun = -2;
        constexpr int kProgressOfCurrentFile = -1;
        constexpr int kProgressNone = 0;
        constexpr int kProgressCheckingConsolidation = 3;
        constexpr int kProgressAfterDiscovery = 5;
        constexpr int kProgressCopyingDatabase = 8;
        constexpr int kProgressFilesStart = 10;
        constexpr int kProgressFilesSpan = 70;
        constexpr int kProgressWritingSpan = 8;
        constexpr int kProgressRescanUpdatingAnalytics = 88;
        constexpr int kProgressRescanCommitting = 89;
        constexpr int kProgressPublishingDatabase = 90;
        constexpr int kProgressConsolidating = 95;
        constexpr int kProgressCompleted = 100;
        static_assert(kProgressFilesStart + kProgressFilesSpan + kProgressWritingSpan <=
                          kProgressRescanUpdatingAnalytics,
                      "the analytics of a rescan come after its write on the bar");

        // The part of the bar a run reached with filesRead of totalFiles read and filesWritten
        // of them written (a fraction during a write). The files of the earlier batches of an
        // import count as read and written, so the bar never goes back from one batch to the
        // next.
        [[nodiscard]] int runProgressPercent(const std::size_t filesRead, const double filesWritten,
                                             const std::size_t totalFiles) {
            if (totalFiles == 0) {
                return kProgressFilesStart;
            }
            return kProgressFilesStart +
                   static_cast<int>((kProgressFilesSpan * static_cast<double>(filesRead) +
                                     kProgressWritingSpan * filesWritten) /
                                    static_cast<double>(totalFiles));
        }

        enum class FileContentsComparison {
            Same,
            Different,
            Canceled,
            Failed,
        };

        enum class DatabaseSnapshotPhase {
            InitialCopy,
            Publication,
        };

        [[nodiscard]] bool isRecoveryCopyCandidate(const StagedImportFile& selected,
                                                   const ImportConsolidationMove& pending) {
            const auto sourceName = qt::toQString(pending.source.filename());
            if (sourceName == qt::toQString(selected.consolidationFilename)) {
                return true;
            }
            return isStagedCopyOf(pending.source, selected.consolidationFilename);
        }

        [[nodiscard]] FileContentsComparison
        compareFileContents(const std::filesystem::path& first, const std::filesystem::path& second,
                            const std::stop_token& stopToken, std::string& diagnostic) {
            std::error_code error;
            const auto firstSize = std::filesystem::file_size(first, error);
            if (error) {
                diagnostic = "cannot inspect staged recovery candidate";
                return FileContentsComparison::Failed;
            }
            const auto secondSize = std::filesystem::file_size(second, error);
            if (error == std::errc::no_such_file_or_directory) {
                // A pending source already moved by a crashed consolidation cannot be a
                // duplicate of the selected file; the journal resume completes that move.
                return FileContentsComparison::Different;
            }
            if (error) {
                diagnostic = "cannot inspect pending recovery source";
                return FileContentsComparison::Failed;
            }
            if (firstSize != secondSize) {
                return FileContentsComparison::Different;
            }
            std::ifstream firstInput(first, std::ios::binary);
            std::ifstream secondInput(second, std::ios::binary);
            if (!firstInput || !secondInput) {
                diagnostic = "cannot open recovery duplicate candidate";
                return FileContentsComparison::Failed;
            }
            std::array<char, kFileComparisonBlockBytes> firstBuffer{};
            std::array<char, kFileComparisonBlockBytes> secondBuffer{};
            for (;;) {
                if (stopToken.stop_requested()) {
                    return FileContentsComparison::Canceled;
                }
                firstInput.read(firstBuffer.data(),
                                static_cast<std::streamsize>(firstBuffer.size()));
                secondInput.read(secondBuffer.data(),
                                 static_cast<std::streamsize>(secondBuffer.size()));
                const auto firstBytes = firstInput.gcount();
                const auto secondBytes = secondInput.gcount();
                if (firstBytes != secondBytes) {
                    return FileContentsComparison::Different;
                }
                if (firstBytes == 0) {
                    break;
                }
                if (!std::equal(firstBuffer.begin(), firstBuffer.begin() + firstBytes,
                                secondBuffer.begin())) {
                    return FileContentsComparison::Different;
                }
            }
            if (!firstInput.eof() || !secondInput.eof()) {
                diagnostic = "cannot read recovery duplicate candidate";
                return FileContentsComparison::Failed;
            }
            return FileContentsComparison::Same;
        }

        [[nodiscard]] FileContentsComparison
        compareSelectedStaging(const StagedImportFile& selected,
                               const ImportConsolidationMove& pending,
                               const std::stop_token& stopToken, std::string& diagnostic) {
            std::error_code error;
            if (std::filesystem::equivalent(selected.workbookPath, pending.source, error) &&
                !error) {
                return FileContentsComparison::Same;
            }
            if (!isRecoveryCopyCandidate(selected, pending)) {
                return FileContentsComparison::Different;
            }
            return compareFileContents(selected.workbookPath, pending.source, stopToken,
                                       diagnostic);
        }

        void removeStagedSummaryIndices(ImportStagingResult& staging,
                                        const std::vector<std::size_t>& discardedIndices) {
            std::vector<bool> discarded(staging.discoveredXlsxSources.size(), false);
            for (const auto index : discardedIndices) {
                discarded[index] = true;
            }
            std::vector<std::size_t> remappedIndices(discarded.size());
            std::vector<std::string> remainingSources;
            remainingSources.reserve(staging.discoveredXlsxSources.size());
            std::size_t discardedCount = 0;
            for (std::size_t index = 0; index < staging.discoveredXlsxSources.size(); ++index) {
                if (discarded[index]) {
                    ++discardedCount;
                    continue;
                }
                remappedIndices[index] = remainingSources.size();
                remainingSources.push_back(std::move(staging.discoveredXlsxSources[index]));
            }
            std::erase_if(staging.files, [&discarded](const StagedImportFile& file) {
                return discarded[file.summaryIndex];
            });
            for (auto& file : staging.files) {
                file.summaryIndex = remappedIndices[file.summaryIndex];
            }
            staging.discovered -= discardedCount;
            staging.discoveredXlsxSources = std::move(remainingSources);
        }

        // sourceValues receives the ORIGINAL SAM report (its 11 headers, raw cells, sheet and
        // rows), never the adapted table, which merges and drops columns.
        [[nodiscard]] SamSpreadsheetAdaptResult
        readAndAdaptSamWorkbook(const StagedImportFile& file, const ports::SamArtifact& artifact,
                                const std::stop_token& stopToken,
                                const std::function<void()>& afterFirstSourceChunkRead,
                                domain::SsaSourceValueSet& sourceValues) {
            auto sheets = XlsxWorkbookReader::readSheets(file.workbookPath, stopToken,
                                                         afterFirstSourceChunkRead);
            for (auto& table : sheets) {
                table.originalFilename = file.originalFilename;
                if (file.ownedByStager) {
                    // These timestamps came from the original handle during staging.
                    table.sourceModifiedTimestamp = file.sourceModifiedTimestamp;
                    table.sourceCreatedTimestamp = file.sourceCreatedTimestamp;
                }
            }
            auto adapted = SamSpreadsheetAdapter::adapt(sheets, artifact, stopToken);
            if (adapted.ok()) {
                SsaSpreadsheetMapper::captureSourceRows(
                    sheets.front(), 0, 0, SsaSpreadsheetMapper::fileMetadata(sheets.front()),
                    sourceValues);
            }
            return adapted;
        }

        struct ChunkedWorkbookImportResult {
            SsaImportBatch batch; // every mapped row of the workbook, folded once accepted
            std::vector<domain::SsaEventRecord> events;
            domain::SsaSourceValueSet sourceValues; // written only when the workbook is accepted
            std::size_t validRows{0};
            std::chrono::steady_clock::duration mapTime{}; // P59: mapper share of the read
        };

        void readChunkedWorkbook(const StagedImportFile& file, const std::size_t rowsPerChunk,
                                 const std::stop_token& stopToken,
                                 ChunkedWorkbookImportResult& result,
                                 const std::function<void()>& afterFirstSourceChunkRead) {
            result = {};
            bool mappedWorksheet = false;
            bool ignoredWorksheet = false;
            // Python blocks a workbook whose unrecognized sheet has filled rows below its header
            // (rows without an SSA identity that still carry data), whatever the sheet order.
            std::size_t ignoredSheetRows = 0;
            bool unrecognizedPayload = false;
            bool fatalMapping = false;
            const auto filledRows = [](const SpreadsheetTable& table) {
                return static_cast<std::size_t>(
                    std::ranges::count_if(table.rows, [](const std::vector<std::string>& row) {
                        return std::ranges::any_of(row, [](const std::string& cell) {
                            return !domain::trimWhitespace(cell).empty();
                        });
                    }));
            };
            std::vector<std::string> headerRow;
            result.batch.sourcePath = file.workbookPath;
            std::optional<SsaSpreadsheetMapper::FileMetadata> metadata;
            domain::SsaEventCapture events;
            domain::SsaSourceValueSet sourceValues;
            XlsxWorkbookReader::readSheetChunks(
                file.workbookPath, rowsPerChunk,
                [&](SpreadsheetTable table, const bool firstInSheet, const bool) {
                    if (!metadata) {
                        table.originalFilename = file.originalFilename;
                        if (file.ownedByStager) {
                            table.sourceModifiedTimestamp = file.sourceModifiedTimestamp;
                            table.sourceCreatedTimestamp = file.sourceCreatedTimestamp;
                        }
                        metadata = SsaSpreadsheetMapper::fileMetadata(table);
                    }
                    if (fatalMapping) {
                        return;
                    }
                    if (firstInSheet) {
                        ignoredWorksheet = false;
                        ignoredSheetRows = filledRows(table);
                        headerRow.clear();
                    } else if (ignoredWorksheet) {
                        ignoredSheetRows += filledRows(table);
                        unrecognizedPayload = unrecognizedPayload || ignoredSheetRows > 1;
                        result.batch.skippedRows += table.rows.size();
                        return;
                    } else {
                        table.headerRow = headerRow;
                    }
                    const auto mapStarted = std::chrono::steady_clock::now();
                    auto worksheetBatch = SsaSpreadsheetMapper::map(
                        std::move(table), *metadata, stopToken, {}, &events, &sourceValues);
                    result.mapTime += std::chrono::steady_clock::now() - mapStarted;
                    if (worksheetBatch.mappingStatus ==
                        SpreadsheetMappingStatus::HeaderNotRecognized) {
                        ignoredWorksheet = true;
                        unrecognizedPayload = unrecognizedPayload || ignoredSheetRows > 1;
                        result.batch.skippedRows += worksheetBatch.skippedRows;
                        return;
                    }
                    if (worksheetBatch.mappingStatus != SpreadsheetMappingStatus::Mapped) {
                        result.batch.mappingStatus = worksheetBatch.mappingStatus;
                        fatalMapping = true;
                        return;
                    }
                    if (firstInSheet) {
                        headerRow = worksheetBatch.headerRow;
                        result.batch.mappedColumns += worksheetBatch.mappedColumns;
                    }
                    mappedWorksheet = true;
                    result.batch.skippedRows += worksheetBatch.skippedRows;
                    result.batch.invalidRows += worksheetBatch.invalidRows;
                    result.batch.invalidNumberRows += worksheetBatch.invalidNumberRows;
                    result.batch.invalidDescriptionRows += worksheetBatch.invalidDescriptionRows;
                    result.batch.invalidDateRows += worksheetBatch.invalidDateRows;
                    result.batch.expectedNoDateRows += worksheetBatch.expectedNoDateRows;
                    result.validRows += worksheetBatch.rows.size();
                    for (auto warnings :
                         {&SsaImportBatch::skippedPayloadWarnings,
                          &SsaImportBatch::invalidNumberWarnings,
                          &SsaImportBatch::missingDateWarnings, &SsaImportBatch::newSamSectors,
                          &SsaImportBatch::invalidCountWarnings}) {
                        std::ranges::move(worksheetBatch.*warnings,
                                          std::back_inserter(result.batch.*warnings));
                    }
                    for (auto& [key, entries] : worksheetBatch.invalidFieldWarnings) {
                        auto column =
                            std::ranges::find(result.batch.invalidFieldWarnings, key,
                                              [](const auto& item) { return item.first; });
                        if (column == result.batch.invalidFieldWarnings.end()) {
                            result.batch.invalidFieldWarnings.emplace_back(key, std::move(entries));
                        } else {
                            std::ranges::move(entries, std::back_inserter(column->second));
                        }
                    }
                    std::ranges::move(worksheetBatch.rows, std::back_inserter(result.batch.rows));
                },
                stopToken, afterFirstSourceChunkRead,
                // P204: the rest of a sheet that is not of SSA changes nothing once its payload is
                // known, and a large one ended the file as failed (kMaxXmlTokens).
                [&] { return ignoredWorksheet && unrecognizedPayload; });
            if (metadata) {
                result.events = events.finish({metadata->sourceFilename, metadata->sheetTimestamp,
                                               metadata->sourceTimestamp});
            }
            result.sourceValues = std::move(sourceValues);
            if (mappedWorksheet && unrecognizedPayload && !fatalMapping) {
                result.batch.mappingStatus = SpreadsheetMappingStatus::HeaderNotRecognized;
            } else if (!fatalMapping) {
                result.batch.mappingStatus = mappedWorksheet
                                                 ? SpreadsheetMappingStatus::Mapped
                                                 : SpreadsheetMappingStatus::HeaderNotRecognized;
            }
        }

        // The moves a consolidation finished, except removed duplicates of an archived file,
        // which were never journaled.
        std::vector<ImportConsolidationMove>
        completedConsolidationMoves(const ImportConsolidationPlan& plan,
                                    const ImportConsolidationResult& consolidation) {
            std::vector<ImportConsolidationMove> completedMoves;
            for (std::size_t entryIndex = 0; entryIndex < plan.entries.size(); ++entryIndex) {
                if (entryIndex >= consolidation.entries.size()) {
                    break;
                }
                const auto& planEntry = plan.entries[entryIndex];
                const auto& resultEntry = consolidation.entries[entryIndex];
                for (std::size_t moveIndex = 0; moveIndex < planEntry.moves.size(); ++moveIndex) {
                    if (moveIndex >= resultEntry.moves.size() ||
                        !resultEntry.moves[moveIndex].completed ||
                        !planEntry.moves[moveIndex].archivedIdentity.empty()) {
                        continue;
                    }
                    completedMoves.push_back(planEntry.moves[moveIndex]);
                }
            }
            return completedMoves;
        }

        // Records the finished moves in the journal. Returns how many failed: all of them when
        // the journal cannot be written, with the reason appended to diagnostic.
        std::size_t completeJournal(const sqlite::SqliteSsaImportWriter& writer,
                                    const std::vector<ImportConsolidationMove>& completedMoves,
                                    const std::chrono::milliseconds sqliteBusyWait,
                                    std::string& diagnostic) {
            try {
                writer.completeConsolidation(completedMoves, sqliteBusyWait);
            } catch (const ports::OperationError& error) {
                appendDiagnostic(diagnostic, error.diagnostic());
                return completedMoves.size();
            } catch (const std::exception& error) {
                appendDiagnostic(diagnostic, error.what());
                return completedMoves.size();
            }
            return 0;
        }

        // resumePendingConsolidation reports a canceled or partial resume as Succeeded with a
        // warning (some moves may have finished). For the operation that triggered it, the
        // requested work never ran: report it as canceled or failed, never as completed.
        ports::WorkflowResult incompleteResume(ports::WorkflowResult resumed,
                                               const std::stop_token& stopToken) {
            if (resumed.ok()) {
                resumed.status = stopToken.stop_requested() ? ports::WorkflowStatus::Canceled
                                                            : ports::WorkflowStatus::Failed;
            }
            return resumed;
        }

        // Removes the rescan working copies (folders named workingPrefix + a random suffix) that
        // a killed rescan left next to the database; the system temp folder kept them forever.
        // A folder that cannot be removed, or a directory that cannot be read, is only logged.
        void removeAbandonedRescanCopies(const std::filesystem::path& databaseDirectory,
                                         const std::string& workingPrefix) {
            std::error_code sweepError;
            for (std::filesystem::directory_iterator entry(databaseDirectory, sweepError), end;
                 !sweepError && entry != end; entry.increment(sweepError)) {
                if (entry->is_directory() && !entry->is_symlink() &&
                    qt::toUtf8(entry->path().filename()).starts_with(workingPrefix)) {
                    std::error_code removeError;
                    std::filesystem::remove_all(entry->path(), removeError);
                    if (removeError) {
                        qWarning().noquote() << "Cannot remove an abandoned rescan copy:"
                                             << qt::toQString(entry->path())
                                             << QString::fromStdString(removeError.message());
                    }
                }
            }
            if (sweepError) {
                qWarning().noquote() << "Cannot scan for abandoned rescan copies:"
                                     << QString::fromStdString(sweepError.message());
            }
        }

        // The counts a full rescan reports, run and per file, from the classification of the
        // rebuilt table against the database it replaces; result.importSummary is set.
        void applyRescanChanges(const sqlite::RescanChangeCounts& changes,
                                ports::WorkflowResult& result) {
            auto& summary = *result.importSummary;
            summary.inserts = changes.inserted;
            summary.updates = changes.updated;
            summary.verified = changes.verified;
            summary.unchangedRows = changes.unchanged;
            for (std::size_t index = 0; index < summary.files.size(); ++index) {
                auto& file = summary.files[index];
                const auto found = changes.bySource.find(index);
                const auto counts =
                    found == changes.bySource.end() ? SsaImportRowCounts{} : found->second;
                file.inserts = counts.rowsInserted;
                file.updates = counts.rowsUpdated;
                file.verified = counts.rowsVerified;
                file.unchangedRows = counts.rowsUnchanged;
            }
            // Before the file classification, which stays the message suffix.
            const auto suffix = result.message.rfind(" ignored=");
            result.message.insert(suffix == std::string::npos ? result.message.size() : suffix,
                                  " ssa_inserted=" + std::to_string(changes.inserted) +
                                      " ssa_updated=" + std::to_string(changes.updated) +
                                      " ssa_verified=" + std::to_string(changes.verified) +
                                      " ssa_unchanged=" + std::to_string(changes.unchanged));
        }

        // The workbooks a rescan consolidates, each with its manifest entry at the same index:
        // derivadas sheets and rejected or ignored workbooks stay where they are.
        struct RescanConsolidation {
            std::vector<ImportManifestEntry> manifest;
            std::vector<const StagedImportFile*> files;
        };

        RescanConsolidation rescanConsolidation(const ImportStagingResult& staging,
                                                const ports::ImportSummary& summary) {
            RescanConsolidation consolidation;
            consolidation.manifest.reserve(staging.files.size());
            consolidation.files.reserve(staging.files.size());
            for (const auto& file : staging.files) {
                const auto& fileResult = summary.files[file.summaryIndex];
                if (DerivadasSourceReader::isDerivadasSheetFile(file.originalFilename) ||
                    fileResult.status == ports::ImportFileStatus::Rejected ||
                    fileResult.status == ports::ImportFileStatus::Ignored) {
                    continue;
                }
                const bool hasValidRows = fileResult.status == ports::ImportFileStatus::Applied ||
                                          fileResult.status == ports::ImportFileStatus::NoChanges;
                consolidation.manifest.push_back({file.consolidationSources, hasValidRows,
                                                  file.consolidationFilename,
                                                  file.sourceSnapshots});
                consolidation.files.push_back(&file);
            }
            return consolidation;
        }

        // Moves the workbooks of a published rescan, marks each one whose sources all moved,
        // counts the others as preserved and closes their journal entries. A canceled or failed
        // move, or a journal that cannot be written, keeps the rescan published with a warning.
        void consolidateRescan(const ImportFileConsolidator& consolidator,
                               const sqlite::SqliteSsaImportWriter& writer,
                               const ImportConsolidationPlan& plan,
                               const RescanConsolidation& consolidable,
                               const std::stop_token& stopToken,
                               const std::chrono::milliseconds sqliteBusyWait,
                               ports::WorkflowResult& result) {
            const auto consolidation = consolidator.consolidate(plan, stopToken);
            appendDiagnostic(result.diagnostic, consolidation.error);
            result.warning = result.warning || consolidation.canceled || consolidation.failed > 0;
            auto& summary = *result.importSummary;
            std::size_t completedFiles = 0;
            for (std::size_t index = 0; index < plan.entries.size(); ++index) {
                if (index >= consolidation.entries.size() ||
                    consolidation.entries[index].failed > 0 ||
                    consolidation.entries[index].completed !=
                        consolidable.manifest[index].sources.size()) {
                    continue;
                }
                const auto& entry = consolidable.manifest[index];
                auto& fileResult = summary.files[consolidable.files[index]->summaryIndex];
                fileResult.consolidated = true;
                fileResult.noSurvivor = !entry.hasValidRows;
                ++completedFiles;
                summary.consolidated += entry.hasValidRows ? 1 : 0;
                summary.noSurvivor += entry.hasValidRows ? 0 : 1;
            }
            summary.preserved =
                summary.files.size() > completedFiles ? summary.files.size() - completedFiles : 0;
            const auto completedMoves = completedConsolidationMoves(plan, consolidation);
            const auto journalFailures =
                completeJournal(writer, completedMoves, sqliteBusyWait, result.diagnostic);
            if (consolidation.canceled || consolidation.failed > 0 || journalFailures > 0) {
                result.status = ports::WorkflowStatus::Succeeded;
                result.warning = true;
                result.informationalWarningOnly = false;
                result.message += consolidation.canceled ? " error=consolidation_canceled"
                                                         : " error=consolidation_failed";
            }
        }

        // After an import: marks each workbook whose sources all moved as consolidated (or as
        // having no surviving row) and counts the others, and the ones with nothing to move, as
        // preserved. Not the rescan marking above: here a file without valid rows is never
        // "consolidated", and a file without sources is skipped.
        void markConsolidatedOutcomes(const std::vector<PendingImportOutcome>& outcomes,
                                      const ImportConsolidationResult& consolidation,
                                      ports::ImportSummary& summary) {
            std::size_t completedFiles = 0;
            for (std::size_t index = 0; index < outcomes.size(); ++index) {
                const auto& outcome = outcomes[index];
                if (outcome.file->consolidationSources.empty() ||
                    index >= consolidation.entries.size()) {
                    continue;
                }
                const auto& entry = consolidation.entries[index];
                if (entry.failed > 0 ||
                    entry.completed != outcome.file->consolidationSources.size()) {
                    continue;
                }
                auto& fileResult = summary.files[outcome.summaryIndex];
                fileResult.consolidated = outcome.hasValidRows;
                fileResult.noSurvivor = !outcome.hasValidRows;
                summary.consolidated += outcome.hasValidRows ? 1 : 0;
                summary.noSurvivor += outcome.hasValidRows ? 0 : 1;
                ++completedFiles;
            }
            summary.preserved =
                summary.files.size() > completedFiles ? summary.files.size() - completedFiles : 0;
        }

        void backupDatabaseSnapshot(const std::filesystem::path& source,
                                    const std::filesystem::path& destination,
                                    const std::stop_token& stopToken,
                                    const std::chrono::milliseconds busyWait,
                                    const DatabaseSnapshotPhase phase,
                                    sqlite::SqliteSynchronizationSemaphore* snapshotLocked) {
            const bool publication = phase == DatabaseSnapshotPhase::Publication;
            const char* safeMessage = publication ? "Falha ao publicar banco do rescan"
                                                  : "Falha ao copiar banco para rescan";
            const char* operation =
                publication ? "sqlite backup publication" : "sqlite backup copy";
            if (!std::filesystem::exists(source)) {
                if (!publication) {
                    return;
                }
                throw ports::OperationError(safeMessage, std::string{operation} +
                                                             " failed: source database missing");
            }
            const sqlite::SqliteBackupMessages messages{
                safeMessage, operation,
                publication ? "sqlite backup publication init" : "sqlite backup copy init"};
            // The sidecars (analytics, and the import database of P103) travel with their
            // database, ahead of it: when one cannot be published the database stays untouched.
            // A source without one has none to carry.
            struct CarriedSidecar {
                std::filesystem::path source;
                std::filesystem::path destination;
                std::filesystem::path previous;
                bool keepPrevious = false;
            };
            std::vector<CarriedSidecar> sidecars;
            for (const auto sidecarPath : {&sqlite::SqliteActivityAnalyticsProjection::sidecarPath,
                                           &sqlite::SqliteImportRegistry::sidecarPath}) {
                auto sidecar = sidecarPath(source);
                if (!std::filesystem::exists(sidecar)) {
                    continue;
                }
                auto destinationSidecar = sidecarPath(destination);
                // P64: when the database then fails to publish, the new sidecar must not stay
                // beside the old database. The published sidecar is kept aside and put back.
                auto previousSidecar = destinationSidecar;
                previousSidecar += ".before-publication";
                const bool keepPrevious =
                    publication && std::filesystem::exists(destinationSidecar);
                sidecars.push_back({std::move(sidecar), std::move(destinationSidecar),
                                    std::move(previousSidecar), keepPrevious});
            }
            const auto dropPrevious = [](const CarriedSidecar& sidecar) {
                std::error_code error;
                std::filesystem::remove(sidecar.previous, error);
                if (error) {
                    qWarning().noquote()
                        << "sidecar backup not removed:" << QString::fromStdString(error.message());
                }
            };
            // Undoes the publication of every sidecar carried so far; not cancelable: the run
            // is already failing or canceled.
            const auto restorePublished = [&](const std::size_t carried) {
                for (std::size_t index = 0; index < carried; ++index) {
                    const auto& sidecar = sidecars[index];
                    try {
                        if (sidecar.keepPrevious) {
                            sqlite::backupSqliteDatabase(sidecar.previous, sidecar.destination, {},
                                                         busyWait, messages);
                        } else {
                            std::filesystem::remove(sidecar.destination);
                        }
                    } catch (const std::exception& error) {
                        qCritical().noquote()
                            << "sidecar not restored after a failed publication:" << error.what();
                    }
                }
            };
            std::size_t carried = 0;
            try {
                for (const auto& sidecar : sidecars) {
                    if (sidecar.keepPrevious) {
                        dropPrevious(sidecar); // left by a run that crashed during publication
                        sqlite::backupSqliteDatabase(sidecar.destination, sidecar.previous,
                                                     stopToken, busyWait, messages);
                    }
                    ++carried; // from here a failed copy leaves this destination to restore
                    sqlite::backupSqliteDatabase(sidecar.source, sidecar.destination, stopToken,
                                                 busyWait, messages);
                }
                sqlite::backupSqliteDatabase(source, destination, stopToken, busyWait, messages,
                                             publication ? snapshotLocked : nullptr);
            } catch (...) {
                if (publication) {
                    restorePublished(carried);
                }
                for (const auto& sidecar : sidecars) {
                    if (sidecar.keepPrevious) {
                        dropPrevious(sidecar);
                    }
                }
                throw;
            }
            for (const auto& sidecar : sidecars) {
                if (sidecar.keepPrevious) {
                    dropPrevious(sidecar);
                }
            }
        }

        // A lock left by a process that died is taken over (stale lock time 0: Qt checks the
        // owner's process id). `holder` names who keeps a lock in use.
        std::unique_ptr<QLockFile> acquireImportLock(const std::filesystem::path& path,
                                                     QLockFile::LockError& error,
                                                     LockHolder& holder,
                                                     const std::stop_token& stopToken) {
            auto lock = std::make_unique<QLockFile>(qt::toQString(path));
            lock->setStaleLockTime(0);
            if (tryLockWithin(*lock, kImportLockWait, stopToken)) {
                error = QLockFile::NoError;
                return lock;
            }
            error = lock->error();
            holder = lockHolder(*lock);
            return {};
        }

        std::optional<std::filesystem::path>
        resolvedImportFolder(const std::filesystem::path& inputFolder, std::string& diagnostic) {
            std::error_code error;
            auto normalized = std::filesystem::weakly_canonical(inputFolder, error);
            if (error) {
                const auto canonicalError = error.message();
                error.clear();
                normalized = std::filesystem::absolute(inputFolder, error);
                if (error) {
                    diagnostic = "cannot resolve canonical import corpus: weakly_canonical=" +
                                 canonicalError + "; absolute=" + error.message();
                    return std::nullopt;
                }
                normalized = normalized.lexically_normal();
            }
            return normalized;
        }

        struct ImportLocks final {
            std::unique_ptr<QLockFile> corpus;
            std::unique_ptr<sqlite::SqliteDatabaseWriteLock> database;
            // The result to return when a lock is missing.
            ports::WorkflowResult failure;

            explicit operator bool() const noexcept {
                return corpus != nullptr && database != nullptr;
            }
        };

        std::string_view importLockDiagnostic(const QLockFile::LockError error) {
            switch (error) {
            case QLockFile::NoError:
                return "QLockFile acquisition failed without an error code";
            case QLockFile::LockFailedError:
                return "QLockFile is held by another process";
            case QLockFile::PermissionError:
                return "QLockFile permission denied";
            case QLockFile::UnknownError:
                return "QLockFile reported an unknown filesystem error";
            }
            return "QLockFile reported an invalid error code";
        }

        ports::ImportSummary makeImportSummary(const ImportStagingResult& files) {
            ports::ImportSummary summary;
            summary.discovered = files.discovered;
            summary.pending = files.legacyXls + files.unsupported;
            summary.files.reserve(files.discoveredXlsxSources.size());
            for (const auto& source : files.discoveredXlsxSources) {
                summary.files.push_back({.source = source});
            }
            std::vector<bool> staged(summary.files.size(), false);
            for (const auto& file : files.files) {
                staged[file.summaryIndex] = true;
                auto& result = summary.files[file.summaryIndex];
                result.sourceModified = file.sourceModifiedTimestamp;
                // Report-only metadata: a missing file reports size 0.
                result.sizeBytes =
                    static_cast<std::uintmax_t>(QFileInfo{qt::toQString(file.workbookPath)}.size());
            }
            for (std::size_t index = 0; index < staged.size(); ++index) {
                if (staged[index]) {
                    continue;
                }
                if (files.operationalFailure) {
                    summary.files[index].status = ports::ImportFileStatus::Failed;
                    ++summary.failed;
                } else {
                    summary.files[index].status = ports::ImportFileStatus::Rejected;
                    ++summary.rejected;
                }
                ++summary.preserved;
            }
            return summary;
        }

        // abortedByFile: a file of this batch caused the rollback, so the others report
        // batch_rejected; otherwise the operation itself failed.
        void markUncommitted(ports::ImportSummary& summary, const ports::ImportFileStatus status,
                             const bool abortedByFile = false) {
            summary.accepted = 0;
            summary.rejected = 0;
            summary.ignored = 0;
            summary.failed = 0;
            summary.preserved = summary.files.size();
            summary.inserts = 0;
            summary.updates = 0;
            summary.verified = 0;
            summary.unchangedRows = 0;
            for (auto& file : summary.files) {
                // Files reverted because another file broke the batch count as rejected; only
                // the file that caused it (its own reason recorded) stays failed.
                const bool reverted = abortedByFile && (file.reason.empty() ||
                                                        file.reason == reasons::kBatchRejected);
                if (file.status != ports::ImportFileStatus::Ignored &&
                    (file.status != ports::ImportFileStatus::Failed || reverted)) {
                    file.status = reverted ? ports::ImportFileStatus::Rejected : status;
                }
                switch (file.status) {
                case ports::ImportFileStatus::Ignored:
                    ++summary.ignored;
                    break;
                case ports::ImportFileStatus::Rejected:
                    ++summary.rejected;
                    break;
                case ports::ImportFileStatus::Failed:
                    ++summary.failed;
                    break;
                default:
                    break;
                }
                if (file.reason.empty()) {
                    switch (file.status) {
                    case ports::ImportFileStatus::Rejected:
                        file.reason = reasons::kBatchRejected;
                        break;
                    case ports::ImportFileStatus::Failed:
                        file.reason =
                            abortedByFile ? reasons::kBatchRejected : reasons::kOperationFailed;
                        break;
                    case ports::ImportFileStatus::Canceled:
                        file.reason = reasons::kCanceled;
                        break;
                    default:
                        break;
                    }
                }
                file.inserts = 0;
                file.updates = 0;
                file.verified = 0;
                file.unchangedRows = 0;
                file.consolidated = false;
                file.noSurvivor = false;
            }
        }

        void appendImportClassification(std::string& message, const ports::ImportSummary& summary) {
            message += " ignored=" + std::to_string(summary.ignored) +
                       " rejected=" + std::to_string(summary.rejected) +
                       " failed_files=" + std::to_string(summary.failed);
        }

        ports::WorkflowResult withSummary(ports::WorkflowResult result,
                                          const ports::ImportSummary& summary) {
            appendImportClassification(result.message, summary);
            result.importSummary = summary;
            return result;
        }

        ports::ImportSummary selectedFilesSummary(const std::vector<std::filesystem::path>& files,
                                                  const ports::ImportFileStatus status) {
            ports::ImportSummary summary;
            summary.discovered = files.size();
            summary.rejected = status == ports::ImportFileStatus::Rejected ? files.size() : 0;
            summary.failed = status == ports::ImportFileStatus::Failed ? files.size() : 0;
            summary.preserved = files.size();
            summary.files.reserve(files.size());
            for (const auto& file : files) {
                summary.files.push_back({.source = qt::toUtf8(file.filename()), .status = status});
            }
            return summary;
        }

        // The lock of the import folder. Owner 2026-12-17 (P185, "chave por dentro"): the message
        // names the process that holds a lock in use (holder_pid=<pid>), so the screen can say
        // which one to close.
        ports::WorkflowResult importLockFailure(const QLockFile::LockError error,
                                                const ports::ImportSummary& summary,
                                                std::string diagnostic,
                                                const qint64 holderPid = 0) {
            namespace codes = ports::lock_failure;
            return withSummary(
                {ports::WorkflowStatus::Failed,
                 codes::message(error == QLockFile::LockFailedError ? codes::kImportRunning
                                                                    : codes::kImportLockUnavailable,
                                holderPid),
                 false, std::move(diagnostic)},
                summary);
        }

        ports::WorkflowResult canceled(const char* operation) {
            return {ports::WorkflowStatus::Canceled, std::string{operation} + " canceled"};
        }

        // The corpus and database write locks of an import. Without them, `failure` is the
        // result to return, the selected files (none for a rescan) reported as failed, or as
        // canceled when a stop ended the wait. Lock review 2026-12-17 (P2-1): the database lock
        // waits kWriterLockWait for another writer of the program (the analytics preparation at
        // start); the diagnostic names who holds a lock in use.
        ImportLocks acquireImportLocks(const std::filesystem::path& corpusPath,
                                       const std::string& corpusPathDiagnostic,
                                       const std::filesystem::path& databasePath,
                                       const std::vector<std::filesystem::path>& files,
                                       const char* operation, const std::stop_token& stopToken) {
            const auto failedFiles = [&files] {
                return selectedFilesSummary(files, ports::ImportFileStatus::Failed);
            };
            const auto canceledFiles = [&files, operation] {
                return withSummary(canceled(operation),
                                   selectedFilesSummary(files, ports::ImportFileStatus::Canceled));
            };
            ImportLocks locks;
            if (!corpusPathDiagnostic.empty()) {
                locks.failure =
                    importLockFailure(QLockFile::UnknownError, failedFiles(), corpusPathDiagnostic);
                return locks;
            }
            QLockFile::LockError error = QLockFile::NoError;
            LockHolder holder;
            locks.corpus = acquireImportLock(corpusPath, error, holder, stopToken);
            if (!locks.corpus) {
                locks.failure = stopToken.stop_requested()
                                    ? canceledFiles()
                                    : importLockFailure(error, failedFiles(),
                                                        std::string{importLockDiagnostic(error)} +
                                                            lockHolderText(holder),
                                                        holder.pid);
                return locks;
            }
            auto database = std::make_unique<sqlite::SqliteDatabaseWriteLock>(
                databasePath, sqlite::kWriterLockWait, stopToken);
            if (database->acquired()) {
                locks.database = std::move(database);
                return locks;
            }
            // Released in the old order (the database lock, then the corpus lock) before the
            // failure result is built.
            const auto databaseMessage = database->failureMessage();
            const auto databaseDiagnostic = database->diagnosticWithHolder();
            database.reset();
            locks.corpus.reset();
            locks.failure = stopToken.stop_requested()
                                ? canceledFiles()
                                : withSummary({ports::WorkflowStatus::Failed, databaseMessage,
                                               false, databaseDiagnostic},
                                              failedFiles());
            return locks;
        }

        // A notice shows as a warning but, with nothing else wrong, does not block an initial
        // setup (informationalWarningOnly): repeats folded without loss, new SAM sectors.
        void markNotices(ports::WorkflowResult& result, const bool notice) {
            result.informationalWarningOnly = result.ok() && !result.warning && notice;
            result.warning = result.warning || notice;
        }

        void mergeImportSummary(ports::ImportSummary& total, const ports::ImportSummary& batch) {
            total.discovered += batch.discovered;
            total.accepted += batch.accepted;
            total.rejected += batch.rejected;
            total.ignored += batch.ignored;
            total.failed += batch.failed;
            total.pending += batch.pending;
            total.preserved += batch.preserved;
            total.validRows += batch.validRows;
            total.invalidRows += batch.invalidRows;
            total.invalidNumberRows += batch.invalidNumberRows;
            total.invalidDescriptionRows += batch.invalidDescriptionRows;
            total.invalidDateRows += batch.invalidDateRows;
            total.skippedRows += batch.skippedRows;
            total.duplicateRows += batch.duplicateRows;
            total.inserts += batch.inserts;
            total.updates += batch.updates;
            total.verified += batch.verified;
            total.unchangedRows += batch.unchangedRows;
            total.conflicts += batch.conflicts;
            total.openAfterTerminalRows += batch.openAfterTerminalRows;
            addOpenAfterTerminal(total.openAfterTerminalExamples, batch.openAfterTerminalExamples);
            total.consolidated += batch.consolidated;
            total.noSurvivor += batch.noSurvivor;
            total.files.insert(total.files.end(), batch.files.begin(), batch.files.end());
        }

        // The date a file is ordered by: the date in the name, else the modification time with
        // milliseconds; empty when it has neither.
        std::string importFileDate(const std::filesystem::path& file) {
            if (auto named = domain::SsaImportPolicy::normalizeFilenameTimestamp(
                    qt::toUtf8(file.filename()));
                !named.empty()) {
                return named;
            }
            const auto modified = QFileInfo{qt::toQString(file)}.lastModified();
            return modified.isValid()
                       ? modified.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz")).toStdString()
                       : std::string{};
        }

        // Python parity: a selection split into batches is imported oldest file first (date
        // in the name, else the modification time with milliseconds, then the case-folded
        // name and path), so the batches never depend on the selection order.
        std::vector<std::filesystem::path>
        oldestFileFirst(std::vector<std::filesystem::path> files) {
            const auto fileDate = importFileDate;
            const auto folded = [](const std::filesystem::path& path) {
                return qt::toQString(path).toCaseFolded().toStdString();
            };
            struct Keyed {
                bool undated = false; // Python: a file without any date goes last
                std::string date;
                std::string name;
                std::string path;
                std::filesystem::path file;
            };
            std::vector<Keyed> keyed;
            keyed.reserve(files.size());
            for (auto& file : files) {
                auto date = fileDate(file);
                const bool undated = date.empty();
                keyed.push_back(
                    {undated, std::move(date), folded(file.filename()), folded(file), file});
            }
            std::ranges::sort(keyed, {}, [](const Keyed& entry) {
                return std::tie(entry.undated, entry.date, entry.name, entry.path);
            });
            files.clear();
            for (auto& entry : keyed) {
                files.push_back(std::move(entry.file));
            }
            return files;
        }

        std::string batchedImportMessage(const ports::ImportSummary& summary,
                                         const std::size_t batches) {
            std::ostringstream output;
            output << "import_xlsx_to_sqlite batches=" << batches
                   << " files=" << summary.files.size() << " rows=" << summary.validRows
                   << " inserted=" << summary.inserts << " updated=" << summary.updates
                   << " verified=" << summary.verified << " unchanged=" << summary.unchangedRows
                   << " skipped=" << summary.skippedRows << " duplicates=" << summary.duplicateRows
                   << " conflicts=" << summary.conflicts << " invalid_rows=" << summary.invalidRows
                   << " invalid_number=" << summary.invalidNumberRows
                   << " invalid_description=" << summary.invalidDescriptionRows
                   << " invalid_date=" << summary.invalidDateRows;
            if (summary.openAfterTerminalRows > 0) {
                output << " open_after_terminal=" << summary.openAfterTerminalRows;
            }
            return output.str();
        }

        std::string workflowMessage(const char* operation, const ImportStagingResult& files,
                                    const SsaImportWriteSummary& writeSummary,
                                    const WorkflowFailure& failure = WorkflowFailure{}) {
            const auto failedFiles =
                failure.failedFiles + files.failedCopies + files.failedLegacyXls;
            std::ostringstream output;
            output << operation << " files=" << files.files.size()
                   << " rows=" << writeSummary.rowsWritten
                   << " inserted=" << writeSummary.rowsInserted
                   << " updated=" << writeSummary.rowsUpdated
                   << " verified=" << writeSummary.rowsVerified
                   << " unchanged=" << writeSummary.rowsUnchanged
                   << " skipped=" << writeSummary.skippedRows
                   << " duplicates=" << writeSummary.duplicateRows
                   << " conflicts=" << writeSummary.conflictRows
                   << " invalid_rows=" << writeSummary.invalidRows
                   << " invalid_number=" << writeSummary.invalidNumberRows
                   << " invalid_description=" << writeSummary.invalidDescriptionRows
                   << " invalid_date=" << writeSummary.invalidDateRows
                   << " legacy_xls=" << files.legacyXls << " converted_xls=" << files.convertedXls
                   << " failed_legacy_xls=" << files.failedLegacyXls
                   << " unsupported=" << files.unsupported << " failed=" << failedFiles;
            if (writeSummary.openAfterTerminalRows > 0) {
                output << " open_after_terminal=" << writeSummary.openAfterTerminalRows;
            }
            if (!failure.error.empty()) {
                output << " error=" << failure.error;
            }
            return output.str();
        }

        std::string rejectedMessage(const char* operation, const ImportStagingResult& files) {
            SsaImportWriteSummary empty;
            return workflowMessage(operation, files, empty);
        }

        bool hasDerivadasSheet(const ImportStagingResult& files) {
            return std::ranges::any_of(files.files, [](const StagedImportFile& file) {
                return DerivadasSourceReader::isDerivadasSheetFile(file.originalFilename);
            });
        }

        struct DerivadasRoundSync {
            bool written = false;
            std::string diagnostic;
            std::vector<std::pair<std::size_t, ports::ImportDerivadasResult>> sheets;
        };

        // Python _run_optional_derivadas_sync: once the run committed, on its own connection,
        // when the run changed data or brought derivadas sheets; a round without any file runs
        // the DB-only sync when _needs_db_only_derivadas_sync says so.
        DerivadasRoundSync synchronizeDerivadas(const std::filesystem::path& databasePath,
                                                const ImportStagingResult& files,
                                                const bool dataChanged,
                                                const std::stop_token& stopToken,
                                                const std::chrono::milliseconds busyWait) {
            std::vector<const StagedImportFile*> sheets;
            for (const auto& file : files.files) {
                if (DerivadasSourceReader::isDerivadasSheetFile(file.originalFilename)) {
                    sheets.push_back(&file);
                }
            }
            const bool emptyRound = files.files.empty();
            std::error_code missing;
            if ((!dataChanged && sheets.empty() && !emptyRound) ||
                (emptyRound && !std::filesystem::exists(databasePath, missing))) {
                return {};
            }
            // Python reads the sheets sorted by casefolded name; UTF-8 bytes keep code point
            // order.
            std::ranges::stable_sort(sheets, {}, [](const StagedImportFile* file) {
                return QString::fromStdString(file->originalFilename).toCaseFolded().toStdString();
            });
            try {
                sqlite::DerivadasSyncInput input;
                DerivadasRoundSync result;
                for (const auto* sheet : sheets) {
                    const auto source = DerivadasSourceReader::read(sheet->workbookPath, stopToken);
                    if (!source.ok()) {
                        return {false, "derivadas_sync_failed file=" + sheet->originalFilename +
                                           " " + source.message + " " + source.diagnostic};
                    }
                    input.add(source, sheet->originalFilename);
                    result.sheets.push_back(
                        {sheet->summaryIndex, {source.edges.size(), source.droppedEdges.size()}});
                }
                sqlite::SqliteConnection connection(databasePath,
                                                    sqlite::SqliteOpenMode::ReadWrite);
                sqlite::SqliteBusyHandler busy(connection.handle(), stopToken, busyWait);
                if (emptyRound && !sqlite::derivadasNeedDbOnlySync(connection.handle(),
                                                                   busy.cancellationObserved())) {
                    return {};
                }
                const auto report = sqlite::synchronizeDerivadas(
                    connection.handle(), input, busy.cancellationObserved(), stopToken);
                qInfo().noquote() << "Derivadas sync:"
                                  << (report.unchanged ? "unchanged" : "written")
                                  << "db_edges=" << report.dbEdges
                                  << "sheet_edges=" << report.sheetEdges
                                  << "active_edges=" << report.activeEdges;
                result.written = !report.unchanged;
                return result;
            } catch (const ports::OperationError& error) {
                return {false, "derivadas_sync_failed " + error.diagnostic()};
            } catch (const std::exception& error) {
                return {false, "derivadas_sync_failed " + std::string{error.what()}};
            }
        }

        // A staging that ends the run before its write session: nothing staged after an
        // operational failure, a rejected staging, or copies that failed in a full rescan or
        // with nothing else to import. The caller discards the staged copies.
        std::optional<ports::WorkflowResult> stagingFailure(const char* operation,
                                                            const ImportStagingResult& files,
                                                            const bool replaceAll) {
            if (files.operationalFailure && files.files.empty()) {
                const auto cause =
                    files.rejectionReason.empty() ? "staging_failed" : files.rejectionReason;
                return ports::WorkflowResult{ports::WorkflowStatus::Failed,
                                             std::string{operation} + " " + cause};
            }
            if (!files.rejectionReason.empty()) {
                return ports::WorkflowResult{ports::WorkflowStatus::Rejected,
                                             std::string{operation} + " " + files.rejectionReason};
            }
            if ((replaceAll || files.files.empty()) &&
                (files.failedCopies > 0 || files.failedLegacyXls > 0)) {
                return ports::WorkflowResult{ports::WorkflowStatus::Failed,
                                             rejectedMessage(operation, files)};
            }
            return std::nullopt;
        }

        ports::WorkflowResult failed(const char* operation, const ImportStagingResult& files,
                                     const SsaImportWriteSummary& summary,
                                     const std::size_t failedFiles, std::string diagnostic) {
            auto message = workflowMessage(operation, files, summary,
                                           {failedFiles, reasons::kOperationFailed});
            if (diagnostic.starts_with("file=")) {
                const auto separator = diagnostic.find(';');
                message += " " + diagnostic.substr(0, separator);
            }
            return {ports::WorkflowStatus::Failed, std::move(message), false,
                    std::move(diagnostic)};
        }

        ports::WorkflowResult rollbackSession(sqlite::SqliteSsaImportWriter::WriteSession& session,
                                              ports::WorkflowResult result) {
            try {
                session.rollback();
            } catch (const ports::OperationError& error) {
                result.status = ports::WorkflowStatus::Failed;
                result.message = "import_xlsx_to_sqlite rollback_failed";
                result.diagnostic += "; " + error.diagnostic();
            } catch (const std::exception& error) {
                result.status = ports::WorkflowStatus::Failed;
                result.message = "import_xlsx_to_sqlite rollback_failed";
                result.diagnostic += "; " + std::string{error.what()};
            }
            return result;
        }

        // A missing database or table holds zero SSAs; a read error leaves the count unknown
        // (logged) so the report omits it instead of showing a wrong number.
        // The count is informational: a locked database is not waited for, so the run keeps
        // its own busy-wait and cancellation timing.
        std::optional<std::size_t> databaseSsaCount(const std::filesystem::path& databasePath,
                                                    const std::stop_token& stopToken) {
            std::error_code missing;
            if (!std::filesystem::exists(databasePath, missing)) {
                return 0;
            }
            try {
                const sqlite::SqliteConnection sqlite(databasePath);
                sqlite::SqliteBusyHandler busy(sqlite.handle(), stopToken,
                                               std::chrono::milliseconds{0});
                if (!sqlite::tableExists(sqlite.handle(), "ssa_table",
                                         busy.cancellationObserved())) {
                    return 0;
                }
                sqlite::SqliteStatement count(sqlite.handle(), "SELECT COUNT(*) FROM ssa_table",
                                              busy.cancellationObserved());
                return count.step() ? static_cast<std::size_t>(count.columnInt64(0)) : 0;
            } catch (const std::exception& error) {
                qWarning().noquote() << "Cannot count SSAs for the import report:" << error.what();
                return std::nullopt;
            }
        }

        void recordDatabaseCounts(ports::WorkflowResult& result,
                                  const std::optional<std::size_t> before,
                                  const std::filesystem::path& databasePath,
                                  const std::stop_token& stopToken) {
            if (result.importSummary) {
                result.importSummary->databaseSsasBefore = before;
                result.importSummary->databaseSsasAfter = databaseSsaCount(databasePath, stopToken);
            }
        }

        // For a run written in several batches. The batch that named an SSA told the situation
        // it left, and a later batch may have written a newer terminal row of the SSA: the
        // situation is read again when the run ends. One that cannot be read stays empty, and
        // the report then tells none (logged). A locked database is not waited for, as above.
        void refreshFinalSituations(ports::ImportSummary& summary,
                                    const std::filesystem::path& databasePath,
                                    const std::stop_token& stopToken) {
            if (summary.openAfterTerminalExamples.empty()) {
                return;
            }
            for (auto& example : summary.openAfterTerminalExamples) {
                example.finalSituation.clear();
            }
            try {
                const sqlite::SqliteConnection sqlite(databasePath);
                sqlite::SqliteBusyHandler busy(sqlite.handle(), stopToken,
                                               std::chrono::milliseconds{0});
                sqlite::SqliteStatement situation(
                    sqlite.handle(), "SELECT situacao FROM ssa_table WHERE numero_ssa = ?1",
                    busy.cancellationObserved());
                for (auto& example : summary.openAfterTerminalExamples) {
                    situation.bindTextOneBased(1, example.ssa);
                    if (situation.step()) {
                        example.finalSituation = situation.columnText(0);
                    }
                    situation.resetAndClearBindings();
                }
            } catch (const std::exception& error) {
                qWarning().noquote()
                    << "Cannot read the final situation of an SSA for the import report:"
                    << error.what();
            }
        }

        // Level of the Completed progress line: a canceled run warns, a failed one is an error.
        ports::WorkflowProgressLevel completionLevel(const ports::WorkflowResult& result) {
            if (result.ok()) {
                return result.warning ? ports::WorkflowProgressLevel::Warning
                                      : ports::WorkflowProgressLevel::Information;
            }
            return result.status == ports::WorkflowStatus::Canceled
                       ? ports::WorkflowProgressLevel::Warning
                       : ports::WorkflowProgressLevel::Error;
        }

    } // namespace

    std::string stagingOwnerFor(const std::filesystem::path& databasePath) {
        // weakly_canonical resolves symlinks and dots of the existing prefix; a path it cannot
        // resolve (an unreadable folder) keeps its lexical form, which is still stable.
        std::error_code error;
        auto resolved = std::filesystem::weakly_canonical(databasePath, error);
        if (error) {
            resolved = std::filesystem::absolute(databasePath).lexically_normal();
        }
        const auto key = qt::toUtf8(resolved);
        return QCryptographicHash::hash(QByteArray::fromStdString(key), QCryptographicHash::Sha256)
            .toHex()
            .left(12)
            .toStdString();
    }

    SpreadsheetImportWorkflowPort::SpreadsheetImportWorkflowPort(
        std::filesystem::path inputFolder, std::filesystem::path databasePath,
        std::vector<domain::ColumnDef> columns, const bool consolidateSources,
        SynchronizationSignals synchronization)
        : inputFolder_(std::move(inputFolder)), databasePath_(std::move(databasePath)),
          columns_(columns), consolidateSources_(consolidateSources),
          stager_(inputFolder_, synchronization.afterFirstChunkWritten,
                  stagingOwnerFor(databasePath_)),
          consolidator_(inputFolder_), synchronization_(std::move(synchronization)),
          writer_(sqlite::SqliteSsaImportWriterAccess{}, databasePath_, std::move(columns),
                  "ssa_table", {.busyEntered = synchronization_.writerBusyEntered}),
          searchIndex_(databasePath_) {
        if (const auto resolved = resolvedImportFolder(inputFolder_, importLockPathDiagnostic_)) {
            inputFolder_ = *resolved;
            importLockPath_ = inputFolder_.parent_path() / ".ssa_import.lock";
            stager_ = ImportFileStager(inputFolder_, synchronization_.afterFirstChunkWritten,
                                       stagingOwnerFor(databasePath_));
            consolidator_ = ImportFileConsolidator(inputFolder_);
        }
    }

    std::optional<ports::WorkflowResult> SpreadsheetImportWorkflowPort::resumePendingConsolidation(
        const std::stop_token& stopToken, const std::chrono::milliseconds sqliteBusyWait,
        const ImportStagingResult* const selectedStaging,
        std::vector<std::size_t>* const selectedPendingSummaryIndices) const {
        std::vector<ImportConsolidationMove> pending;
        try {
            const auto lookupToken = stopToken.stop_requested() ? std::stop_token{} : stopToken;
            const auto lookupBusyWait =
                stopToken.stop_requested() && sqliteBusyWait > sqlite::kConsolidationBusyWait
                    ? sqlite::kConsolidationBusyWait
                    : sqliteBusyWait;
            pending = writer_.pendingConsolidation(lookupToken, lookupBusyWait);
        } catch (const std::system_error& error) {
            if (error.code() == std::make_error_code(std::errc::operation_canceled)) {
                return ports::WorkflowResult{ports::WorkflowStatus::Canceled,
                                             "import_consolidation_resume canceled"};
            }
            return ports::WorkflowResult{ports::WorkflowStatus::Failed,
                                         "import_consolidation_resume_failed", false, error.what()};
        } catch (const ports::OperationError& error) {
            return ports::WorkflowResult{ports::WorkflowStatus::Failed,
                                         "import_consolidation_resume_failed", false,
                                         error.diagnostic()};
        } catch (const std::exception& error) {
            return ports::WorkflowResult{ports::WorkflowStatus::Failed,
                                         "import_consolidation_resume_failed", false, error.what()};
        }
        if (pending.empty()) {
            return std::nullopt;
        }
        if (selectedStaging != nullptr &&
            std::ranges::any_of(selectedStaging->files, [](const StagedImportFile& file) {
                return !file.deferredReason.empty();
            })) {
            // Recovery must not move a selected source whose capture was deferred.
            // Keep the existing journal intact until the next run can capture the selection.
            auto summary = makeImportSummary(*selectedStaging);
            std::string diagnostic;
            for (const auto& file : selectedStaging->files) {
                if (!file.deferredReason.empty()) {
                    summary.files[file.summaryIndex].reason = file.deferredReason;
                    const auto detail =
                        "file=" + file.originalFilename + " " + file.deferredDiagnostic;
                    qWarning().noquote() << QString::fromStdString(detail);
                    appendDiagnostic(diagnostic, detail);
                }
            }
            markUncommitted(summary, ports::ImportFileStatus::Rejected, true);
            return withSummary({ports::WorkflowStatus::Rejected,
                                "import_consolidation_resume source_capture_deferred", true,
                                std::move(diagnostic)},
                               summary);
        }
        if (selectedStaging != nullptr && selectedPendingSummaryIndices != nullptr) {
            selectedPendingSummaryIndices->reserve(selectedStaging->files.size());
            for (const auto& selected : selectedStaging->files) {
                for (const auto& move : pending) {
                    std::string matchingDiagnostic;
                    const auto comparison =
                        compareSelectedStaging(selected, move, stopToken, matchingDiagnostic);
                    if (comparison == FileContentsComparison::Canceled) {
                        return ports::WorkflowResult{ports::WorkflowStatus::Canceled,
                                                     "import_consolidation_resume canceled"};
                    }
                    if (comparison == FileContentsComparison::Failed) {
                        return ports::WorkflowResult{ports::WorkflowStatus::Failed,
                                                     "import_consolidation_resume_failed", false,
                                                     std::move(matchingDiagnostic)};
                    }
                    if (comparison == FileContentsComparison::Same) {
                        selectedPendingSummaryIndices->push_back(selected.summaryIndex);
                        break;
                    }
                }
            }
        }

        ImportConsolidationPlan plan;
        plan.entries.reserve(pending.size());
        for (auto& move : pending) {
            plan.entries.push_back({{std::move(move)}});
        }
        const auto consolidation = consolidator_.consolidate(plan, stopToken);
        std::vector<ImportConsolidationMove> completedMoves;
        std::size_t journalFailures = 0;
        std::size_t discarded = 0;
        auto diagnostic = consolidation.error;
        for (std::size_t entryIndex = 0; entryIndex < plan.entries.size(); ++entryIndex) {
            if (entryIndex >= consolidation.entries.size()) {
                break;
            }
            const auto& planEntry = plan.entries[entryIndex];
            const auto& resultEntry = consolidation.entries[entryIndex];
            for (std::size_t moveIndex = 0; moveIndex < planEntry.moves.size(); ++moveIndex) {
                // A removed duplicate of an archived file was never journaled.
                if (moveIndex >= resultEntry.moves.size() ||
                    !planEntry.moves[moveIndex].archivedIdentity.empty()) {
                    continue;
                }
                const auto& move = resultEntry.moves[moveIndex];
                if (move.stale) {
                    // Owner decision 2026-11-11: a row that can never finish leaves the journal
                    // with a warning; a changed file stays in the input folder for the next run.
                    ++discarded;
                    qWarning().noquote()
                        << "consolidation journal row discarded: the file was deleted, changed, "
                           "replaced or is outside the input folder: "
                        << ssa::qt::toQString(planEntry.moves[moveIndex].source);
                } else if (!move.completed) {
                    continue;
                }
                completedMoves.push_back(planEntry.moves[moveIndex]);
            }
        }
        journalFailures = completeJournal(writer_, completedMoves, sqliteBusyWait, diagnostic);
        const auto completed =
            journalFailures == 0 ? completedMoves.size() - discarded : std::size_t{0};
        const auto failed = consolidation.failed - (journalFailures == 0 ? discarded : 0);
        if (journalFailures == 0 && discarded > 0) {
            appendDiagnostic(diagnostic,
                             "consolidation journal rows discarded=" + std::to_string(discarded));
        }
        const auto left = pending.size() - completed - (journalFailures == 0 ? discarded : 0);
        if (consolidation.canceled) {
            return ports::WorkflowResult{
                ports::WorkflowStatus::Succeeded,
                "import_consolidation_resume canceled completed=" + std::to_string(completed) +
                    " pending=" + std::to_string(left),
                true, std::move(diagnostic)};
        }
        if (failed > 0 || journalFailures > 0) {
            return ports::WorkflowResult{
                completed > 0 ? ports::WorkflowStatus::Succeeded : ports::WorkflowStatus::Failed,
                "import_consolidation_resume_failed completed=" + std::to_string(completed) +
                    " pending=" + std::to_string(left),
                true, std::move(diagnostic)};
        }
        return ports::WorkflowResult{
            ports::WorkflowStatus::Succeeded,
            "import_consolidation_resumed files=" + std::to_string(completed) +
                (discarded > 0 ? " discarded=" + std::to_string(discarded) : std::string{}),
            false, std::move(diagnostic)};
    }

    ports::WorkflowResult SpreadsheetImportWorkflowPort::importExternalFiles(
        const ports::ImportExternalFilesRequest& request, const std::stop_token stopToken) {
        std::unordered_set<std::string> reportedNewSamSectors;
        const ProgressContext globalProgress{
            &request.progress, 0, request.files.size(), 0, false, &reportedNewSamSectors};
        const auto ssasBefore = databaseSsaCount(databasePath_, stopToken);
        const auto complete = [&](ports::WorkflowResult&& result) {
            recordDatabaseCounts(result, ssasBefore, databasePath_, stopToken);
            if (result.ok() || (result.importSummary && (result.importSummary->inserts > 0 ||
                                                         result.importSummary->updates > 0))) {
                searchIndex_.requestRebuild();
            }
            reportProgress(globalProgress, ports::WorkflowProgressStage::Completed,
                           completionLevel(result), request.files.size(), kProgressCompleted,
                           result.message, result.diagnostic);
            return std::move(result);
        };
        // An exception that ends a batch (a transaction the database aborted, as on a full
        // disk) becomes a Failed batch with its files, so earlier committed batches keep their
        // summary and the cause reaches the diagnostic.
        const auto runBatch = [&](const ports::ImportExternalFilesRequest& batchRequest,
                                  const ProgressContext& progress) -> ports::WorkflowResult {
            try {
                return importExternalFilesBatch(batchRequest, stopToken, progress);
            } catch (const std::exception& error) {
                const auto* operationError = dynamic_cast<const ports::OperationError*>(&error);
                return withSummary(
                    {ports::WorkflowStatus::Failed, "import_xlsx_to_sqlite batch_failed", false,
                     operationError == nullptr
                         ? std::string{error.what()}
                         : std::string{error.what()} + ": " + operationError->diagnostic()},
                    selectedFilesSummary(batchRequest.files, ports::ImportFileStatus::Failed));
            }
        };
        if (request.files.size() <= kMaxImportFilesPerBatch) {
            return complete(runBatch(request, {&request.progress, 0, request.files.size(), 1, false,
                                               &reportedNewSamSectors}));
        }

        // P65: derivadas sheets hold no SSA rows (the batch limit guards those in memory), and a
        // batch sync deactivates the sheet edges it does not bring: all of them go with the last
        // batch, so one sync sees every sheet of the request after all its SSAs are written.
        auto selection = oldestFileFirst(request.files);
        std::vector<std::filesystem::path> derivadasSheets;
        std::erase_if(selection, [&derivadasSheets](const std::filesystem::path& file) {
            if (!DerivadasSourceReader::isDerivadasSheetFile(qt::toUtf8(file.filename()))) {
                return false;
            }
            derivadasSheets.push_back(file);
            return true;
        });
        if (selection.empty()) {
            return complete(runBatch(request, {&request.progress, 0, request.files.size(), 1, false,
                                               &reportedNewSamSectors}));
        }
        ports::ImportSummary totalSummary;
        totalSummary.files.reserve(request.files.size());
        // The SSAs the batches before the current one counted as open after terminal.
        std::unordered_set<std::string> openAfterTerminalSsas;
        std::string diagnostic;
        bool warning = false;
        bool informationalWarningsOnly = true;
        bool anySuccess = false;
        bool anyChange = false;
        bool hadFailure = false;
        bool hadRejection = false;
        std::size_t completedBatchCount = 0;
        for (std::size_t batchStart = 0, batchEnd = 0; batchStart < selection.size();
             batchStart = batchEnd) {
            batchEnd = (std::min)(selection.size(), batchStart + kMaxImportFilesPerBatch);
            // Files with the same date rank equally: their rows are settled by content, which
            // is only possible when they are in the same batch. A group of them cut by the end
            // of this batch goes whole to the next one (an undated group has no date to share;
            // a group as large as a batch cannot be kept together and is cut as before).
            if (batchEnd < selection.size()) {
                const auto date = importFileDate(selection[batchEnd]);
                auto groupStart = batchEnd;
                while (!date.empty() && groupStart > batchStart &&
                       importFileDate(selection[groupStart - 1]) == date) {
                    --groupStart;
                }
                if (groupStart > batchStart) {
                    batchEnd = groupStart;
                }
            }
            ports::ImportExternalFilesRequest batchRequest;
            batchRequest.execution = request.execution;
            batchRequest.files.assign(selection.begin() + static_cast<std::ptrdiff_t>(batchStart),
                                      selection.begin() + static_cast<std::ptrdiff_t>(batchEnd));
            if (batchEnd == selection.size()) {
                batchRequest.files.insert(batchRequest.files.end(), derivadasSheets.begin(),
                                          derivadasSheets.end());
            }
            std::vector<std::string> batchOpenAfterTerminalSsas;
            const ProgressContext progress{
                &request.progress,          batchStart, request.files.size(),
                completedBatchCount + 1,    false,      &reportedNewSamSectors,
                &batchOpenAfterTerminalSsas};
            auto batchResult = runBatch(batchRequest, progress);
            ++completedBatchCount;
            if (batchResult.importSummary) {
                dropRepeatedOpenAfterTerminal(*batchResult.importSummary,
                                              batchOpenAfterTerminalSsas, openAfterTerminalSsas);
                mergeImportSummary(totalSummary, *batchResult.importSummary);
            }
            if (!batchResult.diagnostic.empty()) {
                appendDiagnostic(diagnostic, "batch=" + std::to_string(completedBatchCount) + " " +
                                                 batchResult.diagnostic);
            }
            warning = warning || batchResult.warning;
            informationalWarningsOnly =
                informationalWarningsOnly &&
                (!batchResult.warning || batchResult.informationalWarningOnly);
            anySuccess = anySuccess || batchResult.ok();
            anyChange = anyChange || batchResult.status == ports::WorkflowStatus::Succeeded;
            hadFailure = hadFailure || batchResult.status == ports::WorkflowStatus::Failed;
            hadRejection = hadRejection || batchResult.status == ports::WorkflowStatus::Rejected;
            if (batchResult.status == ports::WorkflowStatus::Canceled ||
                stopToken.stop_requested()) {
                auto remaining = std::vector<std::filesystem::path>(
                    selection.begin() + static_cast<std::ptrdiff_t>(batchEnd), selection.end());
                if (batchEnd < selection.size()) {
                    remaining.insert(remaining.end(), derivadasSheets.begin(),
                                     derivadasSheets.end());
                }
                for (const auto& file : remaining) {
                    ++totalSummary.discovered;
                    ++totalSummary.preserved;
                    totalSummary.files.push_back({.source = qt::toUtf8(file.filename()),
                                                  .status = ports::ImportFileStatus::Canceled});
                }
                refreshFinalSituations(totalSummary, databasePath_, stopToken);
                return complete(withSummary(
                    {ports::WorkflowStatus::Canceled,
                     "import_xlsx_to_sqlite canceled batch=" + std::to_string(completedBatchCount),
                     true, std::move(diagnostic)},
                    totalSummary));
            }
        }
        // Batches that only read unchanged workbooks report NoChanges, as a single batch does.
        const auto status = hadFailure   ? ports::WorkflowStatus::Failed
                            : anyChange  ? ports::WorkflowStatus::Succeeded
                            : anySuccess ? ports::WorkflowStatus::NoChanges
                                         : ports::WorkflowStatus::Rejected;
        warning = warning || hadFailure || hadRejection;
        ports::WorkflowResult result{status,
                                     batchedImportMessage(totalSummary, completedBatchCount),
                                     warning, std::move(diagnostic)};
        result.informationalWarningOnly =
            warning && informationalWarningsOnly && !hadFailure && !hadRejection;
        refreshFinalSituations(totalSummary, databasePath_, stopToken);
        return complete(withSummary(std::move(result), totalSummary));
    }

    ports::WorkflowResult SpreadsheetImportWorkflowPort::importExternalFilesBatch(
        const ports::ImportExternalFilesRequest& request, const std::stop_token& stopToken,
        const ProgressContext& progress) const {
        if (progress.batchIndex == 1) {
            reportProgress(progress, ports::WorkflowProgressStage::Preparing,
                           ports::WorkflowProgressLevel::Information, progress.fileOffset,
                           kProgressNone, "Preparando importa\xC3\xA7\xC3\xA3o");
        }
        if (const auto validation = request.execution.validationError(); !validation.empty()) {
            return withSummary(
                {ports::WorkflowStatus::Rejected,
                 "import_external_files invalid_import_execution_options " + validation},
                selectedFilesSummary(request.files, ports::ImportFileStatus::Rejected));
        }
        if (request.files.empty()) {
            return withSummary(
                {ports::WorkflowStatus::Rejected, "import_external_files no_files_selected"}, {});
        }
        auto importLock =
            acquireImportLocks(importLockPath_, importLockPathDiagnostic_, databasePath_,
                               request.files, "import_external_files", stopToken);
        if (!importLock) {
            return std::move(importLock.failure);
        }
        auto staging = stager_.stageExternalFiles(request.files, stopToken);
        if (progress.batchIndex == 1) {
            reportProgress(progress, ports::WorkflowProgressStage::Discovering,
                           ports::WorkflowProgressLevel::Information, progress.fileOffset,
                           kProgressAfterDiscovery, "Arquivos preparados");
        }
        std::vector<std::size_t> selectedPendingSummaryIndices;
        if (progress.batchIndex == 1) {
            reportProgress(progress, ports::WorkflowProgressStage::Consolidating,
                           ports::WorkflowProgressLevel::Information, progress.fileOffset,
                           kProgressAfterDiscovery,
                           "Verificando consolida\xC3\xA7\xC3\xA3o pendente");
        }
        if (auto resumed = resumePendingConsolidation(stopToken, request.execution.sqliteBusyWait,
                                                      &staging, &selectedPendingSummaryIndices)) {
            if (resumed->status == ports::WorkflowStatus::Canceled) {
                return importDiscoveredFiles(staging, false, stopToken, request.execution, nullptr,
                                             &progress);
            }
            if (!resumed->ok() || resumed->warning) {
                const auto cleanupDiagnostic = stager_.discardOwnedArtifacts(staging);
                if (!cleanupDiagnostic.empty()) {
                    resumed->status = ports::WorkflowStatus::Failed;
                    resumed->message = "import_xlsx_to_sqlite staging_cleanup_failed";
                    appendDiagnostic(resumed->diagnostic, cleanupDiagnostic);
                }
                if (!resumed->importSummary) {
                    auto summary = makeImportSummary(staging);
                    markUncommitted(summary, ports::ImportFileStatus::Failed);
                    return withSummary(incompleteResume(std::move(*resumed), stopToken), summary);
                }
                return incompleteResume(std::move(*resumed), stopToken);
            }
            ImportStagingResult pendingSelection;
            for (const auto& file : staging.files) {
                if (std::ranges::find(selectedPendingSummaryIndices, file.summaryIndex) !=
                    selectedPendingSummaryIndices.end()) {
                    pendingSelection.files.push_back(file);
                }
            }
            const auto cleanupDiagnostic = stager_.discardOwnedArtifacts(pendingSelection);
            if (!cleanupDiagnostic.empty()) {
                resumed->status = ports::WorkflowStatus::Failed;
                resumed->message = "import_xlsx_to_sqlite staging_cleanup_failed";
                appendDiagnostic(resumed->diagnostic, cleanupDiagnostic);
                return std::move(*resumed);
            }
            removeStagedSummaryIndices(staging, selectedPendingSummaryIndices);
            if (staging.discovered == 0) {
                return std::move(*resumed);
            }
            return importDiscoveredFiles(staging, false, stopToken, request.execution, nullptr,
                                         &progress);
        }
        return importDiscoveredFiles(staging, false, stopToken, request.execution, nullptr,
                                     &progress);
    }

    ports::WorkflowResult
    SpreadsheetImportWorkflowPort::importSamArtifacts(const ports::SamImportRequest& request,
                                                      const std::stop_token stopToken) {
        std::vector<std::filesystem::path> files;
        files.reserve(request.artifacts.size());
        for (const auto& artifact : request.artifacts) {
            files.push_back(artifact.path);
        }
        ports::ImportExecutionOptions execution;
        execution.rowsPerChunk = request.rowsPerChunk;
        execution.sqliteBusyWait = request.sqliteBusyWait;
        if (const auto validation = execution.validationError(); !validation.empty()) {
            return withSummary({ports::WorkflowStatus::Rejected,
                                "sam_import invalid_import_execution_options " + validation},
                               selectedFilesSummary(files, ports::ImportFileStatus::Rejected));
        }
        if (request.artifacts.empty()) {
            return withSummary({ports::WorkflowStatus::Rejected, "sam_import no_artifacts"}, {});
        }
        auto importLock = acquireImportLocks(importLockPath_, importLockPathDiagnostic_,
                                             databasePath_, files, "sam_import", stopToken);
        if (!importLock) {
            return std::move(importLock.failure);
        }
        if (auto resumed = resumePendingConsolidation(stopToken, execution.sqliteBusyWait)) {
            if (!resumed->ok()) {
                return std::move(*resumed);
            }
            if (resumed->warning) {
                // A partial failure keeps its own message; only a real stop is a cancellation.
                auto incomplete = incompleteResume(std::move(*resumed), stopToken);
                if (incomplete.status == ports::WorkflowStatus::Canceled) {
                    incomplete.message = "sam_import canceled_during_consolidation_resume";
                }
                return incomplete;
            }
        }
        auto staging = stager_.stageExternalFiles(files, stopToken);
        if (staging.files.size() != request.artifacts.size() || staging.failedCopies > 0 ||
            staging.legacyXls > 0 || staging.unsupported > 0) {
            staging.operationalFailure = staging.failedCopies > 0;
            if (staging.rejectionReason.empty()) {
                staging.rejectionReason = "sam_staging_incomplete";
            }
        }
        auto result =
            importDiscoveredFiles(staging, false, stopToken, execution, &request.artifacts);
        if (result.ok()) {
            searchIndex_.requestRebuild();
        }
        return result;
    }

    ports::WorkflowResult SpreadsheetImportWorkflowPort::rescan(const ports::RescanRequest& request,
                                                                const std::stop_token stopToken) {
        std::unordered_set<std::string> reportedNewSamSectors;
        ProgressContext progress{&request.progress, 0, 0, 1, true, &reportedNewSamSectors};
        const auto ssasBefore = databaseSsaCount(databasePath_, stopToken);
        auto result = rescanInternal(request, stopToken, progress);
        recordDatabaseCounts(result, ssasBefore, databasePath_, stopToken);
        if (result.ok()) {
            searchIndex_.requestRebuild();
        }
        reportProgress(progress, ports::WorkflowProgressStage::Completed, completionLevel(result),
                       progress.totalFiles, kProgressCompleted, result.message, result.diagnostic);
        return result;
    }

    ports::WorkflowResult
    SpreadsheetImportWorkflowPort::rescanInternal(const ports::RescanRequest& request,
                                                  const std::stop_token& stopToken,
                                                  ProgressContext& progress) {
        reportProgress(progress, ports::WorkflowProgressStage::Preparing,
                       ports::WorkflowProgressLevel::Information, 0, kProgressNone,
                       "Preparando reescaneamento");
        if (const auto validation = request.execution.validationError(); !validation.empty()) {
            return withSummary({ports::WorkflowStatus::Rejected,
                                "rescan invalid_import_execution_options " + validation},
                               {});
        }
        if (stopToken.stop_requested()) {
            return withSummary(canceled("rescan"), {});
        }
        const bool replaceAll = request.mode == ports::RescanMode::Full;
        const auto directoryStatus = stager_.validateInputDirectory(stopToken);
        if (!directoryStatus.rejectionReason.empty()) {
            return importDiscoveredFiles(directoryStatus, replaceAll, stopToken, request.execution);
        }
        auto importLock = acquireImportLocks(importLockPath_, importLockPathDiagnostic_,
                                             databasePath_, {}, "rescan", stopToken);
        if (!importLock) {
            return std::move(importLock.failure);
        }
        reportProgress(progress, ports::WorkflowProgressStage::Preparing,
                       ports::WorkflowProgressLevel::Information, 0, kProgressCheckingConsolidation,
                       "Verificando consolida\xC3\xA7\xC3\xA3o pendente");
        auto resumed = resumePendingConsolidation(stopToken, request.execution.sqliteBusyWait);
        if (resumed && (resumed->status == ports::WorkflowStatus::Canceled || !resumed->ok() ||
                        resumed->warning)) {
            return incompleteResume(std::move(*resumed), stopToken);
        }
        auto staging = stager_.stageInputFiles(stopToken, replaceAll);
        progress.totalFiles = staging.files.size();
        reportProgress(progress, ports::WorkflowProgressStage::Discovering,
                       ports::WorkflowProgressLevel::Information, 0, kProgressAfterDiscovery,
                       "Arquivos descobertos: " + std::to_string(progress.totalFiles));
        if (staging.operationalFailure || !staging.rejectionReason.empty()) {
            return importDiscoveredFiles(staging, replaceAll, stopToken, request.execution);
        }
        if (resumed && staging.files.empty()) {
            return std::move(*resumed);
        }
        if (staging.files.empty()) {
            return importDiscoveredFiles(staging, replaceAll, stopToken, request.execution);
        }
        const auto uncommittedResult =
            [&](ports::WorkflowResult result, const ports::ImportFileStatus fileStatus,
                const ports::ImportSummary* const candidateSummary = nullptr,
                const bool abortedByFile = false) {
                auto summary =
                    candidateSummary == nullptr ? makeImportSummary(staging) : *candidateSummary;
                markUncommitted(summary, fileStatus, abortedByFile);
                // The message keeps the attempt counters as a diagnostic; say nothing was written.
                result.message += " committed=0";
                return withSummary(std::move(result), summary);
            };
        std::error_code databaseDirectoryError;
        const auto databaseDirectory = databasePath_.parent_path();
        const auto databaseDirectoryStatus =
            std::filesystem::status(databaseDirectory, databaseDirectoryError);
        if (databaseDirectoryError || !std::filesystem::is_directory(databaseDirectoryStatus)) {
            const auto diagnostic =
                databaseDirectoryError
                    ? "cannot access database target directory: " + databaseDirectoryError.message()
                    : "database target path is not a directory";
            return uncommittedResult({ports::WorkflowStatus::Failed,
                                      "rescan database snapshot failed", false, diagnostic},
                                     ports::ImportFileStatus::Failed);
        }
        // The full working copy lives next to the database and is named after it, so one a
        // killed rescan left is found and removed by the next rescan of this database, which
        // holds its write lock here.
        const auto workingPrefix = ".ssa-rescan-" + qt::toUtf8(databasePath_.filename()) + "-";
        removeAbandonedRescanCopies(databaseDirectory, workingPrefix);
        QTemporaryDir workingDirectory(
            qt::toQString(databaseDirectory / (workingPrefix + "XXXXXX")));
        if (!workingDirectory.isValid()) {
            return uncommittedResult(
                {ports::WorkflowStatus::Failed, "rescan working directory unavailable"},
                ports::ImportFileStatus::Failed);
        }
        const auto workingDatabase =
            qt::toFileSystemPath(workingDirectory.path()) / databasePath_.filename();
        try {
            reportProgress(progress, ports::WorkflowProgressStage::CopyingDatabase,
                           ports::WorkflowProgressLevel::Information, 0, kProgressCopyingDatabase,
                           "Copiando banco para valida\xC3\xA7\xC3\xA3o");
            backupDatabaseSnapshot(
                databasePath_, workingDatabase, stopToken, request.execution.sqliteBusyWait,
                DatabaseSnapshotPhase::InitialCopy, synchronization_.snapshotLocked.get());
            SpreadsheetImportWorkflowPort workingPort(inputFolder_, workingDatabase, columns_,
                                                      false, synchronization_);
            std::unordered_map<std::string, std::size_t> winningSources;
            auto result = workingPort.importDiscoveredFiles(staging, replaceAll, stopToken,
                                                            request.execution, nullptr, &progress,
                                                            replaceAll ? &winningSources : nullptr);
            if (result.status == ports::WorkflowStatus::Failed && result.importSummary) {
                // The working copy is discarded, so no file of this run reached the database.
                const auto summary = *result.importSummary;
                return uncommittedResult(std::move(result), ports::ImportFileStatus::Failed,
                                         &summary, summary.failed > 0);
            }
            if (!result.ok()) {
                return result;
            }
            if (stopToken.stop_requested()) {
                return uncommittedResult(canceled("rescan"), ports::ImportFileStatus::Canceled,
                                         result.importSummary ? &*result.importSummary : nullptr);
            }
            if (!result.importSummary) {
                result.warning = true;
                result.informationalWarningOnly = false;
                appendDiagnostic(result.diagnostic, "rescan summary unavailable");
                return result;
            }
            const auto consolidable = rescanConsolidation(staging, *result.importSummary);
            const auto consolidationPlan = consolidator_.plan(consolidable.manifest, stopToken);
            if (consolidationPlan.canceled || !consolidationPlan.error.empty()) {
                const auto canceledPlan = consolidationPlan.canceled;
                return uncommittedResult(
                    {canceledPlan ? ports::WorkflowStatus::Canceled : ports::WorkflowStatus::Failed,
                     canceledPlan ? "rescan canceled error=consolidation_canceled"
                                  : "rescan error=consolidation_failed",
                     canceledPlan,
                     canceledPlan ? "rescan consolidation canceled" : consolidationPlan.error},
                    canceledPlan ? ports::ImportFileStatus::Canceled
                                 : ports::ImportFileStatus::Failed,
                    &*result.importSummary);
            }
            if (replaceAll) {
                // Report what changed for the user, not that the rebuilt table was rewritten.
                if (const auto changes = sqlite::classifyRescanChanges(
                        databasePath_, workingDatabase, "ssa_table", stopToken, winningSources)) {
                    applyRescanChanges(*changes, result);
                }
            }
            reportProgress(progress, ports::WorkflowProgressStage::PublishingDatabase,
                           ports::WorkflowProgressLevel::Information, progress.totalFiles,
                           kProgressPublishingDatabase, "Publicando banco validado");
            backupDatabaseSnapshot(
                workingDatabase, databasePath_, stopToken, request.execution.sqliteBusyWait,
                DatabaseSnapshotPhase::Publication, synchronization_.snapshotLocked.get());
            reportProgress(progress, ports::WorkflowProgressStage::Consolidating,
                           ports::WorkflowProgressLevel::Information, progress.totalFiles,
                           kProgressConsolidating, "Consolidando arquivos processados");
            consolidateRescan(consolidator_, writer_, consolidationPlan, consolidable, stopToken,
                              request.execution.sqliteBusyWait, result);
            return result;
        } catch (const std::system_error& error) {
            if (error.code() == std::make_error_code(std::errc::operation_canceled)) {
                return uncommittedResult(canceled("rescan"), ports::ImportFileStatus::Canceled);
            }
            return uncommittedResult({ports::WorkflowStatus::Failed,
                                      "rescan database snapshot failed", false, error.what()},
                                     ports::ImportFileStatus::Failed);
        } catch (const ports::OperationError& error) {
            return uncommittedResult({ports::WorkflowStatus::Failed,
                                      "rescan database snapshot failed", false, error.diagnostic()},
                                     ports::ImportFileStatus::Failed);
        } catch (const std::exception& error) {
            return uncommittedResult({ports::WorkflowStatus::Failed,
                                      "rescan database snapshot failed", false, error.what()},
                                     ports::ImportFileStatus::Failed);
        }
    }

    ports::WorkflowResult SpreadsheetImportWorkflowPort::importDiscoveredFiles(
        const ImportStagingResult& files, const bool replaceAll, const std::stop_token& stopToken,
        const ports::ImportExecutionOptions& execution,
        const std::vector<ports::SamArtifact>* samArtifacts, const ProgressContext* const progress,
        std::unordered_map<std::string, std::size_t>* const winningSources) const {
        constexpr const char* operation = "import_xlsx_to_sqlite";
        const bool atomicBatch = replaceAll || samArtifacts != nullptr;
        auto importSummary = makeImportSummary(files);
        std::unordered_set<std::string> localReportedNewSamSectors;
        auto& reportedNewSamSectors =
            progress != nullptr && progress->reportedNewSamSectors != nullptr
                ? *progress->reportedNewSamSectors
                : localReportedNewSamSectors;
        // The file being imported: its duration is closed when the next file starts, when the
        // loop ends, or when an early result is built (which copies the summary).
        ports::ImportFileResult* timedFile = nullptr;
        auto timedFileStarted = std::chrono::steady_clock::now();
        // P59: wall time of each import phase of this run, logged once after the write.
        std::chrono::steady_clock::duration readTime{};
        std::chrono::steady_clock::duration mapTime{};
        std::chrono::steady_clock::duration sourceValuesTime{};
        std::chrono::steady_clock::duration groupTime{};
        const auto closeFileDuration = [&timedFile, &timedFileStarted] {
            if (timedFile != nullptr) {
                timedFile->duration = std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now() - timedFileStarted);
                timedFile = nullptr;
            }
        };
        const auto discardBeforeCommit = [this, &files, &importSummary, &timedFile,
                                          &closeFileDuration](ports::WorkflowResult result) {
            // Inside the loop the current file is still timed; it aborted the batch when it
            // recorded its reason. After the loop nothing is timed: the operation failed.
            const bool abortedByFile = timedFile != nullptr && !timedFile->reason.empty();
            closeFileDuration();
            if (!files.diagnostic.empty()) {
                if (!result.diagnostic.empty()) {
                    result.diagnostic += "; ";
                }
                result.diagnostic += files.diagnostic;
            }
            const auto cleanupDiagnostic = stager_.discardOwnedArtifacts(files);
            if (!cleanupDiagnostic.empty()) {
                if (!result.diagnostic.empty()) {
                    result.diagnostic += "; ";
                }
                result.diagnostic += cleanupDiagnostic;
            }
            if (files.warning || !cleanupDiagnostic.empty()) {
                result.warning = true;
                result.informationalWarningOnly = false;
            }
            const auto fileStatus = result.status == ports::WorkflowStatus::Canceled
                                        ? ports::ImportFileStatus::Canceled
                                    : result.status == ports::WorkflowStatus::Rejected
                                        ? ports::ImportFileStatus::Rejected
                                        : ports::ImportFileStatus::Failed;
            markUncommitted(importSummary, fileStatus, abortedByFile);
            return withSummary(std::move(result), importSummary);
        };
        if (stopToken.stop_requested()) {
            return discardBeforeCommit(canceled(operation));
        }
        if (files.rejectionReason == "staging_cleanup_failed") {
            markUncommitted(importSummary, ports::ImportFileStatus::Failed);
            ports::WorkflowResult result{ports::WorkflowStatus::Failed,
                                         "import_xlsx_to_sqlite staging_cleanup_failed", false,
                                         files.diagnostic};
            return withSummary(std::move(result), importSummary);
        }
        if (auto failure = stagingFailure(operation, files, replaceAll)) {
            return discardBeforeCommit(std::move(*failure));
        }
        if (files.files.empty()) {
            if (replaceAll) {
                return withSummary({ports::WorkflowStatus::Rejected,
                                    std::string{operation} + " no_importable_files"},
                                   importSummary);
            }
            const auto derivadas = synchronizeDerivadas(databasePath_, files, false, stopToken,
                                                        execution.sqliteBusyWait);
            if (!derivadas.written && stopToken.stop_requested()) {
                return discardBeforeCommit(canceled(operation));
            }
            ports::WorkflowResult result{derivadas.written ? ports::WorkflowStatus::Succeeded
                                                           : ports::WorkflowStatus::Rejected,
                                         derivadas.written
                                             ? std::string{operation} + " derivadas_db_only_sync"
                                             : rejectedMessage(operation, files),
                                         !derivadas.diagnostic.empty(), derivadas.diagnostic};
            return discardBeforeCommit(std::move(result));
        }

        SsaImportWriteSummary totalSummary;
        totalSummary.files = files.files.size();
        bool ignoredWorkbook = false;
        std::unique_ptr<sqlite::SqliteSsaImportWriter::WriteSession> writeSession;
        try {
            writeSession = std::make_unique<sqlite::SqliteSsaImportWriter::WriteSession>(
                writer_.startSession(replaceAll, stopToken, execution.sqliteBusyWait));
        } catch (const std::system_error& error) {
            if (error.code() == std::make_error_code(std::errc::operation_canceled)) {
                return discardBeforeCommit(canceled(operation));
            }
            return discardBeforeCommit(failed(operation, files, totalSummary, 1, error.what()));
        } catch (const ports::OperationError& error) {
            return discardBeforeCommit(
                failed(operation, files, totalSummary, 1, error.diagnostic()));
        } catch (const std::exception& exc) {
            return discardBeforeCommit(failed(operation, files, totalSummary, 1, exc.what()));
        }
        // Ends the run before its commit: rolls the write session back, then discards the
        // staged copies.
        const auto abortRun = [&discardBeforeCommit, &writeSession](ports::WorkflowResult result) {
            return discardBeforeCommit(rollbackSession(*writeSession, std::move(result)));
        };
        std::size_t failedFiles = 0;
        std::vector<PendingImportOutcome> pendingOutcomes;
        pendingOutcomes.reserve(files.files.size());
        // Rows of the accepted files, written once per SSA at the end of the run.
        SsaImportRunRows runRows;
        // Python stages the events of a file only with its valid rows.
        domain::SsaEventRecordSet runEvents;
        // Generic incremental imports isolate a rejected workbook inside its savepoint.
        // Full rescans and SAM snapshots are one atomic batch.
        ImportStagingResult unconsolidatedStaging;
        std::string perFileDiagnostic;
        std::string batchRejectionError;
        // The database ended the transaction before the commit: nothing of this batch is
        // written or journaled, so its staged copies must not stay in docs_entrada.
        const auto discardAbortedBatch = [this, &files] {
            if (const auto cleanup = stager_.discardOwnedArtifacts(files); !cleanup.empty()) {
                qWarning().noquote()
                    << "Import staging cleanup failed:" << QString::fromStdString(cleanup);
            }
        };
        const auto commitFile = [&] {
            try {
                writeSession->commitFile();
            } catch (...) {
                discardAbortedBatch();
                throw;
            }
        };
        const auto isolateFileFailure = [&](const StagedImportFile& stagedFile,
                                            const std::string_view reason,
                                            const std::string_view detail = {}) {
            try {
                writeSession->rollbackFile();
            } catch (const std::exception& rollbackError) {
                // The database already ended the transaction (full disk, I/O error): keep the
                // failure that caused it, not only the missing savepoint.
                discardAbortedBatch();
                const auto* operationError =
                    dynamic_cast<const ports::OperationError*>(&rollbackError);
                throw ports::OperationError(
                    "Falha ao atualizar o banco de dados",
                    "file=" + stagedFile.originalFilename + " " + std::string{reason} + " " +
                        std::string{detail} + "; file rollback failed: " +
                        (operationError == nullptr ? std::string{rollbackError.what()}
                                                   : operationError->diagnostic()));
            }
            auto& fileResult = importSummary.files[stagedFile.summaryIndex];
            const bool operationalFailure = reason == reasons::kOperationFailed;
            fileResult.status = operationalFailure ? ports::ImportFileStatus::Failed
                                                   : ports::ImportFileStatus::Rejected;
            fileResult.reason = std::string{reason};
            fileResult.detail = std::string{detail};
            importSummary.validRows -= fileResult.validRows;
            importSummary.inserts -= fileResult.inserts;
            importSummary.updates -= fileResult.updates;
            importSummary.verified -= fileResult.verified;
            importSummary.unchangedRows -= fileResult.unchangedRows;
            fileResult.validRows = 0;
            fileResult.inserts = 0;
            fileResult.updates = 0;
            fileResult.verified = 0;
            fileResult.unchangedRows = 0;
            if (operationalFailure) {
                ++importSummary.failed;
                ++failedFiles;
            } else {
                ++importSummary.rejected;
            }
            if (batchRejectionError.empty()) {
                batchRejectionError = std::string{reason} + " file=" + stagedFile.originalFilename;
            }
            std::string diagnosticLine =
                "file=" + stagedFile.originalFilename + " rejected=" + std::string{reason};
            if (!detail.empty()) {
                diagnosticLine += " detail=" + std::string{detail};
            }
            // The aggregate report is bounded; retain the complete per-file evidence in logs.
            qWarning().noquote() << QString::fromStdString(diagnosticLine);
            appendDiagnostic(perFileDiagnostic, diagnosticLine);
            unconsolidatedStaging.files.push_back(stagedFile);
        };
        for (std::size_t fileIndex = 0; fileIndex < files.files.size(); ++fileIndex) {
            const auto& file = files.files[fileIndex];
            auto& fileResult = importSummary.files[file.summaryIndex];
            closeFileDuration();
            timedFile = &fileResult;
            timedFileStarted = std::chrono::steady_clock::now();
            if (progress != nullptr) {
                const auto currentFile = progress->fileOffset + fileIndex + 1;
                const auto percentage = runProgressPercent(
                    currentFile, static_cast<double>(progress->fileOffset), progress->totalFiles);
                reportProgress(*progress, ports::WorkflowProgressStage::ProcessingFile,
                               ports::WorkflowProgressLevel::Information, currentFile, percentage,
                               "Arquivo " + std::to_string(currentFile) + "/" +
                                   std::to_string(progress->totalFiles),
                               "Processando: " + file.originalFilename, file.originalFilename);
            }
            if (stopToken.stop_requested()) {
                return abortRun(canceled(operation));
            }
            // Dedicated sync after the SSA commit; these sheets never enter its mapper or manifest.
            if (DerivadasSourceReader::isDerivadasSheetFile(file.originalFilename)) {
                continue;
            }
            SsaImportBatch batch;
            std::size_t validRows = 0;
            std::string samRejectionReason;
            // Source values of this file only; written inside its savepoint once accepted.
            domain::SsaSourceValueSet fileSourceValues;
            ChunkedWorkbookImportResult chunkedWorkbookResult;
            bool hasChunkedWorkbookResult = false;
            bool appliedChunkedWorkbookResult = false;
            const auto applyChunkedWorkbookResult = [&] {
                if (!hasChunkedWorkbookResult || appliedChunkedWorkbookResult) {
                    return;
                }
                batch = std::move(chunkedWorkbookResult.batch);
                validRows = chunkedWorkbookResult.validRows;
                fileSourceValues = std::move(chunkedWorkbookResult.sourceValues);
                appliedChunkedWorkbookResult = true;
            };
            try {
                writeSession->beginFile();
                if (!file.deferredReason.empty()) {
                    throw SourceReadDeferred(file.deferredReason, file.deferredDiagnostic);
                }
                if (samArtifacts != nullptr) {
                    auto adapted = readAndAdaptSamWorkbook(
                        file, samArtifacts->at(file.summaryIndex), stopToken,
                        synchronization_.afterFirstSourceChunkRead, fileSourceValues);
                    if (!adapted.ok()) {
                        samRejectionReason = std::move(adapted.rejectionReason);
                    } else {
                        batch = SsaSpreadsheetMapper::map(std::move(adapted.table), stopToken);
                        validRows = batch.rows.size();
                    }
                } else {
                    hasChunkedWorkbookResult = true;
                    const auto readStarted = std::chrono::steady_clock::now();
                    readChunkedWorkbook(file, execution.rowsPerChunk, stopToken,
                                        chunkedWorkbookResult,
                                        synchronization_.afterFirstSourceChunkRead);
                    readTime += std::chrono::steady_clock::now() - readStarted;
                    mapTime += chunkedWorkbookResult.mapTime;
                    applyChunkedWorkbookResult();
                }
            } catch (const SourceReadDeferred& error) {
                isolateFileFailure(file, error.reason(), error.what());
                if (atomicBatch) {
                    return abortRun({ports::WorkflowStatus::Rejected,
                                     std::string{operation} + " " + batchRejectionError, true,
                                     perFileDiagnostic});
                }
                continue;
            } catch (const std::system_error& error) {
                applyChunkedWorkbookResult();
                if (error.code() == std::make_error_code(std::errc::operation_canceled)) {
                    return abortRun(canceled(operation));
                }
                if (!atomicBatch) {
                    isolateFileFailure(file, reasons::kOperationFailed, error.what());
                    continue;
                }
                fileResult.reason = reasons::kOperationFailed;
                fileResult.detail = error.what();
                ++failedFiles;
                return abortRun(failed(operation, files, totalSummary, failedFiles,
                                       "file=" + file.originalFilename + "; " + error.what()));
            } catch (const ports::OperationError& error) {
                applyChunkedWorkbookResult();
                if (!atomicBatch) {
                    const auto reason = error.diagnostic() == reasons::kDuplicateConflict
                                            ? std::string_view{reasons::kDuplicateConflict}
                                            : std::string_view{reasons::kOperationFailed};
                    isolateFileFailure(file, reason, error.diagnostic());
                    continue;
                }
                fileResult.reason = reasons::kOperationFailed;
                fileResult.detail = error.diagnostic();
                ++failedFiles;
                return abortRun(
                    failed(operation, files, totalSummary, failedFiles,
                           "file=" + file.originalFilename + "; " + error.diagnostic()));
            } catch (const std::exception& exc) {
                applyChunkedWorkbookResult();
                // Owner decision P99: in a rescan a workbook whose content is not usable is set
                // aside like an unrecognized one (kept where it is) and the run goes on. I/O,
                // database and cancellation errors never reach this branch.
                if (progress != nullptr && progress->rescan &&
                    dynamic_cast<const XlsxFormatError*>(&exc) != nullptr) {
                    commitFile();
                    fileResult.status = ports::ImportFileStatus::Ignored;
                    fileResult.reason = reasons::kDamagedWorkbook;
                    fileResult.detail = exc.what();
                    ++importSummary.ignored;
                    ++importSummary.preserved;
                    ignoredWorkbook = true;
                    unconsolidatedStaging.files.push_back(file);
                    const auto line = "file=" + file.originalFilename +
                                      " ignored=damaged_workbook detail=" + exc.what();
                    qWarning().noquote() << QString::fromStdString(line);
                    appendDiagnostic(perFileDiagnostic, line);
                    continue;
                }
                if (!atomicBatch) {
                    isolateFileFailure(file, reasons::kOperationFailed, exc.what());
                    continue;
                }
                fileResult.reason = reasons::kOperationFailed;
                fileResult.detail = exc.what();
                ++failedFiles;
                return abortRun(failed(operation, files, totalSummary, failedFiles,
                                       "file=" + file.originalFilename + "; " + exc.what()));
            }
            if (stopToken.stop_requested()) {
                return abortRun(canceled(operation));
            }
            fileResult.validRows = validRows;
            reportWorkbookWarnings(file.originalFilename, fileIndex, batch, progress,
                                   reportedNewSamSectors);
            fileResult.invalidRows = batch.invalidRows;
            fileResult.invalidNumberRows = batch.invalidNumberRows;
            fileResult.invalidDescriptionRows = batch.invalidDescriptionRows;
            fileResult.invalidDateRows = batch.invalidDateRows;
            fileResult.expectedNoDateRows = batch.expectedNoDateRows;
            importSummary.validRows += validRows;
            importSummary.invalidRows += batch.invalidRows;
            importSummary.invalidNumberRows += batch.invalidNumberRows;
            importSummary.invalidDescriptionRows += batch.invalidDescriptionRows;
            importSummary.invalidDateRows += batch.invalidDateRows;
            importSummary.skippedRows += batch.skippedRows;
            totalSummary.skippedRows += batch.skippedRows;
            totalSummary.invalidRows += batch.invalidRows;
            totalSummary.invalidNumberRows += batch.invalidNumberRows;
            totalSummary.invalidDescriptionRows += batch.invalidDescriptionRows;
            totalSummary.invalidDateRows += batch.invalidDateRows;
            if (!samRejectionReason.empty()) {
                fileResult.reason = reasons::kSamRejected;
                const auto cause = samRejectionReason + " file=" + file.originalFilename;
                return abortRun({ports::WorkflowStatus::Rejected,
                                 workflowMessage(operation, files, totalSummary, {0, cause})});
            }
            if (batch.mappingStatus == SpreadsheetMappingStatus::HeaderNotRecognized &&
                validRows > 0) {
                // A mapped sheet was already written before the unknown sheet: the
                // workbook is rejected as a whole, never committed as "ignored".
                if (!atomicBatch) {
                    isolateFileFailure(file, reasons::kHeaderNotRecognized);
                    continue;
                }
                fileResult.reason = reasons::kHeaderNotRecognized;
                return abortRun({ports::WorkflowStatus::Rejected,
                                 std::string{operation} +
                                     " header_not_recognized file=" + file.originalFilename});
            }
            if (batch.mappingStatus == SpreadsheetMappingStatus::HeaderNotRecognized) {
                commitFile();
                fileResult.status = ports::ImportFileStatus::Ignored;
                fileResult.reason = reasons::kHeaderNotRecognized;
                ++importSummary.ignored;
                ++importSummary.preserved;
                ignoredWorkbook = true;
                unconsolidatedStaging.files.push_back(file);
                continue;
            }
            if (batch.mappingStatus == SpreadsheetMappingStatus::RequiredColumnsMissing) {
                if (!atomicBatch) {
                    isolateFileFailure(file, reasons::kRequiredColumnsMissing);
                    continue;
                }
                fileResult.reason = reasons::kRequiredColumnsMissing;
                return abortRun({ports::WorkflowStatus::Rejected,
                                 std::string{operation} +
                                     " required_columns_missing file=" + file.originalFilename});
            }
            if (batch.mappingStatus == SpreadsheetMappingStatus::AmbiguousHeaders) {
                if (!atomicBatch) {
                    isolateFileFailure(file, reasons::kAmbiguousHeaders);
                    continue;
                }
                fileResult.reason = reasons::kAmbiguousHeaders;
                return abortRun(
                    {ports::WorkflowStatus::Rejected,
                     std::string{operation} + " ambiguous_headers file=" + file.originalFilename});
            }
            if (validRows == 0 && replaceAll) {
                fileResult.status = ports::ImportFileStatus::NoValidRows;
                fileResult.reason = reasons::kNoValidRows;
                return abortRun(
                    {ports::WorkflowStatus::Rejected, std::string{operation} + " no_valid_rows"});
            }
            if (validRows > 0) {
                batch.sourcePath =
                    file.originalPath.empty() ? file.workbookPath : file.originalPath;
                try {
                    // Before the run keeps anything of this file: a failure here rolls back
                    // the file savepoint and leaves nothing of the file in memory or database.
                    const auto sourceValuesStarted = std::chrono::steady_clock::now();
                    writeSession->writeSourceValues(fileSourceValues);
                    const auto groupStarted = std::chrono::steady_clock::now();
                    sourceValuesTime += groupStarted - sourceValuesStarted;
                    runRows.add(std::move(batch), file.summaryIndex, stopToken);
                    groupTime += std::chrono::steady_clock::now() - groupStarted;
                    for (auto& event : chunkedWorkbookResult.events) {
                        runEvents.add(std::move(event));
                    }
                } catch (const std::system_error& error) {
                    if (error.code() == std::make_error_code(std::errc::operation_canceled)) {
                        return abortRun(canceled(operation));
                    }
                    fileResult.reason = reasons::kOperationFailed;
                    ++failedFiles;
                    return abortRun(failed(operation, files, totalSummary, failedFiles,
                                           "file=" + file.originalFilename + "; " + error.what()));
                } catch (const ports::OperationError& error) {
                    // An invalid row rejects its own file before it joins the run.
                    if (!atomicBatch) {
                        isolateFileFailure(file, reasons::kOperationFailed, error.diagnostic());
                        continue;
                    }
                    fileResult.reason = reasons::kOperationFailed;
                    ++failedFiles;
                    return abortRun(
                        failed(operation, files, totalSummary, failedFiles,
                               "file=" + file.originalFilename + "; " + error.diagnostic()));
                }
            }
            commitFile();
            pendingOutcomes.push_back({&file, validRows > 0, file.summaryIndex});
            fileResult.status = validRows == 0
                                    ? ports::ImportFileStatus::NoValidRows
                                    : ports::ImportFileStatus::NoChanges; // Applied once it wins
        }
        closeFileDuration();
        // A round with derivadas sheets still commits: the Python import syncs them after it.
        if ((replaceAll || !hasDerivadasSheet(files)) &&
            (pendingOutcomes.empty() ||
             std::ranges::none_of(pendingOutcomes, [](const PendingImportOutcome& outcome) {
                 return outcome.hasValidRows;
             }))) {
            const std::string emptyBatchError =
                batchRejectionError.empty() ? reasons::kNoValidRows : batchRejectionError;
            if (!atomicBatch && (importSummary.rejected > 0 || importSummary.failed > 0)) {
                try {
                    writeSession->rollback();
                } catch (const ports::OperationError& error) {
                    return abortRun(failed(operation, files, totalSummary, 1, error.diagnostic()));
                } catch (const std::exception& error) {
                    return abortRun(failed(operation, files, totalSummary, 1, error.what()));
                }
                auto diagnostic = files.diagnostic;
                appendDiagnostic(diagnostic, perFileDiagnostic);
                // Rolled back: no file of this batch is consolidated, so none of its staged
                // copies may stay (a no-valid-rows one is not in unconsolidatedStaging).
                appendDiagnostic(diagnostic, stager_.discardOwnedArtifacts(files));
                importSummary.preserved = importSummary.files.size();
                importSummary.accepted = 0;
                return withSummary({importSummary.failed > 0 ? ports::WorkflowStatus::Failed
                                                             : ports::WorkflowStatus::Rejected,
                                    workflowMessage(operation, files, totalSummary,
                                                    {failedFiles, emptyBatchError}),
                                    true, std::move(diagnostic)},
                                   importSummary);
            }
            return abortRun({ports::WorkflowStatus::Rejected,
                             workflowMessage(operation, files, totalSummary, {0, emptyBatchError}),
                             false, perFileDiagnostic});
        }
        std::vector<ImportManifestEntry> manifest;
        manifest.reserve(pendingOutcomes.size());
        for (const auto& outcome : pendingOutcomes) {
            manifest.push_back({outcome.file->consolidationSources, outcome.hasValidRows,
                                outcome.file->consolidationFilename,
                                outcome.file->sourceSnapshots});
        }
        const auto consolidationPlan = consolidator_.plan(manifest, stopToken);
        if (consolidationPlan.canceled) {
            return abortRun(canceled(operation));
        }
        if (!consolidationPlan.error.empty()) {
            return abortRun(failed(operation, files, totalSummary, 1, consolidationPlan.error));
        }
        try {
            sqlite::SqliteSsaImportWriter::WriteProgress writeProgress;
            if (progress != nullptr) {
                const auto runEnd = progress->fileOffset + files.files.size();
                const auto writtenBefore = static_cast<double>(progress->fileOffset);
                const auto runFiles = static_cast<double>(files.files.size());
                const std::string writingStatus = "Gravando SSAs consolidadas";
                reportProgress(*progress, ports::WorkflowProgressStage::Committing,
                               ports::WorkflowProgressLevel::Information, runEnd,
                               kProgressOfCurrentFile, writingStatus);
                // From where the files of the run left the bar to where the next batch starts;
                // one report per step of the bar, as each report is a line of the dialog log.
                writeProgress =
                    [progress, runEnd, writtenBefore, runFiles, writingStatus,
                     reported = runProgressPercent(runEnd, writtenBefore, progress->totalFiles)](
                        const std::size_t rowsDone, const std::size_t totalRows) mutable {
                        const auto rowsShare =
                            static_cast<double>(rowsDone) / static_cast<double>(totalRows);
                        const auto percent = runProgressPercent(
                            runEnd, writtenBefore + runFiles * rowsShare, progress->totalFiles);
                        if (percent <= reported) {
                            return;
                        }
                        reported = percent;
                        reportProgress(*progress, ports::WorkflowProgressStage::Committing,
                                       ports::WorkflowProgressLevel::Information, runEnd, percent,
                                       writingStatus + ": " + std::to_string(rowsDone) + " de " +
                                           std::to_string(totalRows));
                    };
            }
            SsaImportBatchWriteSummary runWrite;
            const auto resolveStarted = std::chrono::steady_clock::now();
            auto writeStarted = resolveStarted;
            {
                const auto resolved = runRows.resolve(stopToken);
                writeStarted = std::chrono::steady_clock::now();
                runWrite = writeSession->write(resolved, pendingOutcomes.size(), 0, writeProgress);
                if (winningSources != nullptr) {
                    winningSources->reserve(resolved.rows.size());
                    for (std::size_t index = 0; index < resolved.rows.size(); ++index) {
                        winningSources->emplace(resolved.rows[index].at("numero_ssa"),
                                                resolved.sources[index]);
                    }
                }
            }
            const auto eventsStarted = std::chrono::steady_clock::now();
            writeSession->writeEventRecords(runEvents);
            const auto eventsFinished = std::chrono::steady_clock::now();
            for (const auto& [source, counts] : runWrite.bySource) {
                auto& fileResult = importSummary.files[source];
                fileResult.inserts = counts.rowsInserted;
                fileResult.updates = counts.rowsUpdated;
                fileResult.verified = counts.rowsVerified;
                fileResult.unchangedRows = counts.rowsUnchanged;
                if (counts.rowsInserted + counts.rowsUpdated + counts.rowsVerified > 0) {
                    fileResult.status = ports::ImportFileStatus::Applied;
                }
            }
            std::vector<ImportConsolidationMove> journalMoves;
            for (const auto& entry : consolidationPlan.entries) {
                std::ranges::copy_if(
                    entry.moves, std::back_inserter(journalMoves),
                    [](const auto& move) { return move.archivedIdentity.empty(); });
            }
            writeSession->recordConsolidation(journalMoves);
            int observedIsoYear = 0;
            const auto observedDate = QDate::currentDate();
            const int observedIsoWeek = observedDate.weekNumber(&observedIsoYear);
            if (progress != nullptr) {
                const auto currentFile = progress->fileOffset + files.files.size();
                reportProgress(*progress, ports::WorkflowProgressStage::UpdatingAnalytics,
                               ports::WorkflowProgressLevel::Information, currentFile,
                               progress->rescan ? kProgressRescanUpdatingAnalytics
                                                : kProgressOfWrittenRun,
                               "Atualizando indicadores");
            }
            const auto analyticsStarted = std::chrono::steady_clock::now();
            const auto writeSummary = writeSession->finishWithAnalytics(
                observedIsoYear * domain::kYearWeekMultiplier + observedIsoWeek,
                observedDate.toString(Qt::ISODate).toStdString());
            const auto ms = [](const std::chrono::steady_clock::duration duration) {
                return std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
            };
            qInfo().noquote() << "Import phases ms: files=" << files.files.size()
                              << "read=" << ms(readTime - mapTime) << "map=" << ms(mapTime)
                              << "source_values=" << ms(sourceValuesTime)
                              << "group=" << ms(groupTime)
                              << "resolve=" << ms(writeStarted - resolveStarted)
                              << "write=" << ms(eventsStarted - writeStarted)
                              << "events=" << ms(eventsFinished - eventsStarted)
                              << "analytics_commit="
                              << ms(std::chrono::steady_clock::now() - analyticsStarted);
            totalSummary.rowsWritten = writeSummary.rowsWritten;
            totalSummary.rowsInserted = writeSummary.rowsInserted;
            totalSummary.rowsUpdated = writeSummary.rowsUpdated;
            totalSummary.rowsVerified = writeSummary.rowsVerified;
            totalSummary.rowsUnchanged = writeSummary.rowsUnchanged;
            totalSummary.skippedRows += writeSummary.skippedRows;
            totalSummary.duplicateRows = writeSummary.duplicateRows;
            totalSummary.discardedRepeatRows = writeSummary.discardedRepeatRows;
            totalSummary.openAfterTerminalRows = writeSummary.openAfterTerminalRows;
            // The numbers go out before the count: a summary that counts has them all.
            if (progress != nullptr && progress->openAfterTerminalSsas != nullptr) {
                *progress->openAfterTerminalSsas = writeSummary.openAfterTerminalSsas;
            }
            importSummary.openAfterTerminalRows = writeSummary.openAfterTerminalRows;
            importSummary.openAfterTerminalExamples = writeSummary.openAfterTerminalExamples;
            importSummary.inserts = writeSummary.rowsInserted;
            importSummary.updates = writeSummary.rowsUpdated;
            importSummary.verified = writeSummary.rowsVerified;
            importSummary.unchangedRows = writeSummary.rowsUnchanged;
            importSummary.skippedRows = totalSummary.skippedRows;
            importSummary.duplicateRows = totalSummary.duplicateRows;
            importSummary.invalidNumberRows = totalSummary.invalidNumberRows;
            importSummary.invalidDescriptionRows = totalSummary.invalidDescriptionRows;
            importSummary.invalidDateRows = totalSummary.invalidDateRows;
            if (progress != nullptr) {
                const auto currentFile = progress->fileOffset + files.files.size();
                reportProgress(*progress, ports::WorkflowProgressStage::Committing,
                               ports::WorkflowProgressLevel::Information, currentFile,
                               progress->rescan ? kProgressRescanCommitting : kProgressOfWrittenRun,
                               progress->rescan
                                   ? "C\xC3\xB3pia de valida\xC3\xA7\xC3\xA3o atualizada"
                                   : "Transa\xC3\xA7\xC3\xA3o confirmada");
            }
        } catch (const std::system_error& error) {
            if (error.code() == std::make_error_code(std::errc::operation_canceled)) {
                return abortRun(canceled(operation));
            }
            return abortRun(failed(operation, files, totalSummary, 1, error.what()));
        } catch (const ports::OperationError& error) {
            return abortRun(failed(operation, files, totalSummary, 1, error.diagnostic()));
        } catch (const std::exception& error) {
            return abortRun(failed(operation, files, totalSummary, 1, error.what()));
        }

        const auto derivadas = synchronizeDerivadas(
            databasePath_, files, totalSummary.rowsInserted + totalSummary.rowsUpdated > 0,
            stopToken, execution.sqliteBusyWait);
        const bool derivadasSyncFailed = !derivadas.diagnostic.empty();
        // A cancel is no failure: the sheets were not applied and wait for the next run.
        const bool derivadasSyncCanceled = derivadasSyncFailed && stopToken.stop_requested();
        bool importFailed = importSummary.failed > 0;
        importSummary.accepted = pendingOutcomes.size();
        if (derivadasSyncFailed) {
            // Standard failure path (owner 2026-11-11): the import fails and the staged copy of
            // each sheet goes with the other unconsolidated copies.
            qWarning().noquote() << QString::fromStdString(derivadas.diagnostic);
            importFailed = importFailed || !derivadasSyncCanceled;
            for (const auto& file : files.files) {
                if (DerivadasSourceReader::isDerivadasSheetFile(file.originalFilename)) {
                    auto& fileResult = importSummary.files[file.summaryIndex];
                    if (derivadasSyncCanceled) {
                        fileResult.status = ports::ImportFileStatus::Canceled;
                        fileResult.reason.clear();
                    } else {
                        fileResult.status = ports::ImportFileStatus::Failed;
                        fileResult.reason = reasons::kOperationFailed;
                        ++importSummary.failed;
                    }
                    ++importSummary.preserved;
                    unconsolidatedStaging.files.push_back(file);
                }
            }
        } else {
            for (const auto& [index, counts] : derivadas.sheets) {
                auto& fileResult = importSummary.files[index];
                fileResult.status = derivadas.written ? ports::ImportFileStatus::Applied
                                                      : ports::ImportFileStatus::NoChanges;
                fileResult.reason.clear();
                fileResult.derivadas = counts;
                ++importSummary.accepted;
            }
            for (const auto& file : files.files) {
                auto& fileResult = importSummary.files[file.summaryIndex];
                if (!fileResult.derivadas) {
                    continue;
                }
                if (const auto error = stager_.retainOwnedSource(file); !error.empty()) {
                    fileResult.status = ports::ImportFileStatus::Failed;
                    fileResult.reason = reasons::kOperationFailed;
                    --importSummary.accepted;
                    ++importSummary.failed;
                    importFailed = true;
                    appendDiagnostic(perFileDiagnostic, error);
                }
            }
        }
        // Full rescan: a working copy whose derivadas graph failed is never published (the
        // Python import treats this failure as critical; said to be an owner decision of
        // 2026-11-01, with no written owner source for that date, audit G1/G2 2026-12-08; the
        // owner decided E3 on 2026-11-11: a failed derivadas sync follows the standard procedure,
        // Failed).
        if (replaceAll && derivadasSyncFailed) {
            return discardBeforeCommit(
                derivadasSyncCanceled
                    ? canceled(operation)
                    : failed(operation, files, totalSummary, 1, derivadas.diagnostic));
        }

        auto diagnostic = files.diagnostic;
        appendDiagnostic(diagnostic, perFileDiagnostic);
        appendDiagnostic(diagnostic, derivadas.diagnostic);
        // Rejected and ignored workbooks are never consolidated, so their staged copies would
        // otherwise stay behind in the corpus after a partially applied batch.
        if (!unconsolidatedStaging.files.empty()) {
            appendDiagnostic(diagnostic, stager_.discardOwnedArtifacts(unconsolidatedStaging));
        }
        const bool partialBatch = importSummary.rejected > 0;
        // The warning and the notices of the run, with or without the consolidation after it.
        const bool runWarning = files.warning || files.failedCopies > 0 ||
                                files.failedLegacyXls > 0 || totalSummary.invalidRows > 0 ||
                                totalSummary.discardedRepeatRows > 0 ||
                                totalSummary.openAfterTerminalRows > 0 || ignoredWorkbook ||
                                partialBatch || derivadasSyncFailed;
        const bool runNotices = totalSummary.duplicateRows > 0 || !reportedNewSamSectors.empty();
        if (!consolidateSources_) {
            importSummary.preserved = importSummary.files.size();
            const auto status = importFailed ? ports::WorkflowStatus::Failed
                                : totalSummary.rowsWritten > 0 || derivadas.written
                                    ? ports::WorkflowStatus::Succeeded
                                    : ports::WorkflowStatus::NoChanges;
            ports::WorkflowResult result{
                status, workflowMessage(operation, files, totalSummary, {0, batchRejectionError}),
                runWarning, std::move(diagnostic)};
            markNotices(result, runNotices);
            return withSummary(std::move(result), importSummary);
        }
        if (progress != nullptr) {
            const auto currentFile = progress->fileOffset + files.files.size();
            reportProgress(*progress, ports::WorkflowProgressStage::Consolidating,
                           ports::WorkflowProgressLevel::Information, currentFile,
                           progress->rescan ? kProgressConsolidating : kProgressOfWrittenRun,
                           "Consolidando arquivos processados");
        }
        const auto consolidation = consolidator_.consolidate(consolidationPlan, stopToken);
        appendDiagnostic(diagnostic, consolidation.error);
        const auto completedMoves = completedConsolidationMoves(consolidationPlan, consolidation);
        const auto journalFailures =
            completeJournal(writer_, completedMoves, execution.sqliteBusyWait, diagnostic);
        failedFiles += consolidation.failed + journalFailures;
        const auto consolidationState = consolidation.failed > 0 || journalFailures > 0
                                            ? std::string_view{"consolidation_failed"}
                                        : consolidation.canceled
                                            ? std::string_view{"consolidation_canceled"}
                                            : std::string_view{batchRejectionError};
        markConsolidatedOutcomes(pendingOutcomes, consolidation, importSummary);
        const bool postCommitInterrupted =
            consolidation.failed > 0 || consolidation.canceled || journalFailures > 0;
        const auto status =
            importFailed ? ports::WorkflowStatus::Failed
            : postCommitInterrupted || totalSummary.rowsWritten > 0 || derivadas.written
                ? ports::WorkflowStatus::Succeeded
                : ports::WorkflowStatus::NoChanges;
        ports::WorkflowResult result{
            status,
            workflowMessage(operation, files, totalSummary, {failedFiles, consolidationState}),
            postCommitInterrupted || runWarning, std::move(diagnostic)};
        markNotices(result, runNotices);
        return withSummary(std::move(result), importSummary);
    }

    void SpreadsheetImportWorkflowPort::reportWorkbookWarnings(
        const std::string& fileName, const std::size_t fileIndex, SsaImportBatch& batch,
        const ProgressContext* const progress,
        std::unordered_set<std::string>& reportedNewSamSectors) {
        // P96 log (owner 2026-11-25): the real total and at most 20 examples, "e mais N" for
        // the rest; a sheet of thousands of bad rows wrote them all in one log line.
        constexpr std::size_t kLoggedExamples = 20;
        const auto logWarnings = [&](const std::vector<std::string>& entries,
                                     const std::string_view kind,
                                     const std::size_t total) -> std::string {
            if (total == 0) {
                return {};
            }
            std::ostringstream message;
            message << "Importacao: " << total << ' ' << kind << " em " << fileName;
            const auto shown = (std::min)(entries.size(), kLoggedExamples);
            for (std::size_t index = 0; index < shown; ++index) {
                message << (index == 0 ? ": " : "; ") << entries[index];
            }
            if (shown != 0 && total > shown) {
                message << "; e mais " << total - shown;
            }
            auto text = message.str();
            qWarning().noquote() << QString::fromStdString(text);
            return text;
        };
        logWarnings(batch.skippedPayloadWarnings, "linha(s) descartada(s)",
                    batch.skippedPayloadWarnings.size());
        logWarnings(batch.invalidNumberWarnings, "linha(s) descartada(s)",
                    batch.invalidNumberWarnings.size());
        // Rows of a sheet without the column have no value to show but count too.
        logWarnings(batch.missingDateWarnings, "SSA(s) sem data_cadastro", batch.invalidDateRows);
        for (const auto& sector : batch.newSamSectors) {
            if (!reportedNewSamSectors.insert(sector).second) {
                continue;
            }
            const auto warning = "Setor novo fora do cadastro SAM: " + sector;
            qWarning().noquote() << QString::fromStdString(warning);
            if (progress != nullptr) {
                reportProgress(*progress, ports::WorkflowProgressStage::ProcessingFile,
                               ports::WorkflowProgressLevel::Warning,
                               progress->fileOffset + fileIndex + 1, kProgressOfCurrentFile,
                               warning, {}, fileName);
            }
        }
        std::vector<std::string> invalidFields;
        for (auto& [key, entries] : batch.invalidFieldWarnings) {
            std::ranges::move(entries, std::back_inserter(invalidFields));
        }
        logWarnings(invalidFields, "campo(s) invalido(s)", invalidFields.size());
        // P88 B: shown on screen too, since the count is lost from the visible columns.
        if (const auto warning =
                logWarnings(batch.invalidCountWarnings,
                            "contagem(ns) inv\xC3\xA1lida(s) gravada(s) vazia(s) (texto original "
                            "em valores_originais)",
                            batch.invalidCountWarnings.size());
            !warning.empty() && progress != nullptr) {
            reportProgress(*progress, ports::WorkflowProgressStage::ProcessingFile,
                           ports::WorkflowProgressLevel::Warning,
                           progress->fileOffset + fileIndex + 1, kProgressOfCurrentFile, warning,
                           {}, fileName);
        }
    }

    void SpreadsheetImportWorkflowPort::reportProgress(const ProgressContext& context,
                                                       const ports::WorkflowProgressStage stage,
                                                       const ports::WorkflowProgressLevel level,
                                                       const std::size_t currentFile,
                                                       const int percentage, std::string status,
                                                       std::string detail,
                                                       std::string fileName) noexcept {
        if (context.callback == nullptr || !*context.callback) {
            return;
        }
        // A negative percentage asks for the part of the current file (kProgressOfCurrentFile) or
        // of the run read and written up to it (kProgressOfWrittenRun).
        const auto filesWritten =
            percentage == kProgressOfWrittenRun ? currentFile : context.fileOffset;
        const auto resolvedPercentage =
            percentage >= kProgressNone ? percentage
            : context.totalFiles == 0
                ? kProgressNone
                : runProgressPercent(currentFile, static_cast<double>(filesWritten),
                                     context.totalFiles);
        try {
            (*context.callback)(
                {stage, level, currentFile, context.totalFiles,
                 (std::clamp)(resolvedPercentage, kProgressNone, kProgressCompleted),
                 std::move(fileName), std::move(status), std::move(detail)});
        } catch (const std::exception& error) {
            qWarning().noquote() << "Workflow progress callback failed:" << error.what();
        } catch (...) {
            qWarning() << "Workflow progress callback failed: unknown exception";
        }
    }

} // namespace ssa::infra::importing
