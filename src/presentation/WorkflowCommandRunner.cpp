// Implementation of WorkflowCommandRunner: worker run, progress forwarding and state transitions.
#include "presentation/WorkflowCommandRunner.h"

#include "presentation/AsyncOperationErrorLog.h"
#include "presentation/BackgroundTask.h"

#include "ports/OperationError.h"
#include "qt/FilesystemPath.h"

#include <QDebug>
#include <QPromise>
#include <QThreadPool>
#include <QtConcurrentRun>

#include <filesystem>
#include <stdexcept>
#include <utility>

namespace ssa::presentation {
    namespace {
        // The chosen files of an import, as the workflow requests take them.
        std::vector<std::filesystem::path> filePaths(const std::vector<QString>& files) {
            std::vector<std::filesystem::path> paths;
            paths.reserve(files.size());
            for (const auto& path : files) {
                paths.emplace_back(qt::toFileSystemPath(path));
            }
            return paths;
        }
    } // namespace

    WorkflowCommandRunner::WorkflowCommandRunner(
        std::shared_ptr<application::SsaWorkflowService> workflows, QObject* parent)
        : QObject(parent), workflows_(std::move(workflows)) {
        connect(&watcher_, &QFutureWatcher<int>::resultReadyAt, this,
                &WorkflowCommandRunner::forwardProgress);
        connect(&watcher_, &QFutureWatcher<int>::finished, this, &WorkflowCommandRunner::finish);
    }

    WorkflowCommandRunner::~WorkflowCommandRunner() {
        shutdown();
    }

    void WorkflowCommandRunner::shutdown() {
        if (shuttingDown_) {
            return;
        }
        shuttingDown_ = true;
        if (running()) {
            setState(State::Canceling);
        }
        stopSource_.request_stop();
    }

    WorkflowCommandRunner::State WorkflowCommandRunner::state() const {
        return state_;
    }

    bool WorkflowCommandRunner::running() const {
        return state_ != State::Idle;
    }

    bool WorkflowCommandRunner::canceling() const {
        return state_ == State::Canceling;
    }

    bool WorkflowCommandRunner::canCancel() const {
        return state_ == State::Running;
    }

    void WorkflowCommandRunner::checkLegacySpreadsheetConverter(
        std::function<void(std::optional<bool>)> done) {
        runInBackground(
            *this, "Legacy spreadsheet converter check failed:",
            [workflows = workflows_]() -> std::optional<bool> {
                return workflows && workflows->legacySpreadsheetConverterAvailable();
            },
            std::optional<bool>{}, std::move(done));
    }

    void WorkflowCommandRunner::importExternalFiles(const std::vector<QString>& files,
                                                    ports::ImportExecutionOptions execution) {
        if (running() || shuttingDown_) {
            return;
        }
        if (!workflows_) {
            emit this->finished({ports::WorkflowStatus::Failed,
                                 "import_external_files workflow is not configured"});
            return;
        }

        ports::ImportExternalFilesRequest request;
        request.execution = execution;
        request.files = filePaths(files);
        auto workflows = workflows_;
        start([workflows = std::move(workflows), request = std::move(request)](
                  const std::stop_token& stopToken,
                  const ports::WorkflowProgressCallback& progress) mutable {
            request.progress = progress;
            return workflows->importExternalFiles(request, stopToken);
        });
    }

    void WorkflowCommandRunner::importDerivations(const std::vector<QString>& files,
                                                  ports::ImportExecutionOptions execution,
                                                  const ports::DerivationsSheetMode mode) {
        if (running() || shuttingDown_) {
            return;
        }
        if (!workflows_) {
            emit this->finished(
                {ports::WorkflowStatus::Failed, "derivadas import workflow is not configured"});
            return;
        }

        ports::ImportDerivationsRequest request;
        request.execution = execution;
        request.mode = mode;
        request.files = filePaths(files);
        auto workflows = workflows_;
        start([workflows = std::move(workflows), request = std::move(request)](
                  const std::stop_token& stopToken,
                  const ports::WorkflowProgressCallback& progress) mutable {
            request.progress = progress;
            return workflows->importDerivations(request, stopToken);
        });
    }

    void WorkflowCommandRunner::rescan(const ports::RescanMode mode,
                                       ports::ImportExecutionOptions execution) {
        if (running() || shuttingDown_) {
            return;
        }
        if (!workflows_) {
            emit this->finished(
                {ports::WorkflowStatus::Failed, "rescan workflow is not configured"});
            return;
        }

        ports::RescanRequest request;
        request.mode = mode;
        request.execution = execution;

        auto workflows = workflows_;
        start([workflows = std::move(workflows), request = std::move(request)](
                  const std::stop_token& stopToken,
                  const ports::WorkflowProgressCallback& progress) mutable {
            request.progress = progress;
            return workflows->rescan(request, stopToken);
        });
    }

    void WorkflowCommandRunner::refreshSam(ports::SamRefreshRequest request) {
        if (running() || shuttingDown_) {
            return;
        }
        if (!workflows_) {
            emit this->finished(
                {ports::WorkflowStatus::Failed, "SAM refresh workflow is not configured"});
            return;
        }

        auto workflows = workflows_;
        start([workflows = std::move(workflows), request = std::move(request)](
                  const std::stop_token& stopToken, const ports::WorkflowProgressCallback&) {
            return workflows->refreshSam(request, stopToken);
        });
    }

    void WorkflowCommandRunner::cleanOrphanDerivations() {
        startServiceCall(&application::SsaWorkflowService::cleanOrphanDerivations,
                         "orphan derivation cleanup workflow is not configured");
    }

    void WorkflowCommandRunner::compactDatabase() {
        startServiceCall(&application::SsaWorkflowService::vacuumAnalyze,
                         "compact database workflow is not configured");
    }

    void WorkflowCommandRunner::checkWriteLock() {
        startServiceCall(&application::SsaWorkflowService::checkWriteLock,
                         "write lock check workflow is not configured");
    }

    void WorkflowCommandRunner::startServiceCall(const ServiceCall& call,
                                                 const char* notConfigured) {
        if (running() || shuttingDown_) {
            return;
        }
        if (!workflows_) {
            emit this->finished({ports::WorkflowStatus::Failed, notConfigured});
            return;
        }
        start([workflows = workflows_, call](const std::stop_token& stopToken,
                                             const ports::WorkflowProgressCallback&) {
            return std::invoke(call, *workflows, stopToken);
        });
    }

    void WorkflowCommandRunner::start(Operation operation) {
        const auto shared = std::make_shared<ResultState>();
        resultState_ = shared;
        stopSource_ = std::stop_source{};
        const auto stopToken = stopSource_.get_token();
        setState(State::Running);
        watcher_.setFuture(QtConcurrent::run(
            QThreadPool::globalInstance(),
            [shared, operation = std::move(operation), stopToken](QPromise<int>& promise) {
                try {
                    const ports::WorkflowProgressCallback progress =
                        [shared, &promise](const ports::WorkflowProgress& update) {
                            int resultIndex = 0;
                            {
                                const std::scoped_lock lock(shared->mutex);
                                shared->progress.push_back(update);
                                resultIndex = static_cast<int>(shared->progress.size() - 1);
                            }
                            promise.addResult(resultIndex);
                        };
                    auto result = operation(stopToken, progress);
                    const std::scoped_lock lock(shared->mutex);
                    shared->result = std::move(result);
                } catch (...) {
                    const std::scoped_lock lock(shared->mutex);
                    shared->error = std::current_exception();
                    logAsyncOperationError("Workflow failed:", std::current_exception());
                }
            }));
    }

    void WorkflowCommandRunner::forwardProgress(const int futureResultIndex) {
        if (shuttingDown_ || !resultState_) {
            return;
        }
        const auto progressIndex = watcher_.resultAt(futureResultIndex);
        ports::WorkflowProgress progress;
        {
            const std::scoped_lock lock(resultState_->mutex);
            if (progressIndex < 0 ||
                static_cast<std::size_t>(progressIndex) >= resultState_->progress.size()) {
                return;
            }
            progress = resultState_->progress[static_cast<std::size_t>(progressIndex)];
        }
        emit progressReported(std::move(progress));
    }

    void WorkflowCommandRunner::cancel() {
        if (!canCancel() || shuttingDown_) {
            return;
        }
        setState(State::Canceling);
        stopSource_.request_stop();
    }

    void WorkflowCommandRunner::finish() {
        std::optional<ports::WorkflowResult> result = std::nullopt;
        std::exception_ptr error;
        if (resultState_) {
            const std::scoped_lock lock(resultState_->mutex);
            result = std::move(resultState_->result);
            error = resultState_->error;
        }
        resultState_.reset();
        if (shuttingDown_) {
            setState(State::Idle);
            return;
        }
        if (error) {
            try {
                std::rethrow_exception(error);
            } catch (const ports::OperationError& exception) {
                emit this->finished({ports::WorkflowStatus::Failed, exception.what()});
            } catch (const std::exception&) {
                emit this->finished(
                    {ports::WorkflowStatus::Failed, "Falha ao executar a opera\xC3\xA7\xC3\xA3o"});
            } catch (...) {
                emit this->finished(
                    {ports::WorkflowStatus::Failed, "Falha ao executar a opera\xC3\xA7\xC3\xA3o"});
            }
        } else if (!result) {
            emit this->finished({ports::WorkflowStatus::Failed, "workflow produced no result"});
        } else {
            if (!result->diagnostic.empty()) {
                // A clean success only goes to the activity journal (Info).
                const auto diagnostic = QString::fromStdString(result->diagnostic);
                if (result->ok() && !result->warning) {
                    qInfo().noquote() << "Workflow diagnostic:" << diagnostic;
                } else {
                    qWarning().noquote() << "Workflow diagnostic:" << diagnostic;
                }
            }
            emit this->finished(std::move(*result));
        }
        setState(State::Idle);
    }

    void WorkflowCommandRunner::setState(const State next) {
        if (state_ == next) {
            return;
        }
        const bool wasRunning = running();
        state_ = next;
        emit stateChanged(state_);
        if (wasRunning != running()) {
            emit runningChanged(running());
        }
    }

} // namespace ssa::presentation
