// ExportViewModel: exports the filtered list to a file through SsaWorkflowService, off the GUI
// thread and cancelable, and gives QML the running state and the last result.
#pragma once

#include "application/SsaWorkflowService.h"
#include "domain/SsaTypes.h"
#include "presentation/StatusViewModel.h"

#include <QFutureWatcher>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QUrl>

#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <utility>

namespace ssa::presentation {

    class ExportViewModel final : public QObject {
        Q_OBJECT
        Q_PROPERTY(QString lastMessage READ lastMessage NOTIFY lastResultChanged)
        Q_PROPERTY(bool lastSucceeded READ lastSucceeded NOTIFY lastResultChanged)
        Q_PROPERTY(QString lastStatus READ lastStatus NOTIFY lastResultChanged)
        Q_PROPERTY(bool running READ running NOTIFY runningChanged)
        Q_PROPERTY(bool canceling READ canceling NOTIFY stateChanged)
        Q_PROPERTY(bool canCancel READ canCancel NOTIFY stateChanged)

      public:
        // What one export reads and where its status goes. A search tab gives its own service
        // (over its snapshot) and its status; null means the service given here and the status
        // the actions report on.
        struct ExportSource final {
            // Implicit: a factory that returns only a request exports as before (tests and callers
            // return a plain SsaPageRequest).
            // cppcheck-suppress noExplicitConstructor
            ExportSource(domain::SsaPageRequest request,
                         std::shared_ptr<application::SsaWorkflowService> service = nullptr,
                         StatusViewModel* reportStatus = nullptr)
                : query(std::move(request)), workflows(std::move(service)), status(reportStatus) {}

            domain::SsaPageRequest query;
            std::shared_ptr<application::SsaWorkflowService> workflows;
            QPointer<StatusViewModel> status;
        };
        using RequestFactory = std::function<ExportSource()>;

        ExportViewModel(std::shared_ptr<application::SsaWorkflowService> workflows,
                        RequestFactory requestFactory, QThreadPool* exportThreadPool = nullptr,
                        QObject* parent = nullptr);
        ~ExportViewModel() override;

        [[nodiscard]] const QString& lastMessage() const;
        [[nodiscard]] bool lastSucceeded() const;
        [[nodiscard]] const QString& lastStatus() const;
        [[nodiscard]] bool running() const;
        [[nodiscard]] bool canceling() const;
        [[nodiscard]] bool canCancel() const;
        // Status of the last export asked; null for the default one or when its tab closed.
        [[nodiscard]] StatusViewModel* runStatus() const;

      signals:
        void lastResultChanged();
        void runningChanged();
        void stateChanged();

      public slots:
        void exportFilteredList(const QUrl& outputUrl);
        void cancel();

      private:
        struct ResultState final {
            std::mutex mutex;
            std::optional<ports::WorkflowResult> result;
            std::exception_ptr error;
        };

        void finishExport();
        void applyResult(const ports::WorkflowResult& result);
        void setExportState(QString status, QString message, bool succeeded);

        std::shared_ptr<application::SsaWorkflowService> workflows_;
        RequestFactory requestFactory_;
        QThreadPool* exportThreadPool_{nullptr};
        QFutureWatcher<void> exportWatcher_;
        std::shared_ptr<ResultState> resultState_;
        std::stop_source exportStopSource_;
        QPointer<StatusViewModel> runStatus_;
        QString lastMessage_;
        QString lastStatus_{"idle"};
        bool lastSucceeded_{false};
        bool running_{false};
        bool canceling_{false};
    };

} // namespace ssa::presentation
