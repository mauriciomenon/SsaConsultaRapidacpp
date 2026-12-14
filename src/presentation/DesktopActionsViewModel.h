// DesktopActionsViewModel: groups the action view models QML uses (external commands, export,
// workflows, current week, SAM tabs and SAM reports) and connects their results to the status bar.
#pragma once

#include "application/SsaWorkflowService.h"
#include "ports/IExternalCommandPort.h"
#include "presentation/ActionStatusCoordinator.h"
#include "presentation/CommandViewModel.h"
#include "presentation/CurrentWeekViewModel.h"
#include "presentation/ExportViewModel.h"
#include "presentation/SamPageViewModel.h"
#include "presentation/SamReportsViewModel.h"
#include "presentation/StatusViewModel.h"
#include "presentation/UserPreferencesCoordinator.h"
#include "presentation/WorkflowCommandViewModel.h"

#include <QObject>

#include <memory>

namespace ssa::presentation {

    class DesktopActionsViewModel final : public QObject {
        Q_OBJECT
        Q_PROPERTY(CommandViewModel* commands READ commands CONSTANT)
        Q_PROPERTY(ExportViewModel* exports READ exports CONSTANT)
        Q_PROPERTY(WorkflowCommandViewModel* workflows READ workflows CONSTANT)
        Q_PROPERTY(CurrentWeekViewModel* currentWeek READ currentWeek CONSTANT)
        Q_PROPERTY(SamPageViewModel* samPage READ samPage CONSTANT)
        Q_PROPERTY(SamReportsViewModel* samReports READ samReports CONSTANT)

      public:
        // Without the SAM site or saved files port the SAM tabs are unavailable.
        DesktopActionsViewModel(std::shared_ptr<ports::IExternalCommandPort> commandPort,
                                std::shared_ptr<application::SsaWorkflowService> workflowService,
                                ExportViewModel::RequestFactory requestFactory,
                                StatusViewModel& status, UserPreferencesCoordinator& preferences,
                                QObject* parent = nullptr,
                                std::shared_ptr<const ports::ISamSitePort> samSite = nullptr,
                                std::shared_ptr<ports::ISamSavedFilesPort> samSavedFiles = nullptr,
                                std::shared_ptr<const ports::ITextFileWriter> textWriter = nullptr);

        [[nodiscard]] CommandViewModel* commands();
        [[nodiscard]] ExportViewModel* exports();
        [[nodiscard]] WorkflowCommandViewModel* workflows();
        [[nodiscard]] CurrentWeekViewModel* currentWeek();
        [[nodiscard]] SamPageViewModel* samPage();
        [[nodiscard]] SamReportsViewModel* samReports();

      private:
        CommandViewModel commands_;
        ExportViewModel exports_;
        WorkflowCommandViewModel workflows_;
        CurrentWeekViewModel currentWeek_;
        // Before samPage_: it copies the SAM site port that samPage_ then takes.
        SamReportsViewModel samReports_;
        SamPageViewModel samPage_;
        ActionStatusCoordinator statusCoordinator_;
    };

} // namespace ssa::presentation
