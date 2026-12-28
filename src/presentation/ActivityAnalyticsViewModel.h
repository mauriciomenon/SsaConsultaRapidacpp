// ActivityAnalyticsViewModel: view model of the activity analytics window. Gives QML the dashboard,
// custom series, dimension values and metric availability, loaded off the GUI thread with one
// latest-wins request per kind. Contract: docs/contracts/sam-ssa-analytics.md
#pragma once

#include "application/ActivityAnalyticsService.h"
#include "domain/ActivityAnalyticsTypes.h"
#include "ports/ITextFileWriter.h"

#include <QDate>
#include <QFutureWatcher>
#include <QObject>
#include <QString>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>

#include <array>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <variant>
#include <vector>

namespace ssa::presentation {

    class ActivityAnalyticsViewModel final : public QObject {
        Q_OBJECT
        // False while the startup preparation runs on a worker, and after it failed (owner
        // 2026-12-04, P148 o7): the analytics window opens only when true. A preparation that
        // found the database in use leaves it false until retryPreparation() succeeds.
        Q_PROPERTY(bool ready READ ready NOTIFY readyChanged)
        Q_PROPERTY(bool loading READ loading NOTIFY stateChanged)
        Q_PROPERTY(bool canceling READ canceling NOTIFY stateChanged)
        Q_PROPERTY(bool canCancel READ canCancel NOTIFY stateChanged)
        Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY errorMessageChanged)
        // Owner 2026-12-08 (item 9): "Tentar de novo" only after a cancel or a failure. Assumed
        // reading: what the last list request and the last chart request of the custom analysis
        // are doing, whatever the other request kinds do: "idle", "loading", "ready", "failed" or
        // "canceled".
        Q_PROPERTY(
            QString dimensionValuesStatus READ dimensionValuesStatus NOTIFY requestStatusChanged)
        Q_PROPERTY(QString customSeriesStatus READ customSeriesStatus NOTIFY requestStatusChanged)
        Q_PROPERTY(QVariantMap dashboard READ dashboard NOTIFY dashboardChanged)
        Q_PROPERTY(QVariantMap customSeries READ customSeries NOTIFY customSeriesChanged)
        Q_PROPERTY(QVariantMap dimensionValues READ dimensionValues NOTIFY dimensionValuesChanged)
        Q_PROPERTY(QVariantList availability READ availability NOTIFY availabilityChanged)
        Q_PROPERTY(
            QVariant warningWindowDays READ warningWindowDays NOTIFY warningWindowDaysChanged)
        // Situation codes of the domain catalog ({code, description}) for the state filter.
        Q_PROPERTY(QVariantList stateOptions READ stateOptions CONSTANT)
        // Upper end of the warning window fields (P130 item 4: the domain range).
        Q_PROPERTY(int maxWarningWindowDays READ maxWarningWindowDays CONSTANT)
        // Division and sector a quick report starts on when the user chose none (P141 b).
        Q_PROPERTY(QString quickReportDefaultDivision READ quickReportDefaultDivision CONSTANT)
        Q_PROPERTY(QString quickReportDefaultSector READ quickReportDefaultSector CONSTANT)

      public:
        enum class RequestKind : std::uint8_t {
            Dashboard,
            CustomSeries,
            DimensionValues,
            Availability,
            WarningWindowLoad,
            WarningWindowSave,
        };
        Q_ENUM(RequestKind)

        // QML reads it as text, in dimensionValuesStatus and customSeriesStatus.
        enum class RequestStatus : std::uint8_t { Idle, Loading, Ready, Failed, Canceled };

        explicit ActivityAnalyticsViewModel(
            std::shared_ptr<const application::ActivityAnalyticsService> service,
            QObject* parent = nullptr,
            std::shared_ptr<const ports::ITextFileWriter> textWriter = nullptr);
        ~ActivityAnalyticsViewModel() override;

        [[nodiscard]] bool ready() const noexcept;
        [[nodiscard]] bool loading() const noexcept;
        [[nodiscard]] bool canceling() const noexcept;
        [[nodiscard]] bool canCancel() const noexcept;
        [[nodiscard]] const QString& errorMessage() const;
        [[nodiscard]] QString dimensionValuesStatus() const;
        [[nodiscard]] QString customSeriesStatus() const;
        [[nodiscard]] const QVariantMap& dashboard() const noexcept;
        [[nodiscard]] const QVariantMap& customSeries() const noexcept;
        [[nodiscard]] const QVariantMap& dimensionValues() const noexcept;
        [[nodiscard]] const QVariantList& availability() const noexcept;
        [[nodiscard]] const QVariant& warningWindowDays() const noexcept;
        [[nodiscard]] static QVariantList stateOptions();
        [[nodiscard]] static int maxWarningWindowDays() noexcept {
            return domain::kMaxWarningWindowDays;
        }
        [[nodiscard]] static QString quickReportDefaultDivision();
        [[nodiscard]] static QString quickReportDefaultSector();
        [[nodiscard]] bool hasActiveOperations() const noexcept;

        void loadDashboard(const domain::AnalyticsPeriod& reportPeriod,
                           const domain::AnalyticsPeriod& historyPeriod,
                           std::optional<int> warningWindowDays);
        void loadCustomSeries(domain::AnalyticsRequest request, int categorySort = 0,
                              bool includeEmptySelections = false);
        void loadDimensionValues(domain::AnalyticsRequest request);
        Q_INVOKABLE [[nodiscard]] QVariantMap currentMonthSelection() const;
        Q_INVOKABLE [[nodiscard]] QVariantMap calendarMonthSelection(int year, int month);
        Q_INVOKABLE [[nodiscard]] QVariantMap isoMonthSelection(int year, int month);
        Q_INVOKABLE [[nodiscard]] QVariantMap yearToDateSelection() const;
        Q_INVOKABLE [[nodiscard]] QVariantMap currentIsoWeekSelection() const;
        Q_INVOKABLE [[nodiscard]] QVariantMap currentIsoMonthSelection() const;
        Q_INVOKABLE [[nodiscard]] QVariantMap lastTwelveIsoMonthsSelection() const;
        Q_INVOKABLE [[nodiscard]] QVariantList isoYearCalendar(int year);
        // Owner 2026-12-09 ("Selecionar via calendario", Data inicial / Data final): the ISO week
        // of a day ({year, week}), and the Monday, the Sunday and the reference month of an ISO
        // week ({monday, sunday, month}); empty for an invalid day or week.
        Q_INVOKABLE [[nodiscard]] QVariantMap isoWeekOfDate(QDate date) const;
        Q_INVOKABLE [[nodiscard]] QVariantMap isoWeekDays(int year, int week) const;
        // The last week of an ISO year (52 or 53), the upper end of the week fields (review
        // 2026-12-24); 53 for a year the program does not take.
        Q_INVOKABLE [[nodiscard]] int isoWeeksInYear(int year) const;
        Q_INVOKABLE [[nodiscard]] QString organizationalUnitLabel(const QString& rawCode) const;
        Q_INVOKABLE void clearCustomSeries();
        Q_INVOKABLE [[nodiscard]] QString customChartTitle(const QVariantMap& selection) const;
        // The breakdown is read from the request of the form (its three boxes).
        Q_INVOKABLE [[nodiscard]] QVariantList
        sortedLegendEntries(const QVariantList& entries, int order,
                            const QVariantMap& selection) const;
        // Writes on a worker; exportFileWritten(ok) follows (owner 2026-12-04, P148 o7).
        Q_INVOKABLE void writeExportFile(const QString& path, const QString& content);
        // Chart and CSV exports run in QML; a failed one is shown in the window error message.
        Q_INVOKABLE void reportExportFailure();
        Q_INVOKABLE bool requestDashboard(const QVariantMap& selection);
        Q_INVOKABLE bool requestCustomSeries(const QVariantMap& selection);
        Q_INVOKABLE bool requestDimensionValues(const QVariantMap& selection);
        Q_INVOKABLE void loadAvailability();
        Q_INVOKABLE void loadWarningWindowDays();
        Q_INVOKABLE bool saveWarningWindowDays(int days);
        Q_INVOKABLE void cancel();
        // Runs the startup preparation again when the last one found the database in use (stress
        // test 2026-12-10) or was stopped by cancel(), on a worker; does nothing otherwise, nor
        // after shutdown(). Called when the menu opens.
        Q_INVOKABLE void retryPreparation();
        // The exit (MainViewModel::requestShutdown): stops the preparation, and no preparation or
        // request starts after it.
        void shutdown();
        // What a close would cut short, so the window reloads only that on the next open.
        Q_INVOKABLE [[nodiscard]] bool dashboardLoading() const noexcept;
        Q_INVOKABLE [[nodiscard]] bool dimensionValuesLoading() const noexcept;
        void replaceService(std::shared_ptr<const application::ActivityAnalyticsService> service);
        void invalidateAfterImport();

      signals:
        void readyChanged();
        void stateChanged();
        void errorMessageChanged();
        void requestStatusChanged();
        void dashboardChanged();
        void customSeriesChanged();
        void dimensionValuesChanged();
        void availabilityChanged();
        void warningWindowDaysChanged();
        void warningWindowLoadFinished(bool successful);
        void succeeded(ssa::presentation::ActivityAnalyticsViewModel::RequestKind kind);
        void canceled();
        void replaced();
        void failed(QString message);
        void exportFileWritten(bool succeeded);
        void metricUnavailable(int metric, QString reason);
        void activeOperationsChanged();
        void invalidated();

      private:
        struct UnavailableMetric final {
            domain::AnalyticsMetric metric{domain::AnalyticsMetric::Registered};
            QString reason;
        };

        struct DashboardPayload final {
            QVariantMap model;
            std::vector<UnavailableMetric> unavailableMetrics;
        };

        struct CustomSeriesPayload final {
            QVariantMap model;
            domain::AnalyticsMetric metric{domain::AnalyticsMetric::Registered};
            bool unavailable{false};
            QString unavailableReason;
        };

        struct WarningWindowPayload final {
            std::optional<int> days;
        };

        using TaskResult =
            std::variant<DashboardPayload, CustomSeriesPayload, domain::AnalyticsDimensionValues,
                         std::vector<domain::AnalyticsMetricAvailability>, WarningWindowPayload>;

        struct TaskState final {
            std::mutex mutex;
            std::optional<TaskResult> result;
            std::exception_ptr error;
            bool canceled{false};
        };

        struct Operation final {
            std::uint64_t id{0};
            std::uint64_t generation{0};
            RequestKind kind{RequestKind::CustomSeries};
            QFutureWatcher<void> watcher;
            std::shared_ptr<TaskState> state;
            std::stop_source stopSource;
            bool explicitlyCanceled{false};
            bool completed{false};
        };

        using Work = std::function<TaskResult(const std::stop_token&)>;

        void prepare();
        void start(RequestKind kind, Work work);
        void finish(std::uint64_t operationId);
        void stop(Operation& operation);
        void stopAll();
        [[nodiscard]] bool hasPendingResults() const noexcept;
        [[nodiscard]] bool hasPendingResult(RequestKind kind) const noexcept;
        void settleState();
        void pruneCompleted();
        void publish(const Operation& operation, TaskResult result);
        void clearModels(bool clearSettings);
        void invalidate(bool clearSettings);
        // A refused request fails its kind; a helper that is no request has no kind.
        void rejectSelection(const std::exception& error,
                             std::optional<RequestKind> kind = std::nullopt);
        void setState(bool nowLoading, bool nowCanceling);
        void setRequestStatus(RequestKind kind, RequestStatus status);
        // The message of a request keeps its kind: only that kind clears it.
        void setErrorMessage(QString message, std::optional<RequestKind> kind = std::nullopt);
        void clearErrorMessageOf(RequestKind kind);

        std::shared_ptr<const application::ActivityAnalyticsService> service_;
        // Writes the exports chosen in QML; none: exportFileWritten(false).
        std::shared_ptr<const ports::ITextFileWriter> textWriter_;
        std::vector<std::unique_ptr<Operation>> operations_;
        // One latest-wins slot per request kind; the warning-window load and save share one.
        static constexpr std::size_t requestSlotCount = 5;
        std::array<std::uint64_t, requestSlotCount> latestOperationIds_{};
        std::array<RequestStatus, requestSlotCount> requestStatuses_{};
        // The slot of the request that set errorMessage_; none for an export or a helper.
        std::optional<std::size_t> errorSlot_;
        std::uint64_t nextOperationId_{0};
        std::uint64_t generation_{0};
        QVariantMap dashboard_;
        QVariantMap customSeries_;
        QVariantMap dimensionValues_;
        QVariantList availability_;
        QVariant warningWindowDays_;
        QString errorMessage_;
        bool ready_{false};
        // Stops the waits of the preparation running (cancel, shutdown, destructor).
        std::stop_source preparationStop_;
        // The last preparation found the database in use; cleared while one runs.
        bool retryPreparation_{false};
        // shutdown() was called: no preparation and no request starts again.
        bool closing_{false};
        bool loading_{false};
        bool canceling_{false};
        bool shuttingDown_{false};
    };

} // namespace ssa::presentation
