// Table of the workflow options and their runners, the import execution options and the rescan
// progress written to stderr.
#include "SsaCliWorkflowRunner.h"

#include "SsaCliUsageError.h"

#include <QTime>

#include <algorithm>
#include <array>
#include <iostream>
#include <optional>
#include <string>

namespace {

    struct WorkflowCliCommand {
        const char* option;
        bool requiresDatabase;
        ssa::ports::WorkflowResult (*run)(const QCommandLineParser&,
                                          const ssa::application::SsaWorkflowService&);
    };

    struct WorkflowCommandSelection final {
        int selectedCommands{0};
        const WorkflowCliCommand* selectedCommand{nullptr};
    };

    ssa::ports::WorkflowResult rejectMultipleWorkflowCommands() {
        return {ssa::ports::WorkflowStatus::Rejected,
                "select only one workflow command per execution"};
    }

    ssa::ports::WorkflowResult rejectUnsupportedAction(const QString& action) {
        if (action.compare(QStringLiteral("backfill"), Qt::CaseInsensitive) == 0) {
            return {ssa::ports::WorkflowStatus::Rejected,
                    "--acao backfill is deprecated; use --clean-orphan-derivations"};
        }
        return {ssa::ports::WorkflowStatus::Rejected,
                "unsupported --acao value: " + action.toStdString()};
    }

    std::optional<ssa::ports::ImportExecutionOptions>
    importExecutionOptions(const QCommandLineParser& parser, std::string& error) {
        ssa::ports::ImportExecutionOptions options;
        const auto parse = [&parser, &error](const char* name, long long& value) {
            if (!parser.isSet(name)) {
                return true;
            }
            bool parsed = false;
            value = parser.value(name).toLongLong(&parsed);
            if (!parsed || value < 0) {
                error = "invalid import execution options: --" + std::string{name} +
                        " requires a nonnegative integer";
                return false;
            }
            return true;
        };
        auto rowsPerChunk = static_cast<long long>(options.rowsPerChunk);
        auto sqliteBusyWait = static_cast<long long>(options.sqliteBusyWait.count());
        if (!parse("import-chunk-rows", rowsPerChunk) ||
            !parse("sqlite-busy-wait-ms", sqliteBusyWait)) {
            return std::nullopt;
        }
        options.rowsPerChunk = static_cast<std::size_t>(rowsPerChunk);
        options.sqliteBusyWait =
            std::chrono::milliseconds{static_cast<std::chrono::milliseconds::rep>(sqliteBusyWait)};
        if (const auto validation = options.validationError(); !validation.empty()) {
            error = "invalid import execution options: " + validation;
            return std::nullopt;
        }
        return options;
    }

    // Owner 2026-11-24: a rescan of the whole input folder runs for an hour; stderr shows which
    // workbook it is on, as the app's progress bar does.
    void printRescanProgress(const ssa::ports::WorkflowProgress& progress) {
        using ssa::ports::WorkflowProgressLevel;
        // The final summary is the workflow result, which the CLI prints once at the end.
        if (progress.stage == ssa::ports::WorkflowProgressStage::Completed) {
            return;
        }
        const auto time = QTime::currentTime().toString(QStringLiteral("HH:mm:ss")).toStdString();
        if (progress.stage == ssa::ports::WorkflowProgressStage::ProcessingFile &&
            progress.level == WorkflowProgressLevel::Information) {
            std::cerr << time << " planilha " << progress.currentFile << " de "
                      << progress.totalFiles << ": " << progress.fileName << '\n';
            return;
        }
        const char* level = progress.level == WorkflowProgressLevel::Warning ? "aviso: "
                            : progress.level == WorkflowProgressLevel::Error ? "erro: "
                                                                             : "";
        std::cerr << time << ' ' << level << progress.status << '\n';
    }

    ssa::ports::WorkflowResult rescan(const QCommandLineParser& parser,
                                      const ssa::application::SsaWorkflowService& workflows,
                                      const ssa::ports::RescanMode mode) {
        std::string error;
        const auto execution = importExecutionOptions(parser, error);
        if (!execution) {
            throw ssa::app::cli::SsaCliUsageError(error);
        }
        return workflows.rescan({mode, *execution, printRescanProgress});
    }

    ssa::ports::WorkflowResult
    incrementalRescan(const QCommandLineParser& parser,
                      const ssa::application::SsaWorkflowService& workflows) {
        return rescan(parser, workflows, ssa::ports::RescanMode::Incremental);
    }

    ssa::ports::WorkflowResult fullRescan(const QCommandLineParser& parser,
                                          const ssa::application::SsaWorkflowService& workflows) {
        return rescan(parser, workflows, ssa::ports::RescanMode::Full);
    }

    // Python compatibility: --rescan is an alias for --force-rescan.
    constexpr std::array<WorkflowCliCommand, 7> kWorkflowCommands{{
        {"rescan", true, fullRescan},
        {"force-rescan", true, fullRescan},
        {"incremental-rescan", true, incrementalRescan},
        {"reset-db", true,
         [](const QCommandLineParser& parser,
            const ssa::application::SsaWorkflowService& workflows) {
             return parser.isSet("keep-history") ? workflows.resetDatabaseKeepingHistory()
                                                 : workflows.resetDatabase();
         }},
        {"clean-data", true,
         [](const QCommandLineParser&, const ssa::application::SsaWorkflowService& workflows) {
             return workflows.cleanData();
         }},
        {"vacuum-analyze", true,
         [](const QCommandLineParser&, const ssa::application::SsaWorkflowService& workflows) {
             return workflows.vacuumAnalyze();
         }},
        {"clean-orphan-derivations", true,
         [](const QCommandLineParser&, const ssa::application::SsaWorkflowService& workflows) {
             return workflows.cleanOrphanDerivations();
         }},
    }};

    bool isAcaoRequested(const QCommandLineParser& parser) {
        return parser.isSet("acao");
    }

    bool hasImportExecutionOptions(const QCommandLineParser& parser) {
        return parser.isSet("import-chunk-rows") || parser.isSet("sqlite-busy-wait-ms");
    }

    WorkflowCommandSelection selectedWorkflowCommand(const QCommandLineParser& parser) {
        WorkflowCommandSelection selection;
        for (const auto& command : kWorkflowCommands) {
            if (parser.isSet(command.option)) {
                ++selection.selectedCommands;
                selection.selectedCommand = &command;
            }
        }
        return selection;
    }

    ssa::ports::WorkflowResult
    validateWorkflowSelection(const QCommandLineParser& parser,
                              const WorkflowCommandSelection& selection) {
        const bool hasAcao = isAcaoRequested(parser);
        if (hasAcao) {
            return rejectUnsupportedAction(parser.value("acao"));
        }
        const bool hasRescan = parser.isSet("rescan") || parser.isSet("force-rescan") ||
                               parser.isSet("incremental-rescan");
        if (hasImportExecutionOptions(parser) && !hasRescan) {
            return {ssa::ports::WorkflowStatus::Rejected,
                    "import execution options require a rescan command"};
        }
        if (selection.selectedCommands > 1) {
            return rejectMultipleWorkflowCommands();
        }
        if (parser.isSet("keep-history") && !parser.isSet("reset-db")) {
            return {ssa::ports::WorkflowStatus::Rejected, "--keep-history requires --reset-db"};
        }
        if (selection.selectedCommand && (parser.isSet("export") || parser.isSet("details"))) {
            return {ssa::ports::WorkflowStatus::Rejected,
                    "workflow commands cannot be combined with --export or --details"};
        }
        // A browse option never narrows a workflow: "--clean-data --search STE" would clean
        // everything, so the ambiguous call is refused instead of silently ignoring --search.
        if (selection.selectedCommand &&
            std::ranges::any_of(std::array{"search", "columns", "page", "page-size", "sort", "asc",
                                           "desc", "include-sca-ses-ste"},
                                [&parser](const char* option) { return parser.isSet(option); })) {
            return {ssa::ports::WorkflowStatus::Rejected,
                    "workflow commands cannot be combined with browse options (--search, "
                    "--columns, --page, --page-size, --sort, --asc, --desc, "
                    "--include-sca-ses-ste)"};
        }
        if (!selection.selectedCommand) {
            return {ssa::ports::WorkflowStatus::Rejected, "no workflow command selected"};
        }
        return {ssa::ports::WorkflowStatus::Succeeded, "workflow command validated"};
    }

} // namespace

namespace ssa::app::cli {

    bool SsaCliWorkflowRunner::hasWorkflowCommand(const QCommandLineParser& parser) {
        return isAcaoRequested(parser) || hasImportExecutionOptions(parser) ||
               parser.isSet("keep-history") ||
               std::ranges::any_of(kWorkflowCommands, [&parser](const auto& command) {
                   return parser.isSet(command.option);
               });
    }

    bool SsaCliWorkflowRunner::requiresDatabase(const QCommandLineParser& parser) {
        const auto command = std::ranges::find_if(
            kWorkflowCommands, [&parser](const auto& item) { return parser.isSet(item.option); });
        if (command != kWorkflowCommands.end()) {
            return command->requiresDatabase;
        }
        return false;
    }

    ports::WorkflowResult
    SsaCliWorkflowRunner::validateWorkflowRequest(const QCommandLineParser& parser) {
        return validateWorkflowSelection(parser, selectedWorkflowCommand(parser));
    }

    ports::WorkflowResult
    SsaCliWorkflowRunner::runSelected(const QCommandLineParser& parser,
                                      const application::SsaWorkflowService& workflows) {
        const auto selection = selectedWorkflowCommand(parser);
        auto requestValidation = validateWorkflowSelection(parser, selection);
        if (!requestValidation.ok()) {
            return requestValidation;
        }
        const WorkflowCliCommand* selectedCommand = selection.selectedCommand;
        if (selectedCommand != nullptr) {
            return selectedCommand->run(parser, workflows);
        }
        return {ports::WorkflowStatus::Rejected, "no workflow command selected"};
    }

} // namespace ssa::app::cli
