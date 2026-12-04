// Creates the SQLite, import, export, preferences and platform adapters and wires them into the
// application services behind the main view model.
#include "DesktopMainViewModelFactory.h"

#include "application/ActivityAnalyticsService.h"
#include "application/SsaBrowseService.h"
#include "application/SsaWorkflowService.h"
#include "diagnostics/StartupTrace.h"
#include "domain/ColumnCatalog.h"
#include "domain/SsaTypes.h"
#include "infra/export/CsvExportPort.h"
#include "infra/import/DataSetupPort.h"
#include "infra/import/LegacySpreadsheetConverter.h"
#include "infra/import/SpreadsheetImportWorkflowPort.h"
#include "infra/preferences/JsonFilterPresetStore.h"
#include "infra/preferences/JsonLinesSamSavedFilesStore.h"
#include "infra/preferences/JsonUserPreferencesStore.h"
#include "infra/sqlite/SqliteActivityAnalyticsInitializer.h"
#include "infra/sqlite/SqliteDatabaseValidator.h"
#include "infra/sqlite/SqliteDerivadasPort.h"
#include "infra/sqlite/SqliteFrozenSearchPort.h"
#include "infra/sqlite/SqliteMaintenancePort.h"
#include "infra/sqlite/SqliteSsaAnalyticsPort.h"
#include "infra/sqlite/SqliteSsaRepository.h"
#include "infra/sqlite/SqliteSsaTimelinePort.h"
#include "infra/sqlite/SqliteStageIndicatorPort.h"
#include "platform/DesktopApplicationLauncher.h"
#include "platform/DesktopExternalCommandPort.h"
#include "platform/ExclusiveFilePublisher.h"
#include "platform/SamSite.h"
#include "platform/ScrapReportSamRefreshPort.h"
#include "platform/SupervisedProcessRunner.h"
#include "qt/FilesystemPath.h"
#include "query/SsaQueryService.h"

#include <QCoreApplication>
#include <QDate>
#include <QDebug>
#include <QStandardPaths>
#include <QUrl>

#include <exception>
#include <filesystem>
#include <memory>
#include <vector>

namespace ssa::app::desktop {

    namespace {

        std::filesystem::path databasePath(const ssa::platform::StartupOptions& options) {
            return ssa::qt::toFileSystemPath(options.databasePath);
        }

        std::vector<ssa::domain::ColumnDef> importColumns() {
            return ssa::domain::ColumnCatalog::schemaColumns();
        }

        std::shared_ptr<ssa::ports::ISsaRepository>
        createRepository(const ssa::platform::StartupOptions& options) {
            return std::make_shared<ssa::infra::sqlite::SqliteSsaRepository>(databasePath(options));
        }

        std::shared_ptr<const ssa::application::ActivityAnalyticsService>
        createAnalyticsService(const ssa::platform::StartupOptions& options) {
            const auto dbPath = databasePath(options);
            const auto observedDate = QDate::currentDate();
            int observedIsoYear = 0;
            const int observedIsoWeek = observedDate.weekNumber(&observedIsoYear);
            static_cast<void>(ssa::infra::sqlite::SqliteActivityAnalyticsInitializer::initialize(
                dbPath, observedIsoYear * ssa::domain::kYearWeekMultiplier + observedIsoWeek,
                observedDate.toString(Qt::ISODate).toStdString()));
            const auto analyticsPort =
                std::make_shared<ssa::infra::sqlite::SqliteSsaAnalyticsPort>(dbPath);
            return std::make_shared<ssa::application::ActivityAnalyticsService>(analyticsPort,
                                                                                analyticsPort);
        }

        std::shared_ptr<ssa::application::SsaWorkflowService>
        createWorkflowService(const ssa::platform::StartupOptions& options,
                              const ssa::platform::AppPaths& paths,
                              const std::shared_ptr<ssa::ports::ISsaRepository>& repository) {
            const auto exportPort =
                std::make_shared<ssa::infra::exporting::CsvExportPort>(repository);
            const auto importPort =
                std::make_shared<ssa::infra::importing::SpreadsheetImportWorkflowPort>(
                    paths.inputFolderPath(), databasePath(options), importColumns());
            const auto maintenancePort =
                std::make_shared<ssa::infra::sqlite::SqliteMaintenancePort>(databasePath(options));
            const auto processRunner = std::make_shared<ssa::platform::SupervisedProcessRunner>();
            const auto legacyConverter =
                std::make_shared<ssa::infra::importing::LegacySpreadsheetConverter>(
                    std::filesystem::path{}, processRunner);
            const auto derivadasPort = std::make_shared<ssa::infra::sqlite::SqliteDerivadasPort>(
                databasePath(options), legacyConverter);
            const auto samRefreshPort =
                std::make_shared<ssa::platform::ScrapReportSamRefreshPort>();
            return std::make_shared<ssa::application::SsaWorkflowService>(
                importPort, exportPort, maintenancePort, derivadasPort, samRefreshPort, importPort);
        }

        std::shared_ptr<ssa::platform::DesktopExternalCommandPort>
        createCommandPort(const ssa::platform::StartupOptions& options,
                          const ssa::platform::AppPaths& paths) {
            ssa::platform::LocalOpenPaths commandPaths;
            commandPaths.inputFolder = paths.inputFolderPath();
            commandPaths.processedFolder = paths.processedFolderPath();
            commandPaths.redundantFolder = paths.redundantFolderPath();
            commandPaths.installationGuide = paths.installationGuidePath(
                ssa::qt::toFileSystemPath(QCoreApplication::applicationDirPath()));
            // The guide folder holds documents only, so opening it never reaches an executable.
            // The downloads folder is where the SAM tabs save (the web profile's default download
            // path); OpenPathPolicy refuses the programs and scripts in it.
            return std::make_shared<ssa::platform::DesktopExternalCommandPort>(
                QUrl{options.samBaseUrl}, commandPaths,
                std::vector<std::filesystem::path>{
                    paths.projectRootPath(), commandPaths.installationGuide.parent_path(),
                    ssa::qt::toFileSystemPath(
                        QStandardPaths::writableLocation(QStandardPaths::DownloadLocation))});
        }

    } // namespace

    std::unique_ptr<ssa::presentation::MainViewModel>
    DesktopMainViewModelFactory::create(const ssa::platform::StartupOptions& options,
                                        const ssa::platform::AppPaths& paths) {
        const auto repository = createRepository(options);
        const auto queryService = std::make_shared<ssa::query::SsaQueryService>(repository);
        const auto browseService =
            std::make_shared<ssa::application::SsaBrowseService>(queryService);
        const auto workflows = createWorkflowService(options, paths, repository);
        const auto commands = createCommandPort(options, paths);
        const auto preferences =
            std::make_shared<ssa::infra::preferences::JsonUserPreferencesStore>(
                ssa::qt::toFileSystemPath(paths.preferencesFile()));
        const auto filterPresets =
            std::make_shared<ssa::infra::preferences::JsonFilterPresetStore>();
        const auto databaseValidator =
            std::make_shared<ssa::infra::sqlite::SqliteDatabaseValidator>();
        const auto applicationLauncher =
            std::make_shared<ssa::platform::DesktopApplicationLauncher>(options);
        const auto dataSetupPort = std::make_shared<ssa::infra::importing::DataSetupPort>(
            ssa::platform::publishFileExclusively);
        // An empty file (a failed first write) or one that is not SQLite is no database, so the
        // setup opens instead of a window that fails on every query (P96 item 3).
        // GUI thread on purpose (GUI-thread audit item 4, 2026-12-04): one metadata query and a
        // 16-byte read, before any window exists, decide which window opens.
        const bool hasDatabase = std::filesystem::is_regular_file(databasePath(options)) &&
                                 ssa::infra::importing::hasSqliteHeader(databasePath(options));
        std::shared_ptr<const ssa::application::ActivityAnalyticsService> analyticsService;
        ssa::diagnostics::traceStartupEvent("analytics_start", "thread=gui");
        try {
            analyticsService = createAnalyticsService(options);
            ssa::diagnostics::traceStartupEvent("analytics_end", "thread=gui outcome=success");
        } catch (const std::exception& exception) {
            ssa::diagnostics::traceStartupEvent("analytics_end", "thread=gui outcome=unavailable");
            qWarning() << "Activity analytics unavailable:" << exception.what();
        } catch (...) {
            ssa::diagnostics::traceStartupEvent("analytics_end", "thread=gui outcome=unavailable");
            qWarning() << "Activity analytics unavailable: unknown initialization error";
        }
        // A work folder that cannot be created (read-only --project-root) only disables frozen
        // tabs; SearchTabsViewModel treats a null port as "freezing unavailable".
        std::shared_ptr<ssa::infra::sqlite::SqliteFrozenSearchPort> frozenSearchPort;
        try {
            frozenSearchPort = std::make_shared<ssa::infra::sqlite::SqliteFrozenSearchPort>(
                databasePath(options), browseService, paths.projectRootPath() / "tmp");
        } catch (const std::exception& exception) {
            qWarning() << "Frozen search tabs unavailable:" << exception.what();
        }

        // P126: the SAM tabs exist only in builds with Qt WebEngine; without these ports the SAM
        // menu keeps only the browser items.
        std::shared_ptr<const ssa::ports::ISamSitePort> samSite;
        std::shared_ptr<ssa::ports::ISamSavedFilesPort> samSavedFiles;
#ifdef SSA_SAM_PAGE
        samSite = std::make_shared<const ssa::platform::SamSite>(QUrl{options.samBaseUrl});
        samSavedFiles = std::make_shared<ssa::infra::preferences::JsonLinesSamSavedFilesStore>(
            paths.configDirectoryPath() / "sam_saved_files.jsonl");
#endif

        auto viewModel = std::make_unique<ssa::presentation::MainViewModel>(
            browseService, commands, preferences, filterPresets, workflows, databaseValidator,
            applicationLauncher, queryService, nullptr, analyticsService, dataSetupPort,
            ssa::platform::StartupOptions::defaultUserDataRoot(), hasDatabase,
            std::move(frozenSearchPort),
            std::make_shared<ssa::infra::sqlite::SqliteSsaTimelinePort>(databasePath(options)),
            std::move(samSite), std::move(samSavedFiles),
            // No database, no count: the cards say "Indicadores indisponiveis".
            hasDatabase ? std::make_shared<ssa::infra::sqlite::SqliteStageIndicatorPort>(
                              databasePath(options))
                        : nullptr);
        viewModel->databaseSwitch()->setCurrentDatabase(databasePath(options));
        return viewModel;
    }

} // namespace ssa::app::desktop
