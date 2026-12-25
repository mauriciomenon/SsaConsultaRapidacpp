// Implementation of ExportViewModel: async, cancelable export of the filtered list.
#include "presentation/ExportViewModel.h"

#include "presentation/AsyncOperationErrorLog.h"

#include "presentation/SsaColumnDisplayCatalog.h"
#include "qt/FilesystemPath.h"

#include <QDebug>
#include <QThreadPool>
#include <QtConcurrentRun>

#include <filesystem>
#include <stdexcept>
#include <utility>

namespace ssa::presentation {
    namespace {
        QString statusName(const ports::WorkflowStatus status) {
            switch (status) {
            case ports::WorkflowStatus::Succeeded:
                return "succeeded";
            case ports::WorkflowStatus::NoChanges:
                return "no_changes";
            case ports::WorkflowStatus::Canceled:
                return "canceled";
            case ports::WorkflowStatus::NotImplemented:
                return "not_implemented";
            case ports::WorkflowStatus::Rejected:
                return "rejected";
            case ports::WorkflowStatus::Failed:
                return "failed";
            }
            // Throw in all builds: a new enum value must not silently fall through
            // (Q_ASSERT_X is compiled out in release).
            throw std::logic_error("unhandled WorkflowStatus");
        }

    } // namespace

    ExportViewModel::ExportViewModel(std::shared_ptr<application::SsaWorkflowService> workflows,
                                     RequestFactory requestFactory, QThreadPool* exportThreadPool,
                                     QObject* parent)
        : QObject(parent), workflows_(std::move(workflows)),
          requestFactory_(std::move(requestFactory)) {
        if (!requestFactory_) {
            throw std::invalid_argument("export request factory is required");
        }
        if (exportThreadPool != nullptr) {
            exportThreadPool_ = exportThreadPool;
        } else {
            exportThreadPool_ = QThreadPool::globalInstance();
        }
        connect(&exportWatcher_, &QFutureWatcher<void>::finished, this,
                &ExportViewModel::finishExport);
    }

    ExportViewModel::~ExportViewModel() {
        disconnect(&exportWatcher_, nullptr, this, nullptr);
        exportStopSource_.request_stop();
        exportWatcher_.cancel();
        resultState_.reset();
    }

    const QString& ExportViewModel::lastMessage() const {
        return lastMessage_;
    }

    bool ExportViewModel::lastSucceeded() const {
        return lastSucceeded_;
    }

    const QString& ExportViewModel::lastStatus() const {
        return lastStatus_;
    }

    bool ExportViewModel::running() const {
        return running_;
    }

    bool ExportViewModel::canceling() const {
        return canceling_;
    }

    bool ExportViewModel::canCancel() const {
        return running_ && !canceling_;
    }

    StatusViewModel* ExportViewModel::runStatus() const {
        return runStatus_.data();
    }

    void ExportViewModel::exportFilteredList(const QUrl& outputUrl) try {
        // Texts of the three refusals: Claude's wording 2026-12-24, not asked to the owner (they
        // were in English).
        if (exportWatcher_.isRunning()) {
            setExportState("rejected",
                           QStringLiteral("J\u00E1 existe uma exporta\u00E7\u00E3o em andamento"),
                           false);
            return;
        }
        // A factory that throws reports on the default status, as before.
        runStatus_.clear();
        auto source = requestFactory_();
        runStatus_ = source.status;
        const auto workflows = source.workflows ? std::move(source.workflows) : workflows_;
        if (!workflows) {
            setExportState("not_implemented",
                           QStringLiteral("A exporta\u00E7\u00E3o n\u00E3o est\u00E1 "
                                          "dispon\u00EDvel"),
                           false);
            return;
        }
        if (!outputUrl.isLocalFile()) {
            setExportState("rejected",
                           QStringLiteral("O destino da exporta\u00E7\u00E3o n\u00E3o \u00E9 um "
                                          "arquivo deste computador"),
                           false);
            return;
        }

        ports::ExportFilteredListRequest request;
        request.outputPath = qt::toFileSystemPath(outputUrl.toLocalFile());
        request.query = std::move(source.query);
        request.query.pageIndex = 0;
        const auto columns = SsaColumnDisplayCatalog{}.resolveAll(request.query.visibleColumns);
        request.headerLabels.reserve(columns.size());
        for (const auto& column : columns) {
            request.headerLabels.push_back(column.label);
        }

        running_ = true;
        emit runningChanged();
        emit stateChanged();

        const auto state = std::make_shared<ResultState>();
        resultState_ = state;
        exportStopSource_ = std::stop_source{};
        const auto stopToken = exportStopSource_.get_token();
        exportWatcher_.setFuture(QtConcurrent::run(exportThreadPool_, [workflows, request, state,
                                                                       stopToken] {
            try {
                auto result = workflows->exportFilteredList(request, stopToken);
                const std::scoped_lock lock(state->mutex);
                state->result = std::move(result);
            } catch (...) {
                const std::scoped_lock lock(state->mutex);
                state->error = std::current_exception();
                logAsyncOperationError("ExportViewModel worker failed:", std::current_exception());
            }
        }));
    } catch (const std::exception& error) {
        qWarning() << "ExportViewModel::exportFilteredList" << outputUrl << error.what();
        applyResult({ports::WorkflowStatus::Failed, "Falha ao preparar exporta\xC3\xA7\xC3\xA3o"});
    } catch (...) {
        qWarning() << "ExportViewModel::exportFilteredList" << outputUrl << "unknown error";
        applyResult(
            {ports::WorkflowStatus::Failed, "Falha interna ao preparar exporta\xC3\xA7\xC3\xA3o"});
    }

    void ExportViewModel::cancel() {
        if (!canCancel()) {
            return;
        }
        canceling_ = true;
        emit stateChanged();
        exportStopSource_.request_stop();
    }

    void ExportViewModel::finishExport() {
        std::optional<ports::WorkflowResult> result;
        std::exception_ptr error;
        if (resultState_) {
            const std::scoped_lock lock(resultState_->mutex);
            result = std::move(resultState_->result);
            error = resultState_->error;
        }
        resultState_.reset();
        if (!result) {
            // The worker logged the exception.
            applyResult({ports::WorkflowStatus::Failed,
                         publicErrorMessage(error, QStringLiteral("Falha ao exportar dados"))
                             .toStdString()});
            return;
        }
        if (!result->diagnostic.empty()) {
            qWarning().noquote() << "Export not done:"
                                 << QString::fromStdString(result->diagnostic);
        }
        applyResult(*result);
    }

    void ExportViewModel::applyResult(const ports::WorkflowResult& result) try {
        if (running_) {
            running_ = false;
            canceling_ = false;
            emit runningChanged();
            emit stateChanged();
        }
        setExportState(statusName(result.status), QString::fromStdString(result.message),
                       result.ok());
    } catch (const std::exception& error) {
        qWarning() << "ExportViewModel::applyResult status" << static_cast<int>(result.status)
                   << error.what();
        setExportState("failed",
                       QStringLiteral("Falha interna no resultado da exporta\u00E7\u00E3o"), false);
    } catch (...) {
        qWarning() << "ExportViewModel::applyResult status" << static_cast<int>(result.status)
                   << "unknown error";
        setExportState("failed",
                       QStringLiteral("Falha interna no resultado da exporta\u00E7\u00E3o"), false);
    }

    void ExportViewModel::setExportState(QString status, QString message, const bool succeeded) {
        lastStatus_ = std::move(status);
        lastMessage_ = std::move(message);
        lastSucceeded_ = succeeded;
        emit lastResultChanged();
    }

} // namespace ssa::presentation
