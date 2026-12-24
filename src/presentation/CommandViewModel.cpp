// Implementation of CommandViewModel: command checks on a worker, the command on the GUI thread
// and result publishing.
#include "presentation/CommandViewModel.h"

#include "presentation/AsyncOperationErrorLog.h"
#include "presentation/BackgroundTask.h"

#include <QCoreApplication>
#include <QDebug>
#include <QThread>

#include <exception>
#include <stdexcept>
#include <utility>

namespace ssa::presentation {
    namespace {
        QString statusName(const ports::ExternalCommandStatus status) {
            switch (status) {
            case ports::ExternalCommandStatus::Succeeded:
                return "succeeded";
            case ports::ExternalCommandStatus::NotImplemented:
                return "not_implemented";
            case ports::ExternalCommandStatus::Rejected:
                return "rejected";
            case ports::ExternalCommandStatus::Failed:
                return "failed";
            }
            // Throw in all builds: a new enum value must not silently fall through
            // (Q_ASSERT_X is compiled out in release).
            throw std::logic_error("unhandled ExternalCommandStatus");
        }

    } // namespace

    CommandViewModel::CommandViewModel(std::shared_ptr<ports::IExternalCommandPort> port,
                                       QObject* parent)
        : QObject(parent), port_(std::move(port)) {
        if (!port_) {
            throw std::invalid_argument("external command port is required");
        }
    }

    const QString& CommandViewModel::lastMessage() const {
        return lastMessage_;
    }

    bool CommandViewModel::lastSucceeded() const {
        return lastSucceeded_;
    }

    const QString& CommandViewModel::lastStatus() const {
        return lastStatus_;
    }

    bool CommandViewModel::running() const {
        return running_;
    }

    void CommandViewModel::openSamHome() {
        executeCommand({ports::ExternalCommandKind::OpenSamHome});
    }

    void CommandViewModel::openSsa(const QString& numeroSsa) {
        ports::ExternalCommand command;
        command.kind = ports::ExternalCommandKind::OpenSsa;
        command.parameters.emplace("ssa_number", numeroSsa.toStdString());
        executeCommand(command);
    }

    void CommandViewModel::openInputFolder() {
        executeCommand({ports::ExternalCommandKind::OpenInputFolder});
    }

    void CommandViewModel::openProcessedFolder() {
        executeCommand({ports::ExternalCommandKind::OpenProcessedFolder});
    }

    void CommandViewModel::openRedundantFolder() {
        executeCommand({ports::ExternalCommandKind::OpenRedundantFolder});
    }

    void CommandViewModel::openInstallationGuide() {
        executeCommand({ports::ExternalCommandKind::OpenInstallationGuide});
    }

    void CommandViewModel::openWebPage(const QUrl& url) {
        ports::ExternalCommand command;
        command.kind = ports::ExternalCommandKind::OpenWebPage;
        command.parameters.emplace("url", url.toString(QUrl::FullyEncoded).toStdString());
        executeCommand(command);
    }

    void CommandViewModel::openPath(const QString& path) {
        ports::ExternalCommand command;
        command.kind = ports::ExternalCommandKind::OpenPath;
        command.parameters.emplace("path", path.toStdString());
        executeCommand(command);
    }

    void CommandViewModel::applyResult(const ports::ExternalCommandResult& result) try {
        if (running_) {
            running_ = false;
            emit runningChanged();
        }
        if (!result.diagnostic.empty()) {
            qWarning().noquote() << "External command not done:"
                                 << QString::fromStdString(result.diagnostic);
        }
        setCommandState(statusName(result.status), QString::fromStdString(result.message),
                        result.ok());
    } catch (const std::exception& error) {
        qWarning() << "CommandViewModel::applyResult status" << static_cast<int>(result.status)
                   << error.what();
        setCommandState("failed", QStringLiteral("Falha interna no resultado do comando"), false);
    } catch (...) {
        qWarning() << "CommandViewModel::applyResult status" << static_cast<int>(result.status)
                   << "unknown error";
        setCommandState("failed", QStringLiteral("Falha interna no resultado do comando"), false);
    }

    void CommandViewModel::executeCommand(const ports::ExternalCommand& command) {
        if (running_) {
            return;
        }
        if (thread() != QThread::currentThread() || QCoreApplication::instance() == nullptr ||
            QCoreApplication::instance()->thread() != QThread::currentThread()) {
            qWarning() << "CommandViewModel executeCommand called outside GUI thread";
            return;
        }
        running_ = true;
        emit runningChanged();
        // The checks wait for the file system (a network folder that does not answer).
        runInBackground(
            *this, "External command check failed:",
            [port = port_, command] { return port->prepare(command); }, ports::PreparedCommand{},
            [this](const ports::PreparedCommand& open) { finishCommand(open); });
    }

    void CommandViewModel::finishCommand(const ports::PreparedCommand& open) {
        ports::ExternalCommandResult result{ports::ExternalCommandStatus::Failed,
                                            "N\xC3\xA3o foi poss\xC3\xADvel executar o comando",
                                            {}};
        // No function: the checks threw, and the exception is in the log already.
        if (open) {
            try {
                result = open();
            } catch (...) {
                logAsyncOperationError("External command failed:", std::current_exception());
            }
        }
        applyResult(result);
    }

    void CommandViewModel::setCommandState(QString status, QString message, const bool succeeded) {
        lastStatus_ = std::move(status);
        lastMessage_ = std::move(message);
        lastSucceeded_ = succeeded;
        emit lastResultChanged();
    }

} // namespace ssa::presentation
