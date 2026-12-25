// Implementation of ActionStatusCoordinator: status bar text for each action state and result.
#include "presentation/ActionStatusCoordinator.h"

namespace ssa::presentation {

    namespace {

        // UTF-8 literals, made a QString where they are shown (clazy: no non-POD statics).
        constexpr const char* kCommandRunningMessage = "Executando comando...";
        constexpr const char* kCommandSuccessMessage = "Comando conclu\xC3\xAD"
                                                       "do";
        constexpr const char* kCommandFailedMessage = "Falha ao executar comando";
        constexpr const char* kExportRunningMessage = "Exportando dados...";
        constexpr const char* kExportSuccessMessage = "Exporta\xC3\xA7\xC3\xA3o conclu\xC3\xAD"
                                                      "da";
        constexpr const char* kExportFailedMessage = "Falha ao exportar dados";
        constexpr const char* kPreferencesFailedMessage = "Falha ao salvar prefer\xC3\xAAncias";

        struct ActionStatusMessages {
            QString success;
            QString failure;
        };

        void clearAndSetError(StatusViewModel& status, const QString& message) {
            status.setError({});
            status.setMessage(message);
        }

        void reportRunning(StatusViewModel& status, const bool running, const QString& message) {
            if (running) {
                clearAndSetError(status, message);
            }
        }

        void reportResult(StatusViewModel& status, const bool succeeded, const QString& detail,
                          const ActionStatusMessages& messages, const bool warning = false) {
            if (succeeded) {
                status.setError({});
                status.setMessage(warning ? detail : messages.success);
            } else {
                status.setError(detail);
                status.setMessage(messages.failure);
            }
        }

    } // namespace

    ActionStatusCoordinator::ActionStatusCoordinator(
        CommandViewModel& commands, ExportViewModel& exports, WorkflowCommandViewModel& workflows,
        StatusViewModel& status, UserPreferencesCoordinator& preferences, QObject* parent)
        : QObject(parent), commands_(commands), exports_(exports), workflows_(workflows),
          status_(status), preferences_(preferences) {
        connect(&commands_, &CommandViewModel::runningChanged, this,
                &ActionStatusCoordinator::onCommandRunning);
        connect(&commands_, &CommandViewModel::lastResultChanged, this,
                &ActionStatusCoordinator::onCommandResult);
        connect(&exports_, &ExportViewModel::runningChanged, this,
                &ActionStatusCoordinator::onExportRunning);
        connect(&exports_, &ExportViewModel::lastResultChanged, this,
                &ActionStatusCoordinator::onExportResult);
        connect(&workflows_, &WorkflowCommandViewModel::stateChanged, this,
                &ActionStatusCoordinator::onWorkflowRunning);
        connect(&workflows_, &WorkflowCommandViewModel::lastResultChanged, this,
                &ActionStatusCoordinator::onWorkflowResult);
        connect(&preferences_, &UserPreferencesCoordinator::saveFailed, this,
                &ActionStatusCoordinator::onPreferenceSaveFailed);
    }

    void ActionStatusCoordinator::onCommandRunning() {
        reportRunning(status_, commands_.running(), kCommandRunningMessage);
    }

    void ActionStatusCoordinator::onCommandResult() {
        reportResult(status_, commands_.lastSucceeded(), commands_.lastMessage(),
                     {kCommandSuccessMessage, kCommandFailedMessage});
    }

    void ActionStatusCoordinator::onExportRunning() {
        reportRunning(exportStatus(), exports_.running(), kExportRunningMessage);
    }

    void ActionStatusCoordinator::onExportResult() {
        auto& status = exportStatus();
        if (exports_.lastStatus() == QStringLiteral("canceled")) {
            clearAndSetError(status, exports_.lastMessage());
            return;
        }
        reportResult(status, exports_.lastSucceeded(), exports_.lastMessage(),
                     {kExportSuccessMessage, kExportFailedMessage});
    }

    StatusViewModel& ActionStatusCoordinator::exportStatus() const {
        // A run asked on a search tab reports there; once that tab closed, on the default status,
        // where every export reported before 2026-12-03.
        auto* runStatus = exports_.runStatus();
        return runStatus != nullptr ? *runStatus : status_;
    }

    void ActionStatusCoordinator::onWorkflowRunning() {
        if (workflows_.canceling()) {
            status_.setError({});
            status_.setCanceling(workflows_.runningMessage());
            return;
        }
        reportRunning(status_, workflows_.running(), workflows_.runningMessage());
    }

    void ActionStatusCoordinator::onWorkflowResult() {
        if (workflows_.lastCanceled()) {
            clearAndSetError(status_, workflows_.lastMessage());
            return;
        }
        reportResult(status_, workflows_.lastSucceeded(), workflows_.lastMessage(),
                     {workflows_.successMessage(), workflows_.failureMessage()},
                     workflows_.lastWarning());
    }

    void ActionStatusCoordinator::onPreferenceSaveFailed(const QString& message) {
        status_.setError(message);
        status_.setMessage(kPreferencesFailedMessage);
    }

} // namespace ssa::presentation
