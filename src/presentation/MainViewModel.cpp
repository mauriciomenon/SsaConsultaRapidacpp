// Implementation of MainViewModel: view model wiring, activity state, Cancel All and shutdown.
#include "presentation/MainViewModel.h"

#include "domain/SsaTypes.h"
#include "presentation/BackgroundTask.h"

#include <QClipboard>
#include <QDebug>
#include <QGuiApplication>

#include <utility>

namespace ssa::presentation {

    namespace {
        // Level and source of a status failure in the recent log; a canceled export is no failure.
        // Literal views, not QString: a QString at namespace scope is a non-POD static (clazy).
        constexpr auto kLogErrorLevel = QLatin1StringView("Error");
        constexpr auto kLogStatusSource = QLatin1StringView("Status");
        constexpr auto kCanceledExportStatus = QLatin1StringView("canceled");
        constexpr auto kCancelingMessage = QLatin1StringView("Cancelando...");
        // Shutdown: how often the pending work is checked, and how long it may take before the
        // window offers to force the close.
        constexpr int kShutdownPollMs = 25;
        constexpr int kForceCloseOfferMs = 10'000;
    } // namespace

    MainViewModel::MainViewModel(
        std::shared_ptr<ports::ISsaBrowsePort> browsePort,
        std::shared_ptr<ports::IExternalCommandPort> commandPort,
        std::shared_ptr<ports::IUserPreferencesStore> preferencesStore,
        std::shared_ptr<ports::IFilterPresetStore> filterPresetStore,
        std::shared_ptr<application::SsaWorkflowService> workflowService,
        std::shared_ptr<ports::IDatabaseValidator> databaseValidator,
        std::shared_ptr<ports::IApplicationLauncher> applicationLauncher,
        std::shared_ptr<ports::IExecutadasReportPort> reportPort, QObject* parent,
        std::shared_ptr<const application::ActivityAnalyticsService> analyticsService,
        std::shared_ptr<ports::IDataSetupPort> dataSetupPort, QString defaultHomeRoot,
        const bool hasDatabase, std::shared_ptr<ports::IFrozenSearchPort> frozenSearchPort,
        std::shared_ptr<const ports::ISsaTimelinePort> timelinePort,
        std::shared_ptr<const ports::ISamSitePort> samSitePort,
        std::shared_ptr<ports::ISamSavedFilesPort> samSavedFilesPort,
        std::shared_ptr<const ports::IStageIndicatorPort> stageIndicatorPort,
        std::shared_ptr<const ports::ITextFileWriter> textFileWriter)
        : QObject(parent), browse_(std::move(browsePort), std::move(reportPort), this),
          columns_(this), ui_(this), preferences_(std::move(preferencesStore), this),
          databaseSwitch_(std::move(databaseValidator), applicationLauncher, this),
          dataSetup_(std::move(dataSetupPort), std::move(applicationLauncher),
                     std::move(defaultHomeRoot), this),
          logs_(this), timeline_(std::move(timelinePort), this),
          // tabs_ is built after actions_: the factory runs only when an export starts.
          actions_(
              std::move(commandPort), std::move(workflowService), [this] { return exportSource(); },
              *browse_.status(), preferences_, this, std::move(samSitePort),
              std::move(samSavedFilesPort), textFileWriter),
          // tabs_ is built later too: the table section asks for the tab on screen only when its
          // buttons are used.
          preferencesFlow_(browse_, ui_, columns_, *actions_.workflows(), preferences_,
                           std::move(filterPresetStore), filterPresetService_,
                           [this] {
                               return MainPreferenceFlowCoordinator::TableOnScreen{
                                   *tabs_.activeBrowse(), *tabs_.activeColumns()};
                           }),
          columnsFlow_(
              browse_, columns_,
              [preferencesFlow = &preferencesFlow_] { preferencesFlow->scheduleSavePreferences(); },
              [preferencesFlow = &preferencesFlow_](std::vector<std::string> visibleColumns,
                                                    std::map<std::string, int> columnWidths) {
                  preferencesFlow->saveAppliedColumnPreferences(std::move(visibleColumns),
                                                                std::move(columnWidths));
              }),
          selectionFlow_(*actions_.commands()),
          tabs_(browse_, columns_, columnsFlow_, std::move(frozenSearchPort), this),
          stageIndicators_(
              std::move(stageIndicatorPort), [this] { return browse_.displayedRequest(); }, this),
          hasDatabase_(hasDatabase) {
        // Owner 2026-12-04 (P148 o7, item 6.1): closeAll never waits on the GUI thread; the
        // shutdown drain that follows waits for a capture still running (tabs_.capturing()).
        connect(&databaseSwitch_, &DatabaseSwitchViewModel::replacementStarted, &tabs_,
                &SearchTabsViewModel::closeAll);
        connect(&dataSetup_, &DataSetupViewModel::replacementStarted, &tabs_,
                &SearchTabsViewModel::closeAll);
        // The replacement instance is running: this one ends through the normal shutdown drain,
        // which Main.qml finishes with an exit that no window can refuse (P49).
        connect(&databaseSwitch_, &DatabaseSwitchViewModel::replacementStarted, this,
                &MainViewModel::requestShutdown);
        connect(&dataSetup_, &DataSetupViewModel::replacementStarted, this,
                &MainViewModel::requestShutdown);
        connect(&tabs_, &SearchTabsViewModel::changed, this, &MainViewModel::activityStateChanged);
        connect(&timeline_, &SsaTimelineViewModel::runningChanged, this,
                &MainViewModel::handleActivityStateChanged);
        connect(&stageIndicators_, &StageIndicatorsViewModel::runningChanged, this,
                &MainViewModel::handleActivityStateChanged);
        // A new page of the live search counts again only when its filters changed.
        connect(&browse_, &BrowseViewModel::pageChanged, &stageIndicators_,
                &StageIndicatorsViewModel::refreshIfFiltersChanged);
        connect(actions_.samPage(), &SamPageViewModel::activeTransfersChanged, this,
                &MainViewModel::handleActivityStateChanged);
        if (analyticsService) {
            analytics_ = std::make_unique<ActivityAnalyticsViewModel>(
                std::move(analyticsService), this, std::move(textFileWriter));
            connect(analytics_.get(), &ActivityAnalyticsViewModel::activeOperationsChanged, this,
                    &MainViewModel::handleActivityStateChanged);
            connect(analytics_.get(), &ActivityAnalyticsViewModel::stateChanged, this,
                    &MainViewModel::handleActivityStateChanged);
            // The weekly stocks of the cards come from the history the preparation just wrote.
            connect(analytics_.get(), &ActivityAnalyticsViewModel::readyChanged, &stageIndicators_,
                    [this] {
                        if (analytics_->ready() && !shutdownInProgress_) {
                            stageIndicators_.refresh();
                        }
                    });
        }
        shutdownPoll_.setInterval(kShutdownPollMs);
        connect(&shutdownPoll_, &QTimer::timeout, this, &MainViewModel::checkShutdownReady);
        forceCloseTimer_.setSingleShot(true);
        forceCloseTimer_.setInterval(kForceCloseOfferMs);
        connect(&forceCloseTimer_, &QTimer::timeout, this, [this] {
            forceCloseAvailable_ = true;
            emit shutdownStateChanged();
        });
        connect(browse_.status(), &StatusViewModel::changed, this,
                &MainViewModel::handleActivityStateChanged);
        connect(browse_.status(), &StatusViewModel::changed, this, [this] {
            const auto error = browse_.status()->error();
            if (!error.isEmpty() && error != actions_.workflows()->lastMessage()) {
                logs_.append(kLogErrorLevel, kLogStatusSource, error);
            }
        });
        connect(actions_.workflows(), &WorkflowCommandViewModel::logEntryRequested, &logs_,
                &RecentLogModel::append);
        // P147 (e): an export of a search tab reports on the status of that tab, which the log
        // above does not watch; its failure enters the log as one of the live search does.
        connect(actions_.exports(), &ExportViewModel::lastResultChanged, this, [this] {
            const auto* exports = actions_.exports();
            const auto* runStatus = exports->runStatus();
            if (runStatus == nullptr || runStatus == browse_.status() || exports->lastSucceeded() ||
                exports->lastStatus() == kCanceledExportStatus) {
                return;
            }
            logs_.append(kLogErrorLevel, kLogStatusSource, exports->lastMessage());
        });
        connect(actions_.workflows(), &WorkflowCommandViewModel::stateChanged, this,
                &MainViewModel::handleActivityStateChanged);
        connect(actions_.exports(), &ExportViewModel::stateChanged, this,
                &MainViewModel::handleActivityStateChanged);
        connect(&databaseSwitch_, &DatabaseSwitchViewModel::stateChanged, this,
                &MainViewModel::handleActivityStateChanged);
        connect(&dataSetup_, &DataSetupViewModel::stateChanged, this,
                &MainViewModel::handleActivityStateChanged);
        connect(&preferences_, &UserPreferencesCoordinator::stateChanged, this,
                &MainViewModel::handleActivityStateChanged);
        connect(&preferences_, &UserPreferencesCoordinator::finalSaveFailedChanged, this,
                &MainViewModel::shutdownStateChanged);
        connect(&preferencesFlow_, &MainPreferenceFlowCoordinator::stateChanged, this,
                &MainViewModel::handleActivityStateChanged);
        connect(&browse_, &BrowseViewModel::backgroundActivityChanged, this, [this] {
            if (backgroundCanceling_ && !browse_.backgroundWorkRunning()) {
                backgroundCanceling_ = false;
            }
            handleActivityStateChanged();
        });
        connectPreferenceFlows();
        // GUI thread on purpose (Claude triage 2026-12-04, GUI-thread sweep item 3; no written
        // owner source, audit G1/G2 2026-12-08): the options are read once, before the first
        // frame, so the window opens with its theme, fonts and layout; from a worker it would open
        // with the defaults and then change.
        preferencesFlow_.applyStoredPreferences(preferences_.loadInitial());
        connectWorkflowRefresh();
    }

    MainViewModel::~MainViewModel() {
        tabs_.clear();
        shutdownPoll_.stop();
        forceCloseTimer_.stop();
        requestCancelAll();
        preferencesFlow_.shutdown();
        preferences_.shutdown();
        databaseSwitch_.shutdown();
        dataSetup_.shutdown();
    }

    void MainViewModel::connectPreferenceFlows() {
        connect(&browse_, &BrowseViewModel::preferencesSaveRequested, &preferencesFlow_,
                &MainPreferenceFlowCoordinator::requestSaveFromSignal);
        connect(&ui_, &UiSettingsViewModel::preferencesSaveRequested, &preferencesFlow_,
                &MainPreferenceFlowCoordinator::requestSaveFromSignal);
        // Owner 2026-12-09: "Salvar" of a theme writes it now; inside Preferencias the other
        // choices still wait for "Aplicar" (buildFinalPreferencesSnapshot keeps them out).
        connect(&ui_, &UiSettingsViewModel::userThemeSaved, &preferencesFlow_,
                &MainPreferenceFlowCoordinator::saveNowOrSchedule);
        connect(&ui_, &UiSettingsViewModel::userThemeReplaced, &preferencesFlow_,
                &MainPreferenceFlowCoordinator::followUserTheme);
        connect(actions_.workflows(), &WorkflowCommandViewModel::preferencesSaveRequested,
                &preferencesFlow_, &MainPreferenceFlowCoordinator::requestSaveFromSignal);
        connect(&preferencesFlow_, &MainPreferenceFlowCoordinator::statusMessageRequested,
                browse_.status(), &StatusViewModel::setMessage);
        connect(&preferencesFlow_, &MainPreferenceFlowCoordinator::statusErrorRequested,
                browse_.status(), &StatusViewModel::setError);
        connect(&preferencesFlow_, &MainPreferenceFlowCoordinator::statusErrorClearRequested,
                browse_.status(), [status = browse_.status()] { status->setError({}); });
    }

    ExportViewModel::ExportSource MainViewModel::exportSource() {
        // Owner 2026-12-03: the tab in front is exported. A search tab writes its own snapshot,
        // never the live database (a tab without an export port fails as not implemented), and
        // reports on its own status.
        auto* active = tabs_.activeBrowse();
        auto snapshotExport = tabs_.frozenActive()
                                  ? std::make_shared<application::SsaWorkflowService>(
                                        nullptr, tabs_.activeExportPort())
                                  : nullptr;
        return {active->displayedRequest(), std::move(snapshotExport), active->status()};
    }

    void MainViewModel::connectWorkflowRefresh() {
        connect(
            actions_.workflows(), &WorkflowCommandViewModel::lastResultChanged, &browse_, [this] {
                // Shutdown only drains work; it never starts a reload.
                if (shutdownInProgress_) {
                    pendingWorkflowRefresh_.reset();
                    return;
                }
                const auto* workflows = actions_.workflows();
                // Analytics snapshots can change without SSA rows changing.
                if (analytics_ && (workflows->lastSucceeded() || workflows->lastDataChanged())) {
                    analytics_->invalidateAfterImport();
                }
                // The same filters count other rows (and other weekly stocks) after an import.
                // Owner 2026-12-10: every data refresh asked for counts again, also one that
                // brought nothing new.
                stageIndicators_.refresh();
                if (!workflows->lastDataChanged()) {
                    // A newer result owns the status bar now: a reload still running for an
                    // earlier workflow must not bring that one back.
                    pendingWorkflowRefresh_.reset();
                    return;
                }
                if (workflows->lastSucceeded()) {
                    pendingWorkflowRefresh_ = WorkflowRefreshStatus{
                        {},
                        workflows->lastWarning() ? workflows->lastMessage()
                                                 : workflows->successMessage()};
                } else {
                    // A failed/canceled import that committed rows: keep the failure that
                    // ActionStatusCoordinator just published.
                    pendingWorkflowRefresh_ = WorkflowRefreshStatus{browse_.status()->error(),
                                                                    browse_.status()->message()};
                }
                browse_.invalidateDataSource();
                browse_.apply();
            });
        // Owner 2026-12-10: "Carregar dados" is a data refresh too; its page of the same filters
        // would count nothing (audit 2026-12-10). The page it brings counts, with its own filters.
        connect(&browse_, &BrowseViewModel::reloadRequested, &stageIndicators_,
                &StageIndicatorsViewModel::countNextPage);
        connect(&browse_, &BrowseViewModel::pageChanged, this, [this] {
            if (!pendingWorkflowRefresh_) {
                return;
            }
            const auto pending = *std::exchange(pendingWorkflowRefresh_, std::nullopt);
            // The reload started with a clear error, so an error now means the reload itself
            // failed (or was canceled): keep it visible.
            if (!browse_.status()->error().isEmpty()) {
                return;
            }
            browse_.status()->setError(pending.error);
            browse_.status()->setMessage(pending.message);
        });
    }

    BrowseViewModel* MainViewModel::browse() {
        return &browse_;
    }

    SearchTabsViewModel* MainViewModel::tabs() {
        return &tabs_;
    }

    DesktopActionsViewModel* MainViewModel::actions() {
        return &actions_;
    }

    ColumnSettingsModel* MainViewModel::columns() {
        return &columns_;
    }

    UiSettingsViewModel* MainViewModel::ui() {
        return &ui_;
    }

    DatabaseSwitchViewModel* MainViewModel::databaseSwitch() {
        return &databaseSwitch_;
    }

    DataSetupViewModel* MainViewModel::dataSetup() {
        return &dataSetup_;
    }

    bool MainViewModel::hasDatabase() const {
        return hasDatabase_;
    }

    QString MainViewModel::startupNotice() const {
        return preferences_.loadNotice();
    }

    ActivityAnalyticsViewModel* MainViewModel::analytics() {
        return analytics_.get();
    }

    RecentLogModel* MainViewModel::logs() {
        return &logs_;
    }

    SsaTimelineViewModel* MainViewModel::timeline() {
        return &timeline_;
    }

    StageIndicatorsViewModel* MainViewModel::stageIndicators() {
        return &stageIndicators_;
    }

    QObject* MainViewModel::columnFlow() {
        return &columnsFlow_;
    }

    QObject* MainViewModel::selectionFlow() {
        return &selectionFlow_;
    }

    QObject* MainViewModel::preferenceFlow() {
        return &preferencesFlow_;
    }

    bool MainViewModel::copyTextToClipboard(const QString& text) {
        if (text.isEmpty()) {
            return false;
        }
        auto* clipboard = QGuiApplication::clipboard();
        if (clipboard == nullptr) {
            return false;
        }
        clipboard->setText(text);
        browse_.status()->setMessage(QStringLiteral("Texto copiado"));
        return true;
    }

    bool MainViewModel::shutdownInProgress() const {
        return shutdownInProgress_;
    }

    bool MainViewModel::shutdownReady() const {
        return shutdownReady_;
    }

    bool MainViewModel::forceCloseAvailable() const {
        return forceCloseAvailable_;
    }

    bool MainViewModel::finalPreferencesSaveFailed() const {
        return preferences_.finalSaveFailed();
    }

    void MainViewModel::retryFinalPreferencesSave() {
        preferences_.retryFinalSave();
    }

    void MainViewModel::closeWithoutPreferences() {
        preferences_.closeWithoutFinalSave();
        checkShutdownReady();
    }

    bool MainViewModel::canCancelActivity() {
        if (shutdownInProgress_) {
            return false;
        }
        if (tabs_.frozenActive()) {
            return tabs_.activeBrowse()->backgroundWorkRunning();
        }
        const bool queryCancelable = browse_.status()->loading() && !browse_.status()->canceling();
        // The write of the options is not listed: canceling an import must not lose an option
        // just chosen (review 2026-12-24). It takes a moment, and closing the program ends it.
        return queryCancelable || (browse_.backgroundWorkRunning() && !backgroundCanceling_) ||
               actions_.workflows()->canCancel() || actions_.exports()->canCancel() ||
               databaseSwitch_.canCancel() || dataSetup_.canCancel() ||
               preferencesFlow_.canCancel() || (analytics_ && analytics_->canCancel());
    }

    bool MainViewModel::cancelingActivity() {
        if (tabs_.frozenActive()) {
            return tabs_.activeBrowse()->status()->loading() &&
                   tabs_.activeBrowse()->status()->canceling();
        }
        return backgroundCanceling_ || actions_.workflows()->canceling() ||
               actions_.exports()->canceling() || databaseSwitch_.canceling() ||
               dataSetup_.canceling() || preferences_.canceling() || preferencesFlow_.canceling() ||
               (analytics_ && analytics_->canceling()) ||
               (browse_.status()->loading() && browse_.status()->canceling());
    }

    void MainViewModel::requestCancelAll() {
        if (tabs_.frozenActive() && !shutdownInProgress_) {
            tabs_.activeBrowse()->cancelBackgroundWork();
            emit activityStateChanged();
            return;
        }
        const bool hadActivity = hasCancelableOperations();
        backgroundCanceling_ = backgroundCanceling_ || browse_.backgroundWorkRunning();
        browse_.cancelBackgroundWork();
        actions_.workflows()->cancel();
        actions_.exports()->cancel();
        databaseSwitch_.cancel();
        dataSetup_.cancel();
        if (analytics_) {
            analytics_->cancel();
        }
        preferencesFlow_.cancel();
        timeline_.cancel();
        stageIndicators_.cancel();
        if (hadActivity) {
            browse_.status()->setCanceling(kCancelingMessage);
        }
        emit activityStateChanged();
    }

    void MainViewModel::requestShutdown() {
        if (shutdownInProgress_) {
            return;
        }
        shutdownInProgress_ = true;
        tabs_.closeAll();
        emit shutdownStateChanged();
        std::optional<ports::UserPreferencesSnapshot> finalSnapshot;
        try {
            finalSnapshot.emplace(preferencesFlow_.buildFinalPreferencesSnapshot());
        } catch (const std::exception& exception) {
            qWarning() << "Failed to build final preferences snapshot:" << exception.what();
        } catch (...) {
            qWarning() << "Failed to build final preferences snapshot: unknown error";
        }
        // Closing can wait (a SAM download, the options file): the timer would start a refresh
        // meanwhile, which the cancel below does not reach.
        actions_.workflows()->stopAutomaticSamRefresh();
        requestCancelAll();
        if (analytics_) {
            analytics_->shutdown();
        }
        // External audit 2026-11-30 (lot 3 ordered by the owner); Claude choice from the audit,
        // not asked to the owner: closing waits for a SAM download or PDF still writing, so its
        // file is not cut, and says that is what it waits for.
        if (actions_.samPage()->activeTransfers() > 0) {
            browse_.status()->setMessage(
                QStringLiteral("Fechando quando o download ou o PDF do SAM terminar"));
        }
        preferencesFlow_.shutdown();
        preferences_.beginShutdown(std::move(finalSnapshot));
        checkShutdownReady();
        if (!shutdownReady_) {
            shutdownPoll_.start();
            forceCloseTimer_.start();
        }
    }

    void MainViewModel::requestForcedShutdown() {
        if (!shutdownInProgress_ || !forceCloseAvailable_) {
            return;
        }
        requestCancelAll();
        preferences_.cancel();
        emit forcedShutdownRequested();
    }

    bool MainViewModel::hasCancelableOperations() {
        return actions_.workflows()->running() || actions_.exports()->running() ||
               databaseSwitch_.running() || dataSetup_.running() || preferencesFlow_.running() ||
               browse_.backgroundWorkRunning() || timeline_.running() ||
               stageIndicators_.running() || (analytics_ && analytics_->hasActiveOperations());
    }

    bool MainViewModel::hasActiveOperations() {
        // Real work owners only: the status loading flag is presentation state (P49). A SAM
        // download or PDF print still writing keeps the program open, so its file is not cut.
        return hasCancelableOperations() || tabs_.capturing() || actions_.commands()->running() ||
               preferences_.running() || actions_.samPage()->activeTransfers() > 0;
    }

    void MainViewModel::handleActivityStateChanged() {
        if (!hasActiveOperations() && !cancelingActivity() && browse_.status()->canceling()) {
            browse_.status()->setMessage(QStringLiteral("Opera\u00E7\u00E3o cancelada"));
            if (!browse_.status()->error().isEmpty()) {
                browse_.status()->setError({});
            }
            return;
        }
        emit activityStateChanged();
    }

    void MainViewModel::checkShutdownReady() {
        // Owner 2026-12-04 (GUI-thread sweep item 7): writes with nothing to cancel still hold
        // the exit, so no file is cut (snapshot release, options copy/read, exports). Kept out
        // of hasActiveOperations, which also settles the "Cancelando..." message.
        const bool writing =
            tabs_.releasing() || preferences_.fileTaskRunning() || backgroundTasksRunning() > 0;
        // P151 (26): a failed final save of the options waits for the user's answer.
        if (!shutdownInProgress_ || shutdownReady_ || hasActiveOperations() || writing ||
            preferences_.finalSaveFailed()) {
            return;
        }
        shutdownPoll_.stop();
        forceCloseTimer_.stop();
        shutdownReady_ = true;
        emit shutdownStateChanged();
    }

} // namespace ssa::presentation
