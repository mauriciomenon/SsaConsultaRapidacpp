// QtTest smoke tests of the analytics view model: latest-wins requests, cancel, custom series.
#include "presentation/ActivityAnalyticsViewModel.h"
#include "application/ActivityAnalyticsService.h"
#include "domain/ActivityAnalyticsTypes.h"
#include "domain/ColumnCatalog.h"
#include "infra/export/AtomicTextFileWriter.h"
#include "ports/IActivityAnalyticsPort.h"
#include "ports/IActivityAnalyticsPreparationPort.h"
#include "ports/IActivityAnalyticsSettingsPort.h"
#include "presentation/BackgroundTask.h"

#include <QDate>
#include <QElapsedTimer>
#include <QFile>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>
#include <QVariantList>
#include <QVariantMap>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace {

    using ssa::application::ActivityAnalyticsService;
    using ssa::domain::AnalyticsDimensionValues;
    using ssa::domain::AnalyticsMetricAvailability;
    using ssa::domain::AnalyticsPeriod;
    using ssa::domain::AnalyticsPoint;
    using ssa::domain::AnalyticsRequest;
    using ssa::domain::AnalyticsSeriesResult;
    using ssa::domain::IsoWeek;

    // A failed assertion returns from the test early; this still releases a worker that waits
    // on the flag, so the suite never hangs on it.
    struct ReleaseOnExit final {
        std::atomic_bool& flag;
        ~ReleaseOnExit() {
            flag = true;
        }
    };

    AnalyticsPeriod testPeriod() {
        return {.first = IsoWeek{2026, 1}, .last = IsoWeek{2026, 13}};
    }

    AnalyticsPeriod testHistoryPeriod() {
        return {.first = IsoWeek{2025, 14}, .last = IsoWeek{2026, 13}};
    }

    AnalyticsRequest testRequest(const std::string& division = "DIV") {
        return {.metric = ssa::domain::AnalyticsMetric::Executed,
                .period = testPeriod(),
                .grain = ssa::domain::TimeGrain::WholePeriod,
                .breakdown = ssa::domain::Breakdown::Division,
                .personRole = ssa::domain::PersonRole::Executor,
                .divisions = {division}};
    }

    AnalyticsSeriesResult seriesResult(const std::int64_t count,
                                       const std::string& division = "DIV") {
        return {.points = {AnalyticsPoint{.division = division, .count = count}},
                .sourceRevision = "revision-1",
                .observedIsoYearWeek = 202613};
    }

    AnalyticsSeriesResult dashboardSeriesResult(const AnalyticsRequest& request,
                                                const std::int64_t count) {
        auto result = seriesResult(count);
        auto& point = result.points.front();
        switch (request.grain) {
        case ssa::domain::TimeGrain::WholePeriod:
            break;
        case ssa::domain::TimeGrain::IsoWeek:
            point.bucketKey = "202613";
            break;
        case ssa::domain::TimeGrain::IsoReferenceMonth:
            point.bucketKey = "2026-03";
            break;
        }
        if (request.metric == ssa::domain::AnalyticsMetric::PendingDeadline) {
            point.deadlineClass = ssa::domain::DeadlineClass::OnTime;
        }
        return result;
    }

    class FunctionalAnalyticsPort final : public ssa::ports::IActivityAnalyticsPort {
      public:
        using SeriesFunction =
            std::function<AnalyticsSeriesResult(const AnalyticsRequest&, std::stop_token)>;
        using DimensionFunction =
            std::function<AnalyticsDimensionValues(const AnalyticsRequest&, std::stop_token)>;
        using AvailabilityFunction =
            std::function<std::vector<AnalyticsMetricAvailability>(std::stop_token)>;
        using AreasFunction =
            std::function<std::vector<AnalyticsPoint>(const AnalyticsRequest&, std::stop_token)>;

        SeriesFunction seriesFunction = [](const AnalyticsRequest&, const std::stop_token&) {
            return seriesResult(1);
        };
        DimensionFunction dimensionFunction = [](const AnalyticsRequest&, const std::stop_token&) {
            return AnalyticsDimensionValues{};
        };
        AreasFunction areasFunction = [](const AnalyticsRequest&, const std::stop_token&) {
            return std::vector<AnalyticsPoint>{};
        };
        AvailabilityFunction availabilityFunction = [](const std::stop_token&) {
            return std::vector<AnalyticsMetricAvailability>{};
        };

        AnalyticsSeriesResult series(const AnalyticsRequest& request,
                                     std::stop_token stopToken) const override {
            return seriesFunction(request, stopToken);
        }

        AnalyticsDimensionValues dimensionValues(const AnalyticsRequest& request,
                                                 std::stop_token stopToken) const override {
            return dimensionFunction(request, stopToken);
        }

        std::vector<AnalyticsPoint> personAreas(const AnalyticsRequest& request,
                                                std::stop_token stopToken) const override {
            return areasFunction(request, stopToken);
        }

        std::vector<AnalyticsMetricAvailability>
        availability(std::stop_token stopToken) const override {
            return availabilityFunction(stopToken);
        }
    };

    std::shared_ptr<const ActivityAnalyticsService>
    serviceFor(const std::shared_ptr<FunctionalAnalyticsPort>& port) {
        return std::make_shared<ActivityAnalyticsService>(port, nullptr);
    }

    class FunctionalPreparationPort final : public ssa::ports::IActivityAnalyticsPreparationPort {
      public:
        std::function<void()> prepareFunction = [] {};
        // False: the database was in use (stress test 2026-12-10).
        std::function<bool()> finished = [] { return true; };
        // Sees the stop token the view model gives the preparation (audit 2026-12-10, item 4).
        std::function<void(const std::stop_token&)> stoppableFunction = [](const std::stop_token&) {
        };

        bool prepare(const std::stop_token& stopToken) const override {
            prepareFunction();
            stoppableFunction(stopToken);
            return finished();
        }
    };

    // The first preparation waits as the lock retry of the real one does (up to kWriterLockWait,
    // 5 s, plus the busy wait; 20 x 250 ms before 2026-12-17), until it is stopped or for 10 s; a
    // stop ends it as the real one ends, operation_canceled. Later ones end at once.
    std::shared_ptr<FunctionalPreparationPort>
    preparationWaitingForAStop(const std::shared_ptr<std::atomic_int>& calls) {
        auto preparation = std::make_shared<FunctionalPreparationPort>();
        preparation->stoppableFunction = [calls](const std::stop_token& stopToken) {
            if (++*calls > 1) {
                return;
            }
            QElapsedTimer waited;
            waited.start();
            while (!stopToken.stop_requested() && waited.elapsed() < 10'000) {
                QThread::msleep(1);
            }
            if (stopToken.stop_requested()) {
                throw std::system_error(std::make_error_code(std::errc::operation_canceled),
                                        "analytics preparation canceled");
            }
        };
        return preparation;
    }

    double firstChartValue(const QVariantMap& result) {
        const auto series = result.value(QStringLiteral("series")).toList();
        if (series.empty()) {
            return -1;
        }
        const auto values = series.front().toMap().value(QStringLiteral("values")).toList();
        return values.empty() ? -1 : values.front().toDouble();
    }

    class ActivityAnalyticsViewModelTest final : public QObject {
        Q_OBJECT

      private slots:
        void writeExportFilePersistsContent() {
            const auto port = std::make_shared<FunctionalAnalyticsPort>();
            // Review 2026-12-13: the file is written by the infra writer the app passes in.
            ssa::presentation::ActivityAnalyticsViewModel model(
                serviceFor(port), nullptr,
                std::make_shared<const ssa::infra::exporting::AtomicTextFileWriter>());
            QTemporaryDir directory;
            QVERIFY(directory.isValid());
            const QString path = directory.filePath(QStringLiteral("analytics-export.svg"));
            QFile existing(path);
            QVERIFY(existing.open(QIODevice::WriteOnly));
            QCOMPARE(existing.write("old"), 3);
            existing.close();

            // Owner 2026-12-04: written on a worker; the answer comes by signal.
            QSignalSpy written(&model,
                               &ssa::presentation::ActivityAnalyticsViewModel::exportFileWritten);
            model.writeExportFile(path, QStringLiteral("header\r\nvalue\r\n"));
            QTRY_COMPARE_WITH_TIMEOUT(written.count(), 1, 5000);
            QVERIFY(written.front().at(0).toBool());
            QFile reader(path);
            QVERIFY(reader.open(QIODevice::ReadOnly));
            QCOMPARE(reader.readAll(), QByteArray("header\r\nvalue\r\n"));
        }

        // Review 2026-12-13: without the writer of the app the export says it failed and writes
        // nothing; the view model never writes the file itself.
        void writeExportFileWithoutWriterFailsAndWritesNothing() {
            const auto port = std::make_shared<FunctionalAnalyticsPort>();
            ssa::presentation::ActivityAnalyticsViewModel model(serviceFor(port));
            QTemporaryDir directory;
            QVERIFY(directory.isValid());
            const QString path = directory.filePath(QStringLiteral("analytics-export.csv"));
            QSignalSpy written(&model,
                               &ssa::presentation::ActivityAnalyticsViewModel::exportFileWritten);
            model.writeExportFile(path, QStringLiteral("header\r\n"));
            QCOMPARE(written.count(), 1);
            QCOMPARE(written.front().at(0).toBool(), false);
            QVERIFY(!QFile::exists(path));
        }

        // Review 2026-12-24: the window only says that the export failed; the log says why.
        void writeExportFileThatFailsLogsTheReason() {
            const auto port = std::make_shared<FunctionalAnalyticsPort>();
            ssa::presentation::ActivityAnalyticsViewModel model(
                serviceFor(port), nullptr,
                std::make_shared<const ssa::infra::exporting::AtomicTextFileWriter>());
            const QTemporaryDir directory;
            QVERIFY(directory.isValid());
            QSignalSpy written(&model,
                               &ssa::presentation::ActivityAnalyticsViewModel::exportFileWritten);
            QTest::ignoreMessage(QtWarningMsg,
                                 QRegularExpression("Text file not written: .*missing.x\\.csv .+"));

            model.writeExportFile(directory.filePath(QStringLiteral("missing/x.csv")),
                                  QStringLiteral("header\r\n"));

            QTRY_COMPARE_WITH_TIMEOUT(written.count(), 1, 5000);
            QVERIFY(!written.front().at(0).toBool());
        }

        void customAnalysisStartsImmediatelyAndOnlyLatestPublishes() {
            struct Gate final {
                std::atomic_int calls{0};
                std::atomic_bool firstStarted{false};
                std::atomic_bool secondStarted{false};
                std::atomic_bool firstStopObserved{false};
                std::atomic_bool firstFinished{false};
                std::atomic_bool releaseFirst{false};
            };
            const auto gate = std::make_shared<Gate>();
            auto port = std::make_shared<FunctionalAnalyticsPort>();
            port->seriesFunction = [gate](const AnalyticsRequest&, const std::stop_token& token) {
                const int call = ++gate->calls;
                if (call == 1) {
                    gate->firstStarted = true;
                    while (!gate->releaseFirst.load()) {
                        gate->firstStopObserved = token.stop_requested();
                        QThread::msleep(1);
                    }
                    gate->firstFinished = true;
                    return seriesResult(1, "OLD");
                }
                gate->secondStarted = true;
                return seriesResult(2, "NEW");
            };
            ssa::presentation::ActivityAnalyticsViewModel model(serviceFor(port));
            QSignalSpy succeededSpy(&model,
                                    &ssa::presentation::ActivityAnalyticsViewModel::succeeded);
            QSignalSpy replacedSpy(&model,
                                   &ssa::presentation::ActivityAnalyticsViewModel::replaced);

            QElapsedTimer firstCall;
            firstCall.start();
            model.loadCustomSeries(testRequest("OLD"));

            QVERIFY(firstCall.elapsed() < 100);
            QVERIFY(model.loading());
            QTRY_VERIFY_WITH_TIMEOUT(gate->firstStarted.load(), 1000);

            QElapsedTimer replacementCall;
            replacementCall.start();
            model.loadCustomSeries(testRequest("NEW"));

            QVERIFY(replacementCall.elapsed() < 100);
            QTRY_VERIFY_WITH_TIMEOUT(gate->secondStarted.load(), 1000);
            QVERIFY(!gate->firstFinished.load());
            QTRY_VERIFY_WITH_TIMEOUT(!model.loading(), 1000);
            QCOMPARE(firstChartValue(model.customSeries()), 2.0);
            QCOMPARE(succeededSpy.count(), 1);
            QCOMPARE(replacedSpy.count(), 1);
            QTRY_VERIFY_WITH_TIMEOUT(gate->firstStopObserved.load(), 1000);

            gate->releaseFirst = true;
            QTRY_VERIFY_WITH_TIMEOUT(gate->firstFinished.load(), 1000);
            QTest::qWait(20);
            QCOMPARE(firstChartValue(model.customSeries()), 2.0);
            QCOMPARE(succeededSpy.count(), 1);
        }

        void requestsOfDifferentKindsDoNotCancelEachOther() {
            struct Gate final {
                std::atomic_bool dashboardStarted{false};
                std::atomic_bool releaseDashboard{false};
            };
            const auto gate = std::make_shared<Gate>();
            const ReleaseOnExit releaseDashboard{gate->releaseDashboard};
            auto port = std::make_shared<FunctionalAnalyticsPort>();
            port->seriesFunction = [gate](const AnalyticsRequest& request, const std::stop_token&) {
                gate->dashboardStarted = true;
                while (!gate->releaseDashboard.load()) {
                    QThread::msleep(1);
                }
                return dashboardSeriesResult(request, 1);
            };
            port->dimensionFunction = [](const AnalyticsRequest&, const std::stop_token&) {
                return AnalyticsDimensionValues{.divisions = {"DIV"}};
            };
            ssa::presentation::ActivityAnalyticsViewModel model(serviceFor(port));
            QSignalSpy replacedSpy(&model,
                                   &ssa::presentation::ActivityAnalyticsViewModel::replaced);

            // Opening the custom tab while the dashboard loads asks for the dimension lists.
            model.loadDashboard(testPeriod(), testHistoryPeriod(), 30);
            QTRY_VERIFY_WITH_TIMEOUT(gate->dashboardStarted.load(), 1000);
            model.loadDimensionValues(testRequest());
            QTRY_VERIFY_WITH_TIMEOUT(!model.dimensionValues().isEmpty(), 1000);
            const bool loadingWhileDashboardRuns = model.loading();
            const bool dashboardStillLoading = model.dashboardLoading();
            const bool dimensionsStillLoading = model.dimensionValuesLoading();
            gate->releaseDashboard = true;

            QTRY_VERIFY_WITH_TIMEOUT(!model.hasActiveOperations(), 2000);
            QVERIFY(loadingWhileDashboardRuns);
            QVERIFY(dashboardStillLoading);
            QVERIFY(!dimensionsStillLoading);
            QVERIFY(!model.loading());
            QVERIFY(!model.dashboardLoading());
            QCOMPARE(model.dashboard().size(), 14);
            QCOMPARE(replacedSpy.count(), 0);
        }

        // P89 (a), owner 2026-12-01: the dashboard "Historico" charts get the 12 ISO reference
        // months up to the end of the report period; they got the report period before.
        void dashboardHistoryCoversTwelveIsoMonths() {
            auto periods = std::make_shared<std::vector<AnalyticsPeriod>>();
            auto guard = std::make_shared<std::mutex>();
            auto port = std::make_shared<FunctionalAnalyticsPort>();
            port->seriesFunction = [periods, guard](const AnalyticsRequest& request,
                                                    const std::stop_token&) {
                const std::scoped_lock lock(*guard);
                periods->push_back(request.period);
                return dashboardSeriesResult(request, 1);
            };
            ssa::presentation::ActivityAnalyticsViewModel model(serviceFor(port));
            QVERIFY(model.requestDashboard({{QStringLiteral("reportFirstYear"), 2026},
                                            {QStringLiteral("reportFirstWeek"), 1},
                                            {QStringLiteral("reportLastYear"), 2026},
                                            {QStringLiteral("reportLastWeek"), 13},
                                            {QStringLiteral("warningWindowDays"), 30}}));
            QTRY_VERIFY_WITH_TIMEOUT(!model.hasActiveOperations(), 2000);

            const auto history = ssa::domain::referenceMonthHistoryPeriod({2026, 13}, 12);
            const std::scoped_lock lock(*guard);
            QVERIFY(std::ranges::find(*periods, history) != periods->end());
            QVERIFY(std::ranges::find(*periods, testPeriod()) != periods->end());
            QVERIFY(history.first != testPeriod().first);
        }

        // Audit 2026-12-02 (1d / P89a): compare dashboard history and report periods against fixed
        // literal ISO weeks instead of calling referenceMonthHistoryPeriod() inside the test.
        void dashboardHistoryUsesLiteralTwelveIsoMonthsWindow() {
            auto monthlyPeriods = std::make_shared<std::vector<AnalyticsPeriod>>();
            auto reportPeriods = std::make_shared<std::vector<AnalyticsPeriod>>();
            auto guard = std::make_shared<std::mutex>();
            auto port = std::make_shared<FunctionalAnalyticsPort>();
            port->seriesFunction = [monthlyPeriods, reportPeriods, guard](
                                       const AnalyticsRequest& request, const std::stop_token&) {
                const std::scoped_lock lock(*guard);
                if (request.grain == ssa::domain::TimeGrain::IsoReferenceMonth) {
                    monthlyPeriods->push_back(request.period);
                } else {
                    reportPeriods->push_back(request.period);
                }
                return dashboardSeriesResult(request, 1);
            };
            ssa::presentation::ActivityAnalyticsViewModel model(serviceFor(port));
            QVERIFY(model.requestDashboard({{QStringLiteral("reportFirstYear"), 2026},
                                            {QStringLiteral("reportFirstWeek"), 1},
                                            {QStringLiteral("reportLastYear"), 2026},
                                            {QStringLiteral("reportLastWeek"), 13},
                                            {QStringLiteral("warningWindowDays"), 30}}));
            QTRY_VERIFY_WITH_TIMEOUT(!model.hasActiveOperations(), 2000);

            // 12 ISO reference months ending in 2026-W13 (Mar/2026): Apr/2025 starts on 2025-04-03
            // (first Thursday of Apr/2025 -> 2025-W14).
            const AnalyticsPeriod expectedHistory{{2025, 14}, {2026, 13}};
            const AnalyticsPeriod expectedReport{{2026, 1}, {2026, 13}};
            const std::scoped_lock lock(*guard);
            QVERIFY(!monthlyPeriods->empty());
            QVERIFY(!reportPeriods->empty());
            for (const auto& period : *monthlyPeriods) {
                QCOMPARE(period, expectedHistory);
            }
            for (const auto& period : *reportPeriods) {
                QCOMPARE(period, expectedReport);
            }
        }

        void clearingCustomSeriesDropsThePendingCustomResult() {
            struct Gate final {
                std::atomic_int calls{0};
                std::atomic_bool firstStarted{false};
                std::atomic_bool firstFinished{false};
                std::atomic_bool releaseFirst{false};
            };
            const auto gate = std::make_shared<Gate>();
            auto port = std::make_shared<FunctionalAnalyticsPort>();
            port->seriesFunction = [gate](const AnalyticsRequest&, const std::stop_token&) {
                if (++gate->calls == 1) {
                    gate->firstStarted = true;
                    while (!gate->releaseFirst.load()) {
                        QThread::msleep(1);
                    }
                    gate->firstFinished = true;
                    return seriesResult(1, "OLD");
                }
                return seriesResult(2, "NEW");
            };
            ssa::presentation::ActivityAnalyticsViewModel model(serviceFor(port));
            QSignalSpy succeededSpy(&model,
                                    &ssa::presentation::ActivityAnalyticsViewModel::succeeded);

            model.loadCustomSeries(testRequest("OLD"));
            QTRY_VERIFY_WITH_TIMEOUT(gate->firstStarted.load(), 1000);

            // QML person/sort changes clear the chart while the query is still running.
            model.clearCustomSeries();
            const bool loadingAfterClear = model.loading();

            // Release before asserting so a failure never leaves the worker blocked.
            gate->releaseFirst = true;
            QTRY_VERIFY_WITH_TIMEOUT(gate->firstFinished.load(), 1000);
            QTRY_VERIFY_WITH_TIMEOUT(!model.hasActiveOperations(), 1000);
            QVERIFY(model.customSeries().isEmpty());
            QCOMPARE(succeededSpy.count(), 0);
            QVERIFY(!loadingAfterClear);

            model.loadCustomSeries(testRequest("NEW"));
            QTRY_VERIFY_WITH_TIMEOUT(!model.loading(), 1000);
            QCOMPARE(firstChartValue(model.customSeries()), 2.0);
            QCOMPARE(succeededSpy.count(), 1);
        }

        void cancelIsImmediateAndTerminalOnlyAfterWorkerStops() {
            struct Gate final {
                std::atomic_bool started{false};
                std::atomic_bool stopObserved{false};
            };
            const auto gate = std::make_shared<Gate>();
            auto port = std::make_shared<FunctionalAnalyticsPort>();
            port->seriesFunction = [gate](const AnalyticsRequest&,
                                          const std::stop_token& token) -> AnalyticsSeriesResult {
                gate->started = true;
                while (!token.stop_requested()) {
                    QThread::msleep(1);
                }
                gate->stopObserved = true;
                throw std::system_error(std::make_error_code(std::errc::operation_canceled));
            };
            ssa::presentation::ActivityAnalyticsViewModel model(serviceFor(port));
            QSignalSpy canceledSpy(&model,
                                   &ssa::presentation::ActivityAnalyticsViewModel::canceled);
            QSignalSpy failedSpy(&model, &ssa::presentation::ActivityAnalyticsViewModel::failed);

            model.loadCustomSeries(testRequest());
            QTRY_VERIFY_WITH_TIMEOUT(gate->started.load(), 1000);
            QElapsedTimer timer;
            timer.start();

            model.cancel();
            model.cancel();

            QVERIFY(timer.elapsed() < 50);
            QVERIFY(model.loading());
            QVERIFY(model.canceling());
            QVERIFY(!model.canCancel());
            QTRY_VERIFY_WITH_TIMEOUT(gate->stopObserved.load(), 1000);
            QTRY_VERIFY_WITH_TIMEOUT(!model.loading(), 1000);
            QVERIFY(!model.canceling());
            QCOMPARE(canceledSpy.count(), 1);
            QCOMPARE(failedSpy.count(), 0);
            QVERIFY(model.errorMessage().isEmpty());
            QVERIFY(model.customSeries().isEmpty());
        }

        void destructionIsNonBlockingAndKeepsDependenciesAlive() {
            struct Gate final {
                std::atomic_bool started{false};
                std::atomic_bool stopObserved{false};
                std::atomic_bool finished{false};
            };
            const auto gate = std::make_shared<Gate>();
            auto port = std::make_shared<FunctionalAnalyticsPort>();
            port->seriesFunction = [gate](const AnalyticsRequest&,
                                          const std::stop_token& token) -> AnalyticsSeriesResult {
                gate->started = true;
                while (!token.stop_requested()) {
                    QThread::msleep(1);
                }
                gate->stopObserved = true;
                gate->finished = true;
                throw std::system_error(std::make_error_code(std::errc::operation_canceled));
            };
            auto model =
                std::make_unique<ssa::presentation::ActivityAnalyticsViewModel>(serviceFor(port));
            model->loadCustomSeries(testRequest());
            QTRY_VERIFY_WITH_TIMEOUT(gate->started.load(), 1000);
            QElapsedTimer timer;
            timer.start();

            model.reset();

            QVERIFY(timer.elapsed() < 50);
            QTRY_VERIFY_WITH_TIMEOUT(gate->stopObserved.load(), 1000);
            QTRY_VERIFY_WITH_TIMEOUT(gate->finished.load(), 1000);
        }

        void failurePublishesObjectiveErrorWithoutData() {
            auto port = std::make_shared<FunctionalAnalyticsPort>();
            port->seriesFunction = [](const AnalyticsRequest&,
                                      const std::stop_token&) -> AnalyticsSeriesResult {
                throw std::runtime_error("analytics exploded");
            };
            ssa::presentation::ActivityAnalyticsViewModel model(serviceFor(port));
            QSignalSpy failedSpy(&model, &ssa::presentation::ActivityAnalyticsViewModel::failed);
            // Review 2026-12-24: the text of the exception goes to the log, not to the screen.
            QTest::ignoreMessage(QtWarningMsg,
                                 "Activity analytics query failed: analytics exploded");

            model.loadCustomSeries(testRequest());

            QTRY_VERIFY_WITH_TIMEOUT(!model.loading(), 1000);
            QCOMPARE(model.errorMessage(), QStringLiteral("Falha ao carregar an\u00E1lises"));
            QCOMPARE(failedSpy.count(), 1);
            QVERIFY(model.customSeries().isEmpty());
        }

        // Review 2026-12-24: the window gets the reasons of the analyses in its own words; the
        // first five texts are the ones it already had.
        void everyReasonOfAnAnalysisHasATextOfTheScreen() {
            namespace reasons = ssa::domain::analytics_reason;
            const auto reason = std::make_shared<std::string>();
            auto port = std::make_shared<FunctionalAnalyticsPort>();
            port->seriesFunction = [reason](const AnalyticsRequest&, const std::stop_token&) {
                return AnalyticsSeriesResult{.complete = false, .unavailableReason = *reason};
            };
            ssa::presentation::ActivityAnalyticsViewModel model(serviceFor(port));
            const std::vector<std::pair<const char*, QString>> cases{
                {reasons::kPartialAttentionIncomplete,
                 QStringLiteral("fonte completa de aten\u00E7\u00E3o parcial n\u00E3o "
                                "dispon\u00EDvel")},
                {reasons::kWarningWindowMissing,
                 QStringLiteral("informe a janela de alerta para analisar prazos")},
                {reasons::kSnapshotIncomplete, QStringLiteral("captura anal\u00EDtica incompleta")},
                {reasons::kSnapshotHistoryMissing,
                 QStringLiteral("hist\u00F3rico de capturas indispon\u00EDvel")},
                {reasons::kResultIncomplete, QStringLiteral("resultado anal\u00EDtico incompleto")},
                {reasons::kSchemaMissing, {}},
                {reasons::kMetadataMissing, {}},
                {reasons::kSchemaIncompatible, {}},
                {reasons::kPeriodInvalid, {}},
                {reasons::kPeopleMissing, {}},
                {reasons::kStatesNotSupported, {}},
            };
            for (const auto& [code, text] : cases) {
                *reason = code;
                model.loadCustomSeries(testRequest());
                QTRY_VERIFY_WITH_TIMEOUT(!model.loading(), 1000);
                const auto shown =
                    model.customSeries().value(QStringLiteral("unavailableReason")).toString();
                QVERIFY2(!shown.isEmpty() && shown != QLatin1StringView{code}, code);
                if (!text.isEmpty()) {
                    QCOMPARE(shown, text);
                }
                QCOMPARE(model.customSeries().value(QStringLiteral("qualityText")).toString(),
                         shown);
            }

            // A reason written in the analytics file by another version is shown as it is.
            *reason = "reason of another version";
            model.loadCustomSeries(testRequest());
            QTRY_VERIFY_WITH_TIMEOUT(!model.loading(), 1000);
            QCOMPARE(model.customSeries().value(QStringLiteral("unavailableReason")).toString(),
                     QStringLiteral("reason of another version"));
        }

        void bothQualityNotesOfADeadlineAnalysisAreTextsOfTheScreen() {
            auto port = std::make_shared<FunctionalAnalyticsPort>();
            port->seriesFunction = [](const AnalyticsRequest&, const std::stop_token&) {
                using ssa::domain::DeadlineClass;
                return AnalyticsSeriesResult{
                    .points = {AnalyticsPoint{.division = "DIV",
                                              .deadlineClass = DeadlineClass::OnTime,
                                              .count = 5},
                               AnalyticsPoint{.division = "DIV",
                                              .deadlineClass =
                                                  DeadlineClass::NotApplicableOrUnknown,
                                              .count = 3}},
                    .observedIsoYearWeek = 202610,
                    .excludedForDataQuality = 3,
                    .observations = {{.bucketKey = "", .observedIsoYearWeek = 202610}}};
            };
            ssa::presentation::ActivityAnalyticsViewModel model(serviceFor(port));
            auto request = testRequest();
            request.metric = ssa::domain::AnalyticsMetric::PendingDeadline;
            request.warningWindowDays = 30;

            model.loadCustomSeries(request);

            QTRY_VERIFY_WITH_TIMEOUT(!model.loading(), 1000);
            QVERIFY2(model.errorMessage().isEmpty(), qPrintable(model.errorMessage()));
            QCOMPARE(model.customSeries().value(QStringLiteral("qualityText")).toString(),
                     QStringLiteral("Itens fora do denominador: 3 | Captura atrasada em 3 "
                                    "semana(s)"));
        }

        // External review 2026-12-28: sam-ssa-analytics.md keeps an unknown code as its raw value;
        // the list showed "NAO ATRIBUIDO" for a sector that is not filled in.
        void an_unknown_sector_code_shows_as_it_is_stored() {
            const ssa::presentation::ActivityAnalyticsViewModel model(
                serviceFor(std::make_shared<FunctionalAnalyticsPort>()));
            QCOMPARE(model.organizationalUnitLabel(QStringLiteral(" Nao atribuido ")),
                     QStringLiteral("Nao atribuido"));
            QVERIFY(model.organizationalUnitLabel(QStringLiteral("iee3"))
                        .startsWith(QStringLiteral("IEE3 - ")));
        }

        // Review 2026-12-24: the week fields of the window end at the last week of their year.
        void isoWeeksInYearIsTheLastWeekOfTheYear() {
            const ssa::presentation::ActivityAnalyticsViewModel model(
                serviceFor(std::make_shared<FunctionalAnalyticsPort>()));
            QCOMPARE(model.isoWeeksInYear(2020), 53);
            QCOMPARE(model.isoWeeksInYear(2021), 52);
            QCOMPARE(model.isoWeeksInYear(2025), 52);
            QCOMPARE(model.isoWeeksInYear(2026), 53);
            QCOMPARE(model.isoWeeksInYear(0), 53);
        }

        // Review 2026-12-24: a refused selection says why in the words of the screen, or only
        // that it was refused; it showed the English text of the program.
        void aRefusedSelectionSaysWhyInTheWordsOfTheScreen() {
            ssa::presentation::ActivityAnalyticsViewModel model(
                serviceFor(std::make_shared<FunctionalAnalyticsPort>()));
            QVariantMap selection{
                {QStringLiteral("metric"), 0},     {QStringLiteral("firstYear"), 2026},
                {QStringLiteral("firstWeek"), 20}, {QStringLiteral("lastYear"), 2026},
                {QStringLiteral("lastWeek"), 13},  {QStringLiteral("grain"), 0},
                {QStringLiteral("personRole"), 2},
            };
            QVERIFY(!model.requestCustomSeries(selection));
            QCOMPARE(model.errorMessage(),
                     QStringLiteral("Sele\u00E7\u00E3o de an\u00E1lise inv\u00E1lida: o "
                                    "per\u00EDodo n\u00E3o \u00E9 v\u00E1lido"));

            selection.insert(QStringLiteral("firstWeek"), 1);
            selection.insert(QStringLiteral("metric"), 99);
            QVERIFY(!model.requestCustomSeries(selection));
            QCOMPARE(model.errorMessage(),
                     QStringLiteral("Sele\u00E7\u00E3o de an\u00E1lise inv\u00E1lida"));

            QVERIFY(!model.saveWarningWindowDays(366));
            QCOMPARE(model.errorMessage(),
                     QStringLiteral("Sele\u00E7\u00E3o de an\u00E1lise inv\u00E1lida: a janela de "
                                    "alerta vai de 0 a 365 dias"));
        }

        void replacingServiceInvalidatesOldDatabaseResults() {
            struct Gate final {
                std::atomic_bool started{false};
                std::atomic_bool release{false};
            };
            const auto gate = std::make_shared<Gate>();
            auto oldPort = std::make_shared<FunctionalAnalyticsPort>();
            oldPort->seriesFunction = [gate](const AnalyticsRequest&, const std::stop_token&) {
                gate->started = true;
                while (!gate->release.load()) {
                    QThread::msleep(1);
                }
                return seriesResult(1, "OLD");
            };
            auto newPort = std::make_shared<FunctionalAnalyticsPort>();
            newPort->seriesFunction = [](const AnalyticsRequest&, const std::stop_token&) {
                return seriesResult(22, "NEW");
            };
            ssa::presentation::ActivityAnalyticsViewModel model(serviceFor(oldPort));
            QSignalSpy invalidatedSpy(&model,
                                      &ssa::presentation::ActivityAnalyticsViewModel::invalidated);
            QSignalSpy succeededSpy(&model,
                                    &ssa::presentation::ActivityAnalyticsViewModel::succeeded);
            model.loadCustomSeries(testRequest("OLD"));
            QTRY_VERIFY_WITH_TIMEOUT(gate->started.load(), 1000);

            model.replaceService(serviceFor(newPort));
            QVERIFY(!model.loading());
            QVERIFY(model.customSeries().isEmpty());
            QCOMPARE(invalidatedSpy.count(), 1);
            model.loadCustomSeries(testRequest("NEW"));
            QTRY_VERIFY_WITH_TIMEOUT(!model.loading(), 1000);
            QCOMPARE(firstChartValue(model.customSeries()), 22.0);
            QCOMPARE(succeededSpy.count(), 1);

            gate->release = true;
            QTest::qWait(30);
            QCOMPARE(firstChartValue(model.customSeries()), 22.0);
            QCOMPARE(succeededSpy.count(), 1);
        }

        void customSeriesOmitsEmptyPersonCombinationsUnlessAsked() {
            auto port = std::make_shared<FunctionalAnalyticsPort>();
            port->seriesFunction = [](const AnalyticsRequest&, const std::stop_token&) {
                return AnalyticsSeriesResult{.points = {AnalyticsPoint{.division = "IEE",
                                                                       .sector = "IEE2",
                                                                       .person = "Ana",
                                                                       .count = 3},
                                                        AnalyticsPoint{.division = "IEE",
                                                                       .sector = "IEE3",
                                                                       .person = "Bia",
                                                                       .count = 5}},
                                             .sourceRevision = "revision-1"};
            };
            // P154 6 (symptom from owner 2026-12-07; the same-period/metric/role scope was a
            // design choice 2026-12-07, not asked to the owner; the owner answered P154 (d) on
            // 2026-12-08, item 24): a person is a zero only in the areas the port finds for
            // them; here the three people work in the three sectors, so the zeros stay as before.
            port->areasFunction = [](const AnalyticsRequest&, const std::stop_token&) {
                std::vector<AnalyticsPoint> areas;
                for (const char* person : {"Ana", "Bia", "Caio"}) {
                    for (const char* sector : {"IEE2", "IEE3", "IEE4"}) {
                        areas.push_back({.division = "IEE", .sector = sector, .person = person});
                    }
                }
                return areas;
            };
            ssa::presentation::ActivityAnalyticsViewModel model(serviceFor(port));
            QVariantMap selection{
                {QStringLiteral("metric"), 1},
                {QStringLiteral("firstYear"), 2026},
                {QStringLiteral("firstWeek"), 1},
                {QStringLiteral("lastYear"), 2026},
                {QStringLiteral("lastWeek"), 13},
                {QStringLiteral("grain"), 0},
                {QStringLiteral("breakdownSector"), true},
                {QStringLiteral("breakdownPerson"), true},
                {QStringLiteral("personRole"), 2},
                {QStringLiteral("sectors"),
                 QStringList{QStringLiteral("IEE2"), QStringLiteral("IEE3"),
                             QStringLiteral("IEE4")}},
                {QStringLiteral("people"),
                 QStringList{QStringLiteral("Ana"), QStringLiteral("Bia"), QStringLiteral("Caio")}},
            };
            const auto seriesValues = [&model](const qsizetype index) {
                return model.customSeries()
                    .value(QStringLiteral("series"))
                    .toList()
                    .value(index)
                    .toMap()
                    .value(QStringLiteral("values"))
                    .toList();
            };

            QVERIFY(model.requestCustomSeries(selection));
            QTRY_VERIFY_WITH_TIMEOUT(!model.loading() && !model.customSeries().isEmpty(), 1000);
            QCOMPARE(model.customSeries().value(QStringLiteral("categories")).toStringList(),
                     (QStringList{QStringLiteral("IEE2"), QStringLiteral("IEE3")}));
            QCOMPARE(model.customSeries().value(QStringLiteral("series")).toList().size(), 2);
            QCOMPARE(seriesValues(0), (QVariantList{3.0, QVariant{}}));
            QCOMPARE(seriesValues(1), (QVariantList{QVariant{}, 5.0}));

            selection.insert(QStringLiteral("includeEmptySelections"), true);
            QVERIFY(model.requestCustomSeries(selection));
            QTRY_COMPARE_WITH_TIMEOUT(
                model.customSeries().value(QStringLiteral("series")).toList().size(), 3, 1000);
            QCOMPARE(model.customSeries().value(QStringLiteral("categories")).toStringList(),
                     (QStringList{QStringLiteral("IEE2"), QStringLiteral("IEE3"),
                                  QStringLiteral("IEE4")}));
            QCOMPARE(seriesValues(0), (QVariantList{3.0, 0.0, 0.0}));
            QCOMPARE(seriesValues(2), (QVariantList{0.0, 0.0, 0.0}));
        }

        // Review 2026-12-07; fix not asked to the
        // owner: an unavailable stock result stays an unavailable chart with "Incluir pessoas sem
        // ocorrencias"; the areas are not read (the port refuses them without the projection, and
        // that error replaced the chart).
        void unavailableCustomSeriesWithEmptyPeopleReadsNoAreas() {
            auto port = std::make_shared<FunctionalAnalyticsPort>();
            port->seriesFunction = [](const AnalyticsRequest&, const std::stop_token&) {
                return AnalyticsSeriesResult{.complete = false,
                                             .unavailableReason = "projection is not ready"};
            };
            auto areaReads = std::make_shared<int>(0);
            port->areasFunction =
                [areaReads](const AnalyticsRequest&,
                            const std::stop_token&) -> std::vector<AnalyticsPoint> {
                ++*areaReads;
                throw std::runtime_error("projection is not ready");
            };
            ssa::presentation::ActivityAnalyticsViewModel model(serviceFor(port));
            const QVariantMap selection{
                {QStringLiteral("metric"), 1},
                {QStringLiteral("firstYear"), 2026},
                {QStringLiteral("firstWeek"), 1},
                {QStringLiteral("lastYear"), 2026},
                {QStringLiteral("lastWeek"), 13},
                {QStringLiteral("grain"), 0},
                {QStringLiteral("breakdownSector"), true},
                {QStringLiteral("breakdownPerson"), true},
                {QStringLiteral("personRole"), 2},
                {QStringLiteral("sectors"), QStringList{QStringLiteral("IEE2")}},
                {QStringLiteral("people"), QStringList{QStringLiteral("Ana")}},
                {QStringLiteral("includeEmptySelections"), true},
            };

            QVERIFY(model.requestCustomSeries(selection));
            QTRY_VERIFY_WITH_TIMEOUT(!model.loading() && !model.customSeries().isEmpty(), 1000);
            QCOMPARE(model.customSeries().value(QStringLiteral("available")).toBool(), false);
            QVERIFY2(model.errorMessage().isEmpty(), qPrintable(model.errorMessage()));
            QCOMPARE(*areaReads, 0);
        }

        // Review 2026-12-07; fix not asked to the
        // owner: a deadline chart over time does not seed people, so it reads no person areas;
        // over the whole period it does.
        void deadlineChartOverTimeReadsNoPersonAreas() {
            auto port = std::make_shared<FunctionalAnalyticsPort>();
            port->seriesFunction = [](const AnalyticsRequest&, const std::stop_token&) {
                return AnalyticsSeriesResult{};
            };
            auto areaReads = std::make_shared<std::atomic_int>(0);
            port->areasFunction = [areaReads](const AnalyticsRequest&, const std::stop_token&) {
                ++*areaReads;
                return std::vector<AnalyticsPoint>{};
            };
            ssa::presentation::ActivityAnalyticsViewModel model(serviceFor(port));
            QVariantMap selection{
                {QStringLiteral("metric"), 8},
                {QStringLiteral("firstYear"), 2026},
                {QStringLiteral("firstWeek"), 1},
                {QStringLiteral("lastYear"), 2026},
                {QStringLiteral("lastWeek"), 13},
                {QStringLiteral("grain"), 1},
                {QStringLiteral("breakdownSector"), true},
                {QStringLiteral("breakdownPerson"), true},
                {QStringLiteral("personRole"), 2},
                {QStringLiteral("sectors"), QStringList{QStringLiteral("IEE2")}},
                {QStringLiteral("people"), QStringList{QStringLiteral("Ana")}},
                {QStringLiteral("includeEmptySelections"), true},
                {QStringLiteral("warningWindowDays"), 30},
            };

            QVERIFY(model.requestCustomSeries(selection));
            QTRY_VERIFY_WITH_TIMEOUT(!model.loading() && !model.customSeries().isEmpty(), 1000);
            QVERIFY2(model.errorMessage().isEmpty(), qPrintable(model.errorMessage()));
            QCOMPARE(areaReads->load(), 0);

            selection.insert(QStringLiteral("grain"), 0);
            QVERIFY(model.requestCustomSeries(selection));
            QTRY_VERIFY_WITH_TIMEOUT(!model.loading(), 1000);
            QVERIFY2(model.errorMessage().isEmpty(), qPrintable(model.errorMessage()));
            QCOMPARE(areaReads->load(), 1);
        }

        // Control list item 8: SSAs per division in a state.
        void customSeriesSendsTheStateFilterAndNamesItInTheTitle() {
            struct Seen final {
                std::mutex mutex;
                std::vector<std::string> states;
            };
            const auto seen = std::make_shared<Seen>();
            auto port = std::make_shared<FunctionalAnalyticsPort>();
            port->seriesFunction = [seen](const AnalyticsRequest& request, const std::stop_token&) {
                const std::scoped_lock lock(seen->mutex);
                seen->states = request.states;
                return seriesResult(4, "SMIN");
            };
            ssa::presentation::ActivityAnalyticsViewModel model(serviceFor(port));
            QVariantMap selection{
                {QStringLiteral("metric"), 0},
                {QStringLiteral("firstYear"), 2026},
                {QStringLiteral("firstWeek"), 1},
                {QStringLiteral("lastYear"), 2026},
                {QStringLiteral("lastWeek"), 13},
                {QStringLiteral("grain"), 0},
                {QStringLiteral("breakdownDivision"), true},
                {QStringLiteral("personRole"), 2},
            };
            const QString plainTitle = model.customChartTitle(selection);
            QVERIFY(!plainTitle.contains(QStringLiteral("situa\u00E7\u00E3o")));

            selection.insert(QStringLiteral("states"),
                             QStringList{QStringLiteral("ADM"), QStringLiteral("AAD")});
            QCOMPARE(model.customChartTitle(selection),
                     plainTitle + QStringLiteral(" - situa\u00E7\u00E3o atual: ADM, AAD"));
            QVERIFY(model.requestCustomSeries(selection));
            QTRY_VERIFY_WITH_TIMEOUT(!model.loading() && !model.customSeries().isEmpty(), 1000);
            {
                const std::scoped_lock lock(seen->mutex);
                QVERIFY(seen->states == (std::vector<std::string>{"ADM", "AAD"}));
            }
            QCOMPARE(firstChartValue(model.customSeries()), 4.0);

            // A stock metric cannot filter by state: the failure is shown, not ignored.
            selection.insert(QStringLiteral("metric"), 6);
            QVERIFY(model.requestCustomSeries(selection));
            QTRY_VERIFY_WITH_TIMEOUT(!model.loading(), 1000);
            QVERIFY2(model.errorMessage().contains(QStringLiteral("filtro de situa\u00E7\u00E3o")),
                     qPrintable(model.errorMessage()));
        }

        // Owner log of 2026-12-03: every opening of the analysis window wrote four warnings of the
        // title, one per combo still without an index, and a shortcut that moved the period wrote
        // one more between its two fields.
        void customTitleOfASelectionThatIsNotWholeIsTheGeneralOneWithNoWarning() {
            ssa::presentation::ActivityAnalyticsViewModel model(
                serviceFor(std::make_shared<FunctionalAnalyticsPort>()));
            QTest::failOnWarning(QRegularExpression(QStringLiteral("customChartTitle")));
            const QString general = QStringLiteral("Resultado da an\u00E1lise customizada");
            QVariantMap selection{
                {QStringLiteral("metric"), -1},    {QStringLiteral("firstYear"), 2026},
                {QStringLiteral("firstWeek"), 45}, {QStringLiteral("lastYear"), 2026},
                {QStringLiteral("lastWeek"), 48},  {QStringLiteral("grain"), -1},
                {QStringLiteral("personRole"), 2},
            };
            QCOMPARE(model.customChartTitle(selection), general);

            // The first week already moved and the last one not yet. Owner 2026-12-08
            // (questionnaire item 5): the breakdown is three boxes, none of them invalid.
            selection.insert(QStringLiteral("metric"), 1);
            selection.insert(QStringLiteral("grain"), 0);
            selection.insert(QStringLiteral("breakdownDivision"), true);
            selection.insert(QStringLiteral("firstWeek"), 49);
            QCOMPARE(model.customChartTitle(selection), general);

            selection.insert(QStringLiteral("lastWeek"), 49);
            QCOMPARE(model.customChartTitle(selection),
                     QStringLiteral("SSAs executadas em 202649"));
        }

        // Owner 2026-12-01: the title is the metric and the period, and the legend shown apart
        // from the chart is A-Z by sector, by division or by name alone.
        void customTitleNamesMetricAndPeriodAndTheLegendSortsAToZ() {
            ssa::presentation::ActivityAnalyticsViewModel model(
                serviceFor(std::make_shared<FunctionalAnalyticsPort>()));
            QVariantMap selection{
                {QStringLiteral("metric"), 1},
                {QStringLiteral("firstYear"), 2026},
                {QStringLiteral("firstWeek"), 45},
                {QStringLiteral("lastYear"), 2026},
                {QStringLiteral("lastWeek"), 48},
                {QStringLiteral("grain"), 0},
                {QStringLiteral("breakdownSector"), true},
                {QStringLiteral("breakdownPerson"), true},
                {QStringLiteral("personRole"), 2},
            };
            QCOMPARE(model.customChartTitle(selection),
                     QStringLiteral("SSAs executadas de 202645 a 202648"));
            selection.insert(QStringLiteral("firstWeek"), 48);
            QCOMPARE(model.customChartTitle(selection),
                     QStringLiteral("SSAs executadas em 202648"));

            const auto entry = [](const QString& name, const QString& sector) {
                return QVariant{QVariantMap{{QStringLiteral("name"), name},
                                            {QStringLiteral("sector"), sector}}};
            };
            const auto names = [](const QVariantList& entries) {
                QStringList result;
                for (const auto& item : entries) {
                    result.push_back(item.toMap().value(QStringLiteral("name")).toString());
                }
                return result;
            };
            // Whole period: plain people. IEE is SMIN, IEQ is SMIE and MEL is SMME.
            const QVariantList people{entry(QStringLiteral("Zeca"), QStringLiteral("IEE3")),
                                      entry(QStringLiteral("ana"), QStringLiteral("MEL1")),
                                      entry(QStringLiteral("Bia"), QStringLiteral("IEQ1"))};
            // Owner 2026-12-08 (questionnaire item 5): the boxes Setor and Pessoa of the request.
            const QVariantMap sectorPerson{{QStringLiteral("breakdownSector"), true},
                                           {QStringLiteral("breakdownPerson"), true}};
            QCOMPARE(names(model.sortedLegendEntries(people, 0, sectorPerson)),
                     (QStringList{QStringLiteral("Zeca"), QStringLiteral("Bia"),
                                  QStringLiteral("ana")}));
            QCOMPARE(names(model.sortedLegendEntries(people, 1, sectorPerson)),
                     (QStringList{QStringLiteral("Bia"), QStringLiteral("Zeca"),
                                  QStringLiteral("ana")}));
            QCOMPARE(names(model.sortedLegendEntries(people, 2, sectorPerson)),
                     (QStringList{QStringLiteral("ana"), QStringLiteral("Bia"),
                                  QStringLiteral("Zeca")}));
            // Over time the series carry their sector: "sector / person".
            const QVariantList overTime{entry(QStringLiteral("MEL1 / ana"), {}),
                                        entry(QStringLiteral("IEE3 / Zeca"), {})};
            QCOMPARE(names(model.sortedLegendEntries(overTime, 0, sectorPerson)),
                     (QStringList{QStringLiteral("IEE3 / Zeca"), QStringLiteral("MEL1 / ana")}));
            QCOMPARE(names(model.sortedLegendEntries(overTime, 2, sectorPerson)),
                     (QStringList{QStringLiteral("MEL1 / ana"), QStringLiteral("IEE3 / Zeca")}));
        }

        // Review 2026-12-01: a person with no SSAs (no sector) went to the top of the legend.
        void legendPutsPeopleWithoutSectorLast() {
            ssa::presentation::ActivityAnalyticsViewModel model(
                serviceFor(std::make_shared<FunctionalAnalyticsPort>()));
            const QVariantList people{
                QVariantMap{{QStringLiteral("name"), QStringLiteral("Ana")},
                            {QStringLiteral("sector"), QString{}}},
                QVariantMap{{QStringLiteral("name"), QStringLiteral("Bia")},
                            {QStringLiteral("sector"), QStringLiteral("MEL1")}},
            };
            const QVariantMap sectorPerson{{QStringLiteral("breakdownSector"), true},
                                           {QStringLiteral("breakdownPerson"), true}};
            for (const int order : {0, 1}) {
                const auto sorted = model.sortedLegendEntries(people, order, sectorPerson);
                QCOMPARE(sorted.at(0).toMap().value(QStringLiteral("name")).toString(),
                         QStringLiteral("Bia"));
                QCOMPARE(sorted.at(1).toMap().value(QStringLiteral("name")).toString(),
                         QStringLiteral("Ana"));
            }
        }

        // Owner 2026-12-08 (questionnaire item 9): "Tentar de novo" only after a cancel or a
        // failure. Assumed reading: each kind of request keeps its own status, so the form shows
        // "Tentar de novo" only for the lists that were canceled or failed, and a chart failure
        // does not touch the lists.
        void requestStatusIsKeptPerKind() {
            struct Gate final {
                std::atomic_int calls{0};
                std::atomic_bool firstStarted{false};
            };
            const auto gate = std::make_shared<Gate>();
            auto port = std::make_shared<FunctionalAnalyticsPort>();
            port->dimensionFunction =
                [gate](const AnalyticsRequest&,
                       const std::stop_token& token) -> AnalyticsDimensionValues {
                if (++gate->calls == 1) {
                    gate->firstStarted = true;
                    while (!token.stop_requested()) {
                        QThread::msleep(1);
                    }
                    throw std::system_error(std::make_error_code(std::errc::operation_canceled));
                }
                return AnalyticsDimensionValues{.divisions = {"DIV"}};
            };
            port->seriesFunction = [](const AnalyticsRequest&,
                                      const std::stop_token&) -> AnalyticsSeriesResult {
                throw std::runtime_error("series failed");
            };
            ssa::presentation::ActivityAnalyticsViewModel model(serviceFor(port));
            const QVariantMap selection{
                {QStringLiteral("metric"), 1},     {QStringLiteral("firstYear"), 2026},
                {QStringLiteral("firstWeek"), 1},  {QStringLiteral("lastYear"), 2026},
                {QStringLiteral("lastWeek"), 13},  {QStringLiteral("grain"), 0},
                {QStringLiteral("personRole"), 2},
            };
            const QString idle = QStringLiteral("idle");
            QCOMPARE(model.dimensionValuesStatus(), idle);
            QCOMPARE(model.customSeriesStatus(), idle);

            QVERIFY(model.requestDimensionValues(selection));
            QCOMPARE(model.dimensionValuesStatus(), QStringLiteral("loading"));
            QCOMPARE(model.customSeriesStatus(), idle);
            QTRY_VERIFY_WITH_TIMEOUT(gate->firstStarted.load(), 1000);
            model.cancel();
            QTRY_COMPARE_WITH_TIMEOUT(model.dimensionValuesStatus(), QStringLiteral("canceled"),
                                      1000);
            QCOMPARE(model.customSeriesStatus(), idle);

            QVERIFY(model.requestDimensionValues(selection));
            QTRY_COMPARE_WITH_TIMEOUT(model.dimensionValuesStatus(), QStringLiteral("ready"), 1000);

            QVERIFY(model.requestCustomSeries(selection));
            QTRY_COMPARE_WITH_TIMEOUT(model.customSeriesStatus(), QStringLiteral("failed"), 1000);
            QCOMPARE(model.dimensionValuesStatus(), QStringLiteral("ready"));

            model.clearCustomSeries();
            QCOMPARE(model.customSeriesStatus(), idle);
            QCOMPARE(model.dimensionValuesStatus(), QStringLiteral("ready"));
        }

        // Review R4 2026-12-09 (finding 10): owner item 9 names a failure too; a failed read of
        // the lists ends "failed", the status the form answers with "Tentar de novo".
        void dimensionValuesFailureEndsFailed() {
            auto port = std::make_shared<FunctionalAnalyticsPort>();
            port->dimensionFunction = [](const AnalyticsRequest&,
                                         const std::stop_token&) -> AnalyticsDimensionValues {
                throw std::runtime_error("lists failed");
            };
            ssa::presentation::ActivityAnalyticsViewModel model(serviceFor(port));
            const QVariantMap selection{
                {QStringLiteral("metric"), 1},     {QStringLiteral("firstYear"), 2026},
                {QStringLiteral("firstWeek"), 1},  {QStringLiteral("lastYear"), 2026},
                {QStringLiteral("lastWeek"), 13},  {QStringLiteral("grain"), 0},
                {QStringLiteral("personRole"), 2},
            };
            QVERIFY(model.requestDimensionValues(selection));
            QTRY_COMPARE_WITH_TIMEOUT(model.dimensionValuesStatus(), QStringLiteral("failed"),
                                      1000);
            QCOMPARE(model.customSeriesStatus(), QStringLiteral("idle"));
        }

        // Owner 2026-12-08 (questionnaire item 5): the three boxes reach the port as one
        // breakdown. Design recommendation, pending owner questionnaire B-Q2: no box checked is
        // the total.
        void customSeriesSendsTheThreeBoxes() {
            struct Seen final {
                std::mutex mutex;
                std::vector<ssa::domain::Breakdown> breakdowns;
            };
            const auto seen = std::make_shared<Seen>();
            auto port = std::make_shared<FunctionalAnalyticsPort>();
            port->seriesFunction = [seen](const AnalyticsRequest& request, const std::stop_token&) {
                const std::scoped_lock lock(seen->mutex);
                seen->breakdowns.push_back(request.breakdown);
                return seriesResult(1);
            };
            ssa::presentation::ActivityAnalyticsViewModel model(serviceFor(port));
            QVariantMap selection{
                {QStringLiteral("metric"), 1},     {QStringLiteral("firstYear"), 2026},
                {QStringLiteral("firstWeek"), 1},  {QStringLiteral("lastYear"), 2026},
                {QStringLiteral("lastWeek"), 13},  {QStringLiteral("grain"), 0},
                {QStringLiteral("personRole"), 2},
            };
            QVERIFY(model.requestCustomSeries(selection));
            QTRY_VERIFY_WITH_TIMEOUT(!model.loading(), 1000);
            selection.insert(QStringLiteral("breakdownDivision"), true);
            selection.insert(QStringLiteral("breakdownSector"), true);
            QVERIFY(model.requestCustomSeries(selection));
            QTRY_VERIFY_WITH_TIMEOUT(!model.loading(), 1000);
            const std::scoped_lock lock(seen->mutex);
            QVERIFY(seen->breakdowns ==
                    (std::vector<ssa::domain::Breakdown>{ssa::domain::Breakdown::Total,
                                                         ssa::domain::Breakdown::DivisionSector}));
        }

        // Owner 2026-12-08 (questionnaire item 5): three boxes. Design recommendation, pending
        // owner questionnaire B-Q1: a series name has one part per checked box, division, sector
        // and person; the legend sorts by the sector part, by the division part or by the person.
        void legendSortsSeriesOfTheThreeBoxes() {
            ssa::presentation::ActivityAnalyticsViewModel model(
                serviceFor(std::make_shared<FunctionalAnalyticsPort>()));
            const auto names = [](const QVariantList& entries) {
                QStringList result;
                for (const auto& item : entries) {
                    result.push_back(item.toMap().value(QStringLiteral("name")).toString());
                }
                return result;
            };
            const auto entry = [](const QString& name) {
                return QVariant{QVariantMap{{QStringLiteral("name"), name}}};
            };
            const QVariantMap allBoxes{{QStringLiteral("breakdownDivision"), true},
                                       {QStringLiteral("breakdownSector"), true},
                                       {QStringLiteral("breakdownPerson"), true}};
            const QVariantList series{entry(QStringLiteral("SMME / MEL1 / Ana")),
                                      entry(QStringLiteral("SMIN / IEE3 / Zeca")),
                                      entry(QStringLiteral("SMIE / IEQ1 / Bia"))};
            QCOMPARE(names(model.sortedLegendEntries(series, 0, allBoxes)),
                     (QStringList{QStringLiteral("SMIN / IEE3 / Zeca"),
                                  QStringLiteral("SMIE / IEQ1 / Bia"),
                                  QStringLiteral("SMME / MEL1 / Ana")}));
            QCOMPARE(names(model.sortedLegendEntries(series, 1, allBoxes)),
                     (QStringList{QStringLiteral("SMIE / IEQ1 / Bia"),
                                  QStringLiteral("SMIN / IEE3 / Zeca"),
                                  QStringLiteral("SMME / MEL1 / Ana")}));
            QCOMPARE(names(model.sortedLegendEntries(series, 2, allBoxes)),
                     (QStringList{QStringLiteral("SMME / MEL1 / Ana"),
                                  QStringLiteral("SMIE / IEQ1 / Bia"),
                                  QStringLiteral("SMIN / IEE3 / Zeca")}));
            // Division and person: the division is the first part.
            const QVariantMap divisionPerson{{QStringLiteral("breakdownDivision"), true},
                                             {QStringLiteral("breakdownPerson"), true}};
            const QVariantList byDivision{entry(QStringLiteral("SMME / Ana")),
                                          entry(QStringLiteral("SMIE / Bia"))};
            QCOMPARE(names(model.sortedLegendEntries(byDivision, 1, divisionPerson)),
                     (QStringList{QStringLiteral("SMIE / Bia"), QStringLiteral("SMME / Ana")}));
        }

        void stateOptionsListEveryCatalogSituationWithItsDescription() {
            // Owner item 8 (a): the state filter offers the 26 codes of the domain catalog.
            const auto codes = ssa::domain::ColumnCatalog::statusShortcutCodes();
            const auto options = ssa::presentation::ActivityAnalyticsViewModel::stateOptions();
            QCOMPARE(options.size(), static_cast<qsizetype>(codes.size()));
            QCOMPARE(options.size(), 26);
            for (qsizetype index = 0; index < options.size(); ++index) {
                const auto option = options.at(index).toMap();
                const auto& status = codes[static_cast<std::size_t>(index)];
                QCOMPARE(option.value(QStringLiteral("code")).toString().toStdString(),
                         std::string{status.code});
                QCOMPARE(option.value(QStringLiteral("description")).toString().toStdString(),
                         std::string{status.description});
            }
        }

        void quickReportDefaultScopeIsTheOwnerDivisionAndSector() {
            // Owner 2026-12-01 (P141 b): "o padrao SMIN.DT / IEE3"; SMIN is the division the
            // analysis already gives to the IEE sectors.
            using ssa::presentation::ActivityAnalyticsViewModel;
            QCOMPARE(ActivityAnalyticsViewModel::quickReportDefaultDivision(),
                     QStringLiteral("SMIN"));
            QCOMPARE(ActivityAnalyticsViewModel::quickReportDefaultSector(),
                     QStringLiteral("IEE3"));
            const auto prefix =
                std::ranges::find(ssa::domain::kDivisionPrefixes, std::string_view{"IEE"},
                                  &ssa::domain::DivisionPrefix::prefix);
            QVERIFY(prefix != ssa::domain::kDivisionPrefixes.end());
            QCOMPARE(std::string{prefix->division}, std::string{"SMIN"});
        }

        // Owner 2026-12-04 (P148 o7): the startup preparation of the analytics runs on a
        // worker; the view model is ready only after it, and a failure keeps it not ready
        // (closed for the session, as before) with the cause logged. Review of lot 3: it has
        // nothing to cancel, so it is not an active operation; the exit waits for it through
        // backgroundTasksRunning().
        void preparationRunsOffTheGuiThreadAndGatesReady() {
            using ssa::presentation::ActivityAnalyticsViewModel;
            const ActivityAnalyticsViewModel plain(
                serviceFor(std::make_shared<FunctionalAnalyticsPort>()));
            QVERIFY(plain.ready());
            QVERIFY(!plain.hasActiveOperations());

            struct Gate final {
                std::atomic<QThread*> thread{nullptr};
                std::atomic_bool release{false};
            };
            const auto gate = std::make_shared<Gate>();
            const ReleaseOnExit releasePreparation{gate->release};
            const auto preparation = std::make_shared<FunctionalPreparationPort>();
            preparation->prepareFunction = [gate] {
                gate->thread = QThread::currentThread();
                while (!gate->release.load()) {
                    QThread::msleep(1);
                }
            };
            ActivityAnalyticsViewModel model(std::make_shared<ActivityAnalyticsService>(
                std::make_shared<FunctionalAnalyticsPort>(), nullptr, preparation));
            QSignalSpy ready(&model, &ActivityAnalyticsViewModel::readyChanged);
            QVERIFY(!model.ready());
            QVERIFY(!model.hasActiveOperations());
            QVERIFY(ssa::presentation::backgroundTasksRunning() > 0);
            QTRY_VERIFY_WITH_TIMEOUT(gate->thread.load() != nullptr, 1000);
            QVERIFY(gate->thread.load() != QThread::currentThread());
            gate->release = true;
            QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 1, 1000);
            QVERIFY(model.ready());
            QVERIFY(!model.hasActiveOperations());

            const auto failing = std::make_shared<FunctionalPreparationPort>();
            failing->prepareFunction = [] { throw std::runtime_error("sidecar is partial"); };
            QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral(
                                                   "Activity analytics unavailable:.*partial")));
            ActivityAnalyticsViewModel unavailable(std::make_shared<ActivityAnalyticsService>(
                std::make_shared<FunctionalAnalyticsPort>(), nullptr, failing));
            QSignalSpy unavailableReady(&unavailable, &ActivityAnalyticsViewModel::readyChanged);
            QTRY_COMPARE_WITH_TIMEOUT(unavailableReady.count(), 1, 1000);
            QVERIFY(!unavailable.ready());
            QVERIFY(!unavailable.hasActiveOperations());
        }

        // Stress test 2026-12-10: a preparation that found the database in use keeps the
        // analytics closed only until the Analises menu opens again; retryPreparation() then runs
        // it once more on a worker. A failure stays final for the session, as before.
        void preparationFoundInUseRunsAgainOnRetry() {
            using ssa::presentation::ActivityAnalyticsViewModel;
            const auto calls = std::make_shared<std::atomic_int>(0);
            const auto inUseOnce = std::make_shared<FunctionalPreparationPort>();
            inUseOnce->finished = [calls] { return ++*calls > 1; };
            ActivityAnalyticsViewModel model(std::make_shared<ActivityAnalyticsService>(
                std::make_shared<FunctionalAnalyticsPort>(), nullptr, inUseOnce));
            QSignalSpy ready(&model, &ActivityAnalyticsViewModel::readyChanged);
            QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 1, 1000);
            QVERIFY(!model.ready());

            model.retryPreparation();
            QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 2, 1000);
            QVERIFY(model.ready());
            model.retryPreparation();
            QTest::qWait(50);
            QCOMPARE(calls->load(), 2);
            QCOMPARE(ready.count(), 2);

            const auto failures = std::make_shared<std::atomic_int>(0);
            const auto failing = std::make_shared<FunctionalPreparationPort>();
            failing->prepareFunction = [failures] {
                ++*failures;
                throw std::runtime_error("sidecar is partial");
            };
            QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral(
                                                   "Activity analytics unavailable:.*partial")));
            ActivityAnalyticsViewModel unavailable(std::make_shared<ActivityAnalyticsService>(
                std::make_shared<FunctionalAnalyticsPort>(), nullptr, failing));
            QSignalSpy unavailableReady(&unavailable, &ActivityAnalyticsViewModel::readyChanged);
            QTRY_COMPARE_WITH_TIMEOUT(unavailableReady.count(), 1, 1000);
            unavailable.retryPreparation();
            QTest::qWait(50);
            QCOMPARE(failures->load(), 1);
            QCOMPARE(unavailableReady.count(), 1);
            QVERIFY(!unavailable.ready());
        }

        // Audit 2026-12-10, item 4: the preparation got a token nothing could stop, so a retry
        // waiting for the lock (up to 5 s plus the 3 s busy wait) held Cancel All and the exit.
        // Cancel stops it; a stopped preparation is no failure (nothing in the log says the
        // analytics are unavailable), the Analises menu runs it again.
        void cancelStopsThePreparationAndTheMenuRunsItAgain() {
            using ssa::presentation::ActivityAnalyticsViewModel;
            QTest::failOnWarning(
                QRegularExpression(QStringLiteral("Activity analytics unavailable")));
            const auto calls = std::make_shared<std::atomic_int>(0);
            ActivityAnalyticsViewModel model(std::make_shared<ActivityAnalyticsService>(
                std::make_shared<FunctionalAnalyticsPort>(), nullptr,
                preparationWaitingForAStop(calls)));
            QSignalSpy ready(&model, &ActivityAnalyticsViewModel::readyChanged);
            QTRY_COMPARE_WITH_TIMEOUT(calls->load(), 1, 1000);

            model.cancel();
            QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 1, 1000);
            QVERIFY(!model.ready());

            model.retryPreparation();
            QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 2, 1000);
            QVERIFY(model.ready());
            QCOMPARE(calls->load(), 2);
        }

        // Audit 2026-12-10, item 4: a view model destroyed while its preparation waits stops it,
        // so the worker the exit drain counts (backgroundTasksRunning) ends at once.
        void destroyedViewModelStopsItsPreparation() {
            using ssa::presentation::ActivityAnalyticsViewModel;
            QTest::failOnWarning(
                QRegularExpression(QStringLiteral("Activity analytics unavailable")));
            const auto running = ssa::presentation::backgroundTasksRunning().load();
            const auto calls = std::make_shared<std::atomic_int>(0);
            {
                const ActivityAnalyticsViewModel model(std::make_shared<ActivityAnalyticsService>(
                    std::make_shared<FunctionalAnalyticsPort>(), nullptr,
                    preparationWaitingForAStop(calls)));
                QTRY_COMPARE_WITH_TIMEOUT(calls->load(), 1, 1000);
            }
            QTRY_COMPARE_WITH_TIMEOUT(ssa::presentation::backgroundTasksRunning().load(), running,
                                      1000);
        }

        // Audit 2026-12-10, item 4: the exit stops the preparation and starts no other one,
        // also when the Analises menu opens while the program closes.
        void shutdownStopsThePreparationAndStartsNoOther() {
            using ssa::presentation::ActivityAnalyticsViewModel;
            QTest::failOnWarning(
                QRegularExpression(QStringLiteral("Activity analytics unavailable")));
            const auto calls = std::make_shared<std::atomic_int>(0);
            ActivityAnalyticsViewModel model(std::make_shared<ActivityAnalyticsService>(
                std::make_shared<FunctionalAnalyticsPort>(), nullptr,
                preparationWaitingForAStop(calls)));
            QSignalSpy ready(&model, &ActivityAnalyticsViewModel::readyChanged);
            QTRY_COMPARE_WITH_TIMEOUT(calls->load(), 1, 1000);

            model.shutdown();
            QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 1, 1000);
            model.retryPreparation();
            QTest::qWait(50);
            QCOMPARE(calls->load(), 1);
            QVERIFY(!model.ready());
        }

        // External review 2026-12-28: a chart asked while the program closes held the exit.
        void aRequestAfterTheShutdownDoesNotStart() {
            const auto calls = std::make_shared<std::atomic_int>(0);
            const auto port = std::make_shared<FunctionalAnalyticsPort>();
            port->seriesFunction = [calls](const AnalyticsRequest& request,
                                           const std::stop_token&) {
                ++*calls;
                return dashboardSeriesResult(request, 1);
            };
            ssa::presentation::ActivityAnalyticsViewModel model(serviceFor(port));
            model.shutdown();
            model.requestDashboard({{QStringLiteral("reportFirstYear"), 2026},
                                    {QStringLiteral("reportFirstWeek"), 1},
                                    {QStringLiteral("reportLastYear"), 2026},
                                    {QStringLiteral("reportLastWeek"), 13},
                                    {QStringLiteral("warningWindowDays"), 30}});
            QVERIFY(!model.hasActiveOperations());
            QTest::qWait(50);
            QCOMPARE(calls->load(), 0);
        }

        // Review of the audit fixes 2026-12-10 (item A): a real failure that ends while Cancel All
        // is pressed stays a failure, closed for the session as before; only a preparation that
        // was itself stopped (operation_canceled) runs again from the menu.
        void aFailureEndingDuringCancelIsNotRetried() {
            using ssa::presentation::ActivityAnalyticsViewModel;
            const auto calls = std::make_shared<std::atomic_int>(0);
            const auto failing = std::make_shared<FunctionalPreparationPort>();
            failing->stoppableFunction = [calls](const std::stop_token& stopToken) {
                ++*calls;
                QElapsedTimer waited;
                waited.start();
                while (!stopToken.stop_requested() && waited.elapsed() < 10'000) {
                    QThread::msleep(1);
                }
                throw std::runtime_error("sidecar is partial");
            };
            ActivityAnalyticsViewModel model(std::make_shared<ActivityAnalyticsService>(
                std::make_shared<FunctionalAnalyticsPort>(), nullptr, failing));
            QSignalSpy ready(&model, &ActivityAnalyticsViewModel::readyChanged);
            QTRY_COMPARE_WITH_TIMEOUT(calls->load(), 1, 1000);
            QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral(
                                                   "Activity analytics unavailable:.*partial")));

            model.cancel();
            QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 1, 1000);
            model.retryPreparation();
            QTest::qWait(50);
            QCOMPARE(calls->load(), 1);
            QVERIFY(!model.ready());
        }
    };

} // namespace

QTEST_GUILESS_MAIN(ActivityAnalyticsViewModelTest)

#include "ActivityAnalyticsViewModelTest.moc"
