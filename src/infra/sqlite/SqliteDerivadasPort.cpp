// Implementation of SqliteDerivadasPort: reading each source (legacy .xls through the
// converter), the sync under the write lock and the workflow results.

#include "infra/sqlite/SqliteDerivadasPort.h"

#include "infra/import/CancelableFileCopy.h"
#include "infra/import/DerivadasSourceReader.h"
#include "infra/import/ImportPathValidation.h"
#include "infra/import/LegacySpreadsheetConverter.h"
#include "infra/sqlite/SqliteConnection.h"
#include "infra/sqlite/SqliteDatabaseWriteLock.h"
#include "infra/sqlite/SqliteDerivadasSync.h"
#include "infra/sqlite/SqliteProgressHandler.h"
#include "qt/FilesystemPath.h"

#include <QTemporaryDir>

#include <sqlite3.h>

#include <algorithm>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace ssa::infra::sqlite {

    namespace {

        ports::WorkflowResult canceled() {
            return {ports::WorkflowStatus::Canceled, "sqlite orphan derivation check canceled"};
        }

        ports::WorkflowResult failed(std::string diagnostic) {
            return {ports::WorkflowStatus::Failed, "sqlite orphan derivation check failed", false,
                    std::move(diagnostic)};
        }

        ports::WorkflowResult importRejected(std::string message) {
            return {ports::WorkflowStatus::Rejected, std::move(message)};
        }

        ports::WorkflowResult importCanceled() {
            return {ports::WorkflowStatus::Canceled, "derivadas import canceled"};
        }

        ports::WorkflowResult importFailed(std::string diagnostic) {
            return {ports::WorkflowStatus::Failed, "derivadas import failed", false,
                    std::move(diagnostic)};
        }

        ports::WorkflowResult sourceFailure(const importing::DerivadasSourceResult& result) {
            switch (result.status) {
            case importing::DerivadasSourceStatus::Rejected:
                return {ports::WorkflowStatus::Rejected, result.message, false, result.diagnostic};
            case importing::DerivadasSourceStatus::Canceled:
                return importCanceled();
            case importing::DerivadasSourceStatus::Failed:
                return importFailed(result.diagnostic.empty() ? result.message : result.diagnostic);
            case importing::DerivadasSourceStatus::Succeeded:
                break;
            }
            return importFailed("invalid derivadas source result");
        }

        // One report row per sheet, as the regular import shows a derivadas sheet: the import
        // window had no summary and no file row for an import of derivadas sheets only.
        ports::ImportSummary derivadasSummary(
            const DerivadasSyncReport& report, const std::size_t activeDerivations,
            const std::vector<std::pair<std::string, ports::ImportDerivadasResult>>& files) {
            ports::ImportSummary summary;
            summary.discovered = files.size();
            summary.accepted = files.size();
            summary.activeDerivations = activeDerivations;
            for (const auto& [source, counts] : files) {
                summary.files.push_back({.source = source,
                                         .status = report.unchanged
                                                       ? ports::ImportFileStatus::NoChanges
                                                       : ports::ImportFileStatus::Applied,
                                         .derivadas = counts});
            }
            return summary;
        }

        ports::WorkflowResult importSucceeded(const DerivadasSyncReport& report,
                                              const std::size_t sourcesWithoutEdges) {
            std::string message = "derivadas import completed; " +
                                  std::to_string(report.sheetEdges) + " sheet relations; " +
                                  std::to_string(report.activeEdges) + " active relations";
            if (report.unchanged) {
                message = "derivadas import completed; derivation graph unchanged";
            }
            // A workbook without any relation row is accepted, but the operator must still
            // learn that it contributed nothing instead of reading a plain success.
            if (sourcesWithoutEdges > 0) {
                message += "; " + std::to_string(sourcesWithoutEdges) + " source";
                if (sourcesWithoutEdges != 1) {
                    message += 's';
                }
                message += " without derivation relations";
            }
            return {report.unchanged ? ports::WorkflowStatus::NoChanges
                                     : ports::WorkflowStatus::Succeeded,
                    std::move(message), sourcesWithoutEdges > 0};
        }

        // Copy names tried before giving up: name, name_2, ..., name_<this>.
        constexpr int kMaxKeptCopyNames = 100;
        constexpr std::string_view kOtherDerivadasFolder = "derivadas";
        constexpr std::string_view kReplacedReportsFolder = "substituidos";
        constexpr std::string_view kProcessedFolder = "processadas";

        bool sameBytes(const std::filesystem::path& left, const std::filesystem::path& right) {
            std::error_code error;
            if (std::filesystem::file_size(left, error) !=
                    std::filesystem::file_size(right, error) ||
                error) {
                return false;
            }
            std::ifstream leftStream(left, std::ios::binary);
            std::ifstream rightStream(right, std::ios::binary);
            return std::equal(std::istreambuf_iterator<char>(leftStream), {},
                              std::istreambuf_iterator<char>(rightStream), {});
        }

        // Where source goes in folder: a file there with the same bytes, else the first free name
        // of name, name_2, name_3, ...
        std::filesystem::path targetIn(const std::filesystem::path& source,
                                       const std::filesystem::path& folder) {
            const auto name = source.filename();
            std::error_code error;
            auto target = folder / name;
            int attempt = 1;
            while (std::filesystem::exists(target, error) && !sameBytes(source, target) &&
                   attempt < kMaxKeptCopyNames) {
                ++attempt;
                auto numbered = name.stem();
                numbered += "_" + std::to_string(attempt);
                numbered += name.extension();
                target = folder / numbered;
            }
            return target;
        }

        void appendFailure(std::string& failures, const std::string& failure) {
            if (!failure.empty()) {
                failures += (failures.empty() ? "" : "; ") + failure;
            }
        }

        struct KeptFiles {
            // Where each chosen file is kept (itself when it already was in place).
            std::vector<std::filesystem::path> paths;
            std::string failures;
        };

        // Owner 2026-12-17 (P191 (1): "estamos perdendo rastreabilidade"): each file of an import
        // of derivadas that is not in docs_entrada yet is kept there, as "Importar XLSX externo"
        // keeps its files. A relation report under its SAM name goes to docs_entrada itself, so the
        // rescans read it again like the reports already there; another name goes to
        // docs_entrada/derivadas, which the SSA rescan never lists (it reads docs_entrada only). A
        // file kept before (same name and bytes) is not copied again; another file of that name
        // gets _2, _3, ...
        KeptFiles keepInInputFolder(const std::vector<std::filesystem::path>& files,
                                    const std::filesystem::path& inputFolder) {
            KeptFiles kept;
            if (inputFolder.empty()) {
                return kept;
            }
            for (const auto& source : files) {
                const auto folder = importing::DerivadasSourceReader::isDerivadasSheetFile(
                                        qt::toUtf8(source.filename()))
                                        ? inputFolder
                                        : inputFolder / kOtherDerivadasFolder;
                std::error_code error;
                if (std::filesystem::equivalent(source.parent_path(), folder, error)) {
                    kept.paths.push_back(source);
                    continue;
                }
                std::filesystem::create_directories(folder, error);
                const auto target = targetIn(source, folder);
                if (!(std::filesystem::exists(target, error) && sameBytes(source, target))) {
                    // Whole or not at all: a rescan would read a file cut in the middle.
                    if (const auto copy = importing::copyFileAtomically({source, target});
                        !copy.ok()) {
                        appendFailure(kept.failures, "kept_copy_failed " +
                                                         qt::toUtf8(source.filename()) + ": " +
                                                         copy.diagnostic);
                        continue;
                    }
                }
                kept.paths.push_back(target);
            }
            return kept;
        }

        // The SAM relation reports a rescan reads (docs_entrada and docs_entrada/processadas), but
        // the files of keep and the files with their bytes.
        std::vector<std::filesystem::path>
        otherRelationReports(const std::filesystem::path& inputFolder,
                             const std::vector<std::filesystem::path>& keep) {
            std::vector<std::filesystem::path> reports;
            for (const auto& folder : {inputFolder, inputFolder / kProcessedFolder}) {
                std::error_code error;
                for (std::filesystem::directory_iterator entry(folder, error), end;
                     !error && entry != end; entry.increment(error)) {
                    const auto& path = entry->path();
                    std::error_code statusError;
                    if (!entry->is_regular_file(statusError) ||
                        !importing::DerivadasSourceReader::isDerivadasSheetFile(
                            qt::toUtf8(path.filename()))) {
                        continue;
                    }
                    const bool kept = std::ranges::any_of(keep, [&](const auto& keepPath) {
                        std::error_code same;
                        return std::filesystem::equivalent(keepPath, path, same) ||
                               sameBytes(keepPath, path);
                    });
                    if (!kept) {
                        reports.push_back(path);
                    }
                }
            }
            return reports;
        }

        // Owner 2026-12-18 ("Reimportar tudo" brought back what "Substituir relacoes" removed):
        // after a replacement the other relation reports go to docs_entrada/derivadas/substituidos,
        // which no rescan reads, so "Reimportar tudo" sees only the report that replaced them. A
        // report whose bytes are already there is removed instead of copied again.
        std::string retireRelationReports(const std::vector<std::filesystem::path>& reports,
                                          const std::filesystem::path& inputFolder) {
            const auto folder = inputFolder / kOtherDerivadasFolder / kReplacedReportsFolder;
            std::string failures;
            std::error_code error;
            std::filesystem::create_directories(folder, error);
            for (const auto& report : reports) {
                const auto target = targetIn(report, folder);
                error.clear();
                if (std::filesystem::exists(target, error) && sameBytes(report, target)) {
                    std::filesystem::remove(report, error);
                } else {
                    std::filesystem::rename(report, target, error);
                }
                if (error) {
                    appendFailure(failures, "replaced_report_move_failed " +
                                                qt::toUtf8(report.filename()) + ": " +
                                                error.message());
                }
            }
            return failures;
        }

        void reportProgress(const ports::ImportDerivationsRequest& request,
                            const ports::WorkflowProgressStage stage,
                            const ports::WorkflowProgressLevel level, const std::size_t currentFile,
                            const int percentage, std::string fileName, std::string status,
                            std::string detail = {}) {
            if (request.progress) {
                request.progress({stage, level, currentFile, request.files.size(), percentage,
                                  std::move(fileName), std::move(status), std::move(detail)});
            }
        }

    } // namespace

    SqliteDerivadasPort::SqliteDerivadasPort(
        std::filesystem::path databasePath,
        std::shared_ptr<importing::LegacySpreadsheetConverter> legacyConverter,
        std::filesystem::path inputFolder, SynchronizationSignals synchronization)
        : databasePath_(std::move(databasePath)), legacyConverter_(std::move(legacyConverter)),
          synchronization_(std::move(synchronization)), inputFolder_(std::move(inputFolder)) {}

    bool SqliteDerivadasPort::legacySpreadsheetConverterAvailable() const {
        return legacyConverter_ && legacyConverter_->available();
    }

    importing::DerivadasSourceResult SqliteDerivadasPort::readLegacySource(
        const std::filesystem::path& source, const importing::LegacySpreadsheetConverter& converter,
        const std::stop_token& stopToken, const TestCheckpoint& afterFirstParsingChunk) {
        QTemporaryDir temporaryDirectory;
        if (!temporaryDirectory.isValid()) {
            return {importing::DerivadasSourceStatus::Failed,
                    {},
                    "cannot create legacy XLS import directory"};
        }
        const auto temporaryRoot = qt::toFileSystemPath(temporaryDirectory.path());
        auto output = temporaryRoot / source.filename();
        output.replace_extension(".xlsx");
        const auto conversion = converter.convertToXlsx({source, output}, stopToken);
        if (conversion.status == importing::LegacySpreadsheetConversionStatus::Canceled) {
            return {importing::DerivadasSourceStatus::Canceled, {}, "derivadas import canceled"};
        }
        if (conversion.status == importing::LegacySpreadsheetConversionStatus::ToolUnavailable) {
            return {importing::DerivadasSourceStatus::Rejected,
                    {},
                    "Legacy XLS import requires LibreOffice",
                    conversion.diagnostic};
        }
        if (!conversion.ok() || !conversion.diagnostic.empty()) {
            return {importing::DerivadasSourceStatus::Failed,
                    {},
                    conversion.message.empty() ? "legacy XLS conversion failed"
                                               : conversion.message,
                    conversion.diagnostic};
        }
        auto result = importing::DerivadasSourceReader::read(conversion.outputPath, stopToken,
                                                             afterFirstParsingChunk);
        if (!temporaryDirectory.remove()) {
            if (!result.diagnostic.empty()) {
                result.diagnostic += "; ";
            }
            result.status = importing::DerivadasSourceStatus::Failed;
            result.message = "cannot clean legacy XLS import directory";
            result.diagnostic += "temporary XLS conversion output could not be removed";
        }
        return result;
    }

    importing::DerivadasSourceResult SqliteDerivadasPort::readSource(
        const std::filesystem::path& source, const importing::LegacySpreadsheetConverter& converter,
        const std::stop_token& stopToken, const TestCheckpoint& afterFirstParsingChunk) {
        return importing::lowercaseExtension(source) == ".xls"
                   ? readLegacySource(source, converter, stopToken, afterFirstParsingChunk)
                   : importing::DerivadasSourceReader::read(source, stopToken,
                                                            afterFirstParsingChunk);
    }

    ports::WorkflowResult
    SqliteDerivadasPort::importDerivations(const ports::ImportDerivationsRequest& request,
                                           const std::stop_token stopToken) {
        return importDerivations(request, stopToken, {});
    }

    ports::WorkflowResult
    SqliteDerivadasPort::importDerivations(const ports::ImportDerivationsRequest& request,
                                           const std::stop_token& stopToken,
                                           const TestCheckpoints& checkpoints) {
        try {
            if (request.files.empty()) {
                return importRejected("derivadas import requires at least one source");
            }
            // Owner 2026-12-18: a replacement must hold after "Reimportar tudo", which reads only
            // the SAM relation reports of docs_entrada, so only such a report can replace.
            if (request.mode != ports::DerivationsSheetMode::Add &&
                !std::ranges::all_of(request.files, [](const std::filesystem::path& file) {
                    return importing::DerivadasSourceReader::isDerivadasSheetFile(
                        qt::toUtf8(file.filename()));
                })) {
                return importRejected("derivadas replacement requires the SAM relation report "
                                      "(SSAs Derivadas e Relacionadas .xlsx)");
            }
            if (const auto validation = request.execution.validationError(); !validation.empty()) {
                return importRejected("invalid_import_execution_options " + validation);
            }
            if (!legacyConverter_) {
                return importFailed("legacy XLS converter is not configured");
            }

            DerivadasSyncInput input;
            std::vector<std::pair<std::string, ports::ImportDerivadasResult>> fileCounts;
            std::size_t sourcesWithoutEdges = 0;
            for (std::size_t index = 0; index < request.files.size(); ++index) {
                const auto& source = request.files[index];
                if (stopToken.stop_requested()) {
                    return importCanceled();
                }
                const auto currentFile = index + 1;
                const auto fileName = qt::toUtf8(source.filename());
                reportProgress(request, ports::WorkflowProgressStage::ProcessingFile,
                               ports::WorkflowProgressLevel::Information, currentFile,
                               static_cast<int>(currentFile * 50 / request.files.size()), fileName,
                               "Lendo planilha de derivadas");
                const auto sourceResult = readSource(source, *legacyConverter_, stopToken,
                                                     checkpoints.afterFirstParsingChunk);
                if (!sourceResult.ok()) {
                    return sourceFailure(sourceResult);
                }
                input.add(sourceResult, fileName);
                fileCounts.emplace_back(
                    fileName, ports::ImportDerivadasResult{sourceResult.edges.size(),
                                                           sourceResult.droppedEdges.size()});
                const bool sourceWithoutEdges = sourceResult.edges.empty();
                if (sourceWithoutEdges) {
                    ++sourcesWithoutEdges;
                }
                reportProgress(request, ports::WorkflowProgressStage::ProcessingFile,
                               sourceWithoutEdges ? ports::WorkflowProgressLevel::Warning
                                                  : ports::WorkflowProgressLevel::Information,
                               currentFile,
                               static_cast<int>(currentFile * 75 / request.files.size()), fileName,
                               sourceWithoutEdges ? "Planilha sem rela\xC3\xA7\xC3\xB5"
                                                    "es de derivada"
                                                  : "Planilha de derivadas lida",
                               std::to_string(sourceResult.edges.size()) + " rela\xC3\xA7\xC3\xB5"
                                                                           "es identificadas");
            }
            if (!input.unrecognizedFiles.empty()) {
                std::string files;
                for (const auto& file : input.unrecognizedFiles) {
                    files += (files.empty() ? "file=" : ",") + file;
                }
                return {ports::WorkflowStatus::Rejected,
                        "derivadas source schema was not recognized", false, std::move(files)};
            }
            if (stopToken.stop_requested()) {
                return importCanceled();
            }
            input.replaceSheetEdges = request.mode == ports::DerivationsSheetMode::Replace;
            if (request.mode == ports::DerivationsSheetMode::PreviewReplace) {
                return replacementPreview(request, input, stopToken);
            }

            const SqliteDatabaseWriteLock writeLock(databasePath_, kWriterLockWait, stopToken);
            if (!writeLock.acquired()) {
                // The wait may end by a cancel; otherwise the code the screen turns into "espere
                // terminar e tente de novo", as the import.
                return stopToken.stop_requested()
                           ? importCanceled()
                           : ports::WorkflowResult{ports::WorkflowStatus::Failed,
                                                   writeLock.failureMessage(), false,
                                                   writeLock.diagnosticWithHolder()};
            }
            SqliteConnection connection(databasePath_, SqliteOpenMode::ReadWrite);
            SqliteBusyHandler busy(connection.handle(), stopToken, request.execution.sqliteBusyWait,
                                   synchronization_.busyEntered.get());
            SqliteProgressHandler progress(connection.handle(), stopToken);
            reportProgress(request, ports::WorkflowProgressStage::Committing,
                           ports::WorkflowProgressLevel::Information, request.files.size(), 90, {},
                           "Atualizando derivadas");
            const auto report = synchronizeDerivadas(connection.handle(), input,
                                                     busy.cancellationObserved(), stopToken);
            auto result = importSucceeded(report, sourcesWithoutEdges);
            // The unchanged sync returns before counting; the stored matrix has the same count.
            std::size_t activeDerivations = report.activeEdges;
            if (report.unchanged) {
                SqliteStatement active(connection.handle(),
                                       "SELECT COUNT(*) FROM ssa_derivada_matrix WHERE active = 1");
                activeDerivations = active.step() ? static_cast<std::size_t>(active.columnInt64(0))
                                                  : std::size_t{0};
            }
            result.importSummary = derivadasSummary(report, activeDerivations, fileCounts);
            const auto kept = keepInInputFolder(request.files, inputFolder_);
            std::string failures = kept.failures;
            // Only with every replacing report kept: else "Reimportar tudo" would find none.
            if (request.mode == ports::DerivationsSheetMode::Replace && !inputFolder_.empty() &&
                kept.paths.size() == request.files.size()) {
                appendFailure(failures,
                              retireRelationReports(otherRelationReports(inputFolder_, kept.paths),
                                                    inputFolder_));
            }
            if (!failures.empty()) {
                result.warning = true;
                appendFailure(result.diagnostic, failures);
            }
            reportProgress(request, ports::WorkflowProgressStage::Completed,
                           result.warning ? ports::WorkflowProgressLevel::Warning
                                          : ports::WorkflowProgressLevel::Information,
                           request.files.size(), 100, {},
                           report.unchanged ? "Sem altera\xC3\xA7\xC3\xB5"
                                              "es nas derivadas"
                                            : "Derivadas atualizadas",
                           // An unchanged sync returns before counting, so it has no count.
                           report.unchanged
                               ? std::string{}
                               : std::to_string(report.activeEdges) + " deriva\xC3\xA7\xC3\xB5"
                                                                      "es ativas");
            return result;
        } catch (const std::exception& error) {
            return workflowResultForError(error, importCanceled(), importFailed);
        }
    }

    ports::WorkflowResult
    SqliteDerivadasPort::replacementPreview(const ports::ImportDerivationsRequest& request,
                                            const DerivadasSyncInput& input,
                                            const std::stop_token& stopToken) const {
        // Reads only: no write lock, and the connection refuses any write.
        SqliteConnection connection(databasePath_, SqliteOpenMode::QueryOnly);
        SqliteBusyHandler busy(connection.handle(), stopToken, request.execution.sqliteBusyWait,
                               synchronization_.busyEntered.get());
        SqliteProgressHandler progress(connection.handle(), stopToken);
        // One view of the database for its three reads, also while another window writes.
        SqliteReadTransaction transaction(connection.handle(), stopToken,
                                          busy.cancellationObserved());
        auto preview =
            previewSheetReplacement(connection.handle(), input, busy.cancellationObserved());
        ports::WorkflowResult result{ports::WorkflowStatus::NoChanges,
                                     "derivadas replacement preview; " +
                                         std::to_string(preview.removed.size()) +
                                         " relations would leave"};
        result.derivationsReplacement = ports::WorkflowResult::DerivationsReplacement{
            preview.kept, preview.added, std::move(preview.removed),
            inputFolder_.empty() ? 0U : otherRelationReports(inputFolder_, request.files).size(),
            std::move(preview.removedByType)};
        return result;
    }

    ports::WorkflowResult
    SqliteDerivadasPort::cleanOrphanDerivations(const std::stop_token stopToken) {
        // Owner decision 2026-11-11 (A1): derivada_de is a SAM column, so this only counts the
        // references to an SSA outside the database; the table link still opens it in SAM.
        try {
            SqliteConnection connection(databasePath_, SqliteOpenMode::ReadOnly);
            SqliteProgressHandler progress(connection.handle(), stopToken);
            SqliteStatement count(connection.handle(),
                                  "SELECT COUNT(*) FROM ssa_table\n"
                                  "WHERE TRIM(COALESCE(derivada_de, '')) <> ''\n"
                                  "  AND NOT EXISTS (\n"
                                  "      SELECT 1 FROM ssa_table AS parents\n"
                                  "      WHERE parents.numero_ssa = TRIM(ssa_table.derivada_de)\n"
                                  "  )");
            if (!count.step()) {
                return failed("orphan derivation count returned no row");
            }
            const auto orphans = count.columnInt64(0);
            ports::WorkflowResult result{
                ports::WorkflowStatus::NoChanges,
                "orphan derivation check completed; " + std::to_string(orphans) +
                    " records reference an SSA outside the database; database unchanged"};
            result.orphanReferences = orphans;
            return result;
        } catch (const std::exception& error) {
            return workflowResultForError(error, canceled(), failed);
        }
    }

} // namespace ssa::infra::sqlite
