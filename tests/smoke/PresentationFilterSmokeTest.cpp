// QtTest smoke tests of presentation filters: macro report, history and undo, cell filters.
#include "AdvancedTextFilterTestSupport.h"
#include "PresentationSmokeFakes.h"

#include "ports/IExecutadasReportPort.h"
#include "ports/OperationError.h"
#include "presentation/AdvancedDerivationFilterViewModel.h"
#include "presentation/AdvancedMacroFilterViewModel.h"
#include "presentation/AdvancedTextFilterViewModel.h"
#include "presentation/AdvancedWeekFilterViewModel.h"
#include "presentation/ExportViewModel.h"
#include "presentation/FilterPanelAdvancedViewModel.h"
#include "presentation/FilterPanelDistinctValueFetcher.h"
#include "presentation/FilterPanelDistinctValueRequestBuilder.h"
#include "presentation/FilterPanelViewModel.h"
#include "presentation/FilterPreferencesNormalizer.h"
#include "presentation/MainViewModel.h"
#include "presentation/PageQueryCoordinator.h"
#include "presentation/SearchViewModel.h"
#include "presentation/SsaColumnDisplayCatalog.h"
#include "presentation/SsaTableModel.h"
#include "presentation/WorkflowCommandRunner.h"
#include "query/SsaQueryService.h"

#include <QAbstractItemModel>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QObject>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QString>
#include <QThreadPool>
#include <QVariantMap>
#include <QtTest>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <semaphore>
#include <set>
#include <string>
#include <system_error>
#include <thread>
#include <tuple>

namespace {

    using ssa::tests::presentation_smoke::activeFilterEntry;
    using ssa::tests::presentation_smoke::CapturingExportPort;
    using ssa::tests::presentation_smoke::CapturingImportPort;
    using ssa::tests::presentation_smoke::FakeCommands;
    using ssa::tests::presentation_smoke::FakeFilterPresetStore;
    using ssa::tests::presentation_smoke::FakePreferences;
    using ssa::tests::presentation_smoke::FakeRepository;

    class FailSecondPageRepository final : public ssa::ports::ISsaRepository {
      public:
        explicit FailSecondPageRepository(const bool genericFailure = false)
            : genericFailure_(genericFailure) {}

        ssa::domain::SsaPageResult page(const ssa::domain::SsaPageRequest& request,
                                        std::stop_token = {}) const override {
            const std::scoped_lock lock(mutex_);
            requests_.push_back(request);
            if (requests_.size() == 2) {
                if (genericFailure_) {
                    throw std::runtime_error("filter B path=/tmp/private.sqlite rc=11");
                }
                throw ssa::ports::OperationError("Falha ao acessar o banco de dados",
                                                 "filter B failed rc=11");
            }
            const auto description = request.searchText.empty() ? "Inicial" : request.searchText;
            return {{ssa::domain::SsaRecord{{{"numero_ssa", "202500001"},
                                             {"situacao", "APV"},
                                             {"descricao_ssa", description}}}},
                    1,
                    request.pageIndex,
                    request.pageSize};
        }

        std::size_t count(const ssa::domain::SsaPageRequest&, std::stop_token = {}) const override {
            return 1;
        }

        std::optional<ssa::domain::SsaRecord>
        recordBySsaNumber(const ssa::domain::SsaNumber&, std::stop_token = {}) const override {
            return std::nullopt;
        }

        std::vector<ssa::domain::SsaDerivadaEntry>
        derivadasDiretas(const ssa::domain::SsaNumber&, std::stop_token = {}) const override {
            return {};
        }

        std::vector<std::string> distinctValues(const ssa::domain::DistinctValuesRequest&,
                                                std::stop_token = {}) const override {
            return {};
        }

        std::size_t maxValueLength(std::string_view, std::stop_token = {}) const override {
            return 0;
        }

        ssa::ports::SsaReadResult readAll(const ssa::domain::SsaPageRequest&,
                                          ssa::ports::SsaRecordConsumer,
                                          std::stop_token = {}) const override {
            return {};
        }

        [[nodiscard]] std::vector<ssa::domain::SsaPageRequest> requests() const {
            const std::scoped_lock lock(mutex_);
            return requests_;
        }

      private:
        bool genericFailure_{false};
        mutable std::mutex mutex_;
        mutable std::vector<ssa::domain::SsaPageRequest> requests_;
    };

    class MutableDistinctRepository final : public ssa::ports::ISsaRepository {
      public:
        ssa::domain::SsaPageResult page(const ssa::domain::SsaPageRequest& request,
                                        std::stop_token = {}) const override {
            return {{}, 0, request.pageIndex, request.pageSize};
        }

        std::size_t count(const ssa::domain::SsaPageRequest&, std::stop_token = {}) const override {
            return 0;
        }

        std::optional<ssa::domain::SsaRecord>
        recordBySsaNumber(const ssa::domain::SsaNumber&, std::stop_token = {}) const override {
            return std::nullopt;
        }

        std::vector<ssa::domain::SsaDerivadaEntry>
        derivadasDiretas(const ssa::domain::SsaNumber&, std::stop_token = {}) const override {
            return {};
        }

        std::vector<std::string> distinctValues(const ssa::domain::DistinctValuesRequest& request,
                                                std::stop_token = {}) const override {
            const std::scoped_lock lock(mutex_);
            if (request.columnKey == "setor_executor" &&
                request.limit == ssa::domain::kDefaultDistinctValuesLimit) {
                ++quickSectorRequests_;
                if (failedQuickSectorRequestsRemaining_ > 0) {
                    --failedQuickSectorRequestsRemaining_;
                    throw std::runtime_error("quick sector failed once");
                }
                return {"MEG2", "MAM2"};
            }
            if (request.limit != ssa::presentation::kAdvancedDistinctValuesLimit ||
                request.columnKey != "situacao") {
                return {};
            }
            ++advancedRequests_;
            if (failedRequestsRemaining_ > 0) {
                --failedRequestsRemaining_;
                throw std::runtime_error("distinct failed once");
            }
            return values_;
        }

        std::size_t maxValueLength(std::string_view, std::stop_token = {}) const override {
            const std::scoped_lock lock(mutex_);
            std::size_t maximum = 0;
            for (const auto& value : values_) {
                maximum = (std::max)(maximum, value.size());
            }
            return maximum;
        }

        ssa::ports::SsaReadResult readAll(const ssa::domain::SsaPageRequest&,
                                          ssa::ports::SsaRecordConsumer,
                                          std::stop_token = {}) const override {
            return {};
        }

        void setValues(std::vector<std::string> values) {
            const std::scoped_lock lock(mutex_);
            values_ = std::move(values);
        }

        [[nodiscard]] int advancedRequests() const {
            const std::scoped_lock lock(mutex_);
            return advancedRequests_;
        }

        [[nodiscard]] int quickSectorRequests() const {
            const std::scoped_lock lock(mutex_);
            return quickSectorRequests_;
        }

      private:
        mutable std::mutex mutex_;
        mutable std::vector<std::string> values_{"A", "Longest"};
        mutable int failedRequestsRemaining_{0};
        mutable int advancedRequests_{0};
        mutable int failedQuickSectorRequestsRemaining_{0};
        mutable int quickSectorRequests_{0};
    };

    class BlockingMacroReportRepository final : public ssa::ports::ISsaRepository,
                                                public ssa::ports::IExecutadasReportPort {
      public:
        ssa::domain::SsaPageResult page(const ssa::domain::SsaPageRequest& request,
                                        std::stop_token = {}) const override {
            return {{}, 0, request.pageIndex, request.pageSize};
        }

        std::size_t count(const ssa::domain::SsaPageRequest&, std::stop_token = {}) const override {
            return 0;
        }

        std::optional<ssa::domain::SsaRecord>
        recordBySsaNumber(const ssa::domain::SsaNumber&, std::stop_token = {}) const override {
            return std::nullopt;
        }

        std::vector<ssa::domain::SsaDerivadaEntry>
        derivadasDiretas(const ssa::domain::SsaNumber&, std::stop_token = {}) const override {
            return {};
        }

        std::vector<std::string> distinctValues(const ssa::domain::DistinctValuesRequest&,
                                                std::stop_token = {}) const override {
            return {};
        }

        std::size_t maxValueLength(std::string_view, std::stop_token = {}) const override {
            return 0;
        }

        ssa::ports::SsaReadResult readAll(const ssa::domain::SsaPageRequest& request,
                                          ssa::ports::SsaRecordConsumer consume,
                                          const std::stop_token stopToken = {}) const override {
            const int call = calls_.fetch_add(1, std::memory_order_acq_rel);
            {
                const std::scoped_lock lock(mutex_);
                requests_.push_back(request);
            }
            if (call == 0) {
                firstStarted_.store(true, std::memory_order_release);
                {
                    std::unique_lock lock(firstGateMutex_);
                    const bool released = firstGateCondition_.wait_for(
                        lock, stopToken, std::chrono::seconds{2}, [] { return false; });
                    if (!released && !stopToken.stop_requested()) {
                        firstStopWaitTimedOut_.store(true, std::memory_order_release);
                    }
                }
                firstStopObserved_.store(stopToken.stop_requested(), std::memory_order_release);
                if (!firstTerminalRelease_.try_acquire_for(std::chrono::seconds{2})) {
                    firstGateTimedOut_.store(true, std::memory_order_release);
                }
                firstFinished_.store(true, std::memory_order_release);
                if (stopToken.stop_requested()) {
                    throw std::system_error(std::make_error_code(std::errc::operation_canceled));
                }
            } else {
                secondStarted_.store(true, std::memory_order_release);
            }
            const ssa::domain::SsaRecord record{{{"numero_ssa", "202600001"},
                                                 {"setor_executor", "MEG2"},
                                                 {"semana_executada", "202601"},
                                                 {"responsavel_execucao", "ANA"}}};
            if (const auto error = consume(record); error.has_value()) {
                return {0, *error};
            }
            return {1, {}};
        }

        std::vector<ssa::domain::SsaExecutadasReportRow>
        executadasReport(const ssa::domain::SsaPageRequest& request, const bool byDivision,
                         const std::stop_token stopToken = {}) const override {
            std::map<std::tuple<std::string, std::string, std::string>, std::set<std::string>>
                grouped;
            const auto result = readAll(
                request,
                [&](const ssa::domain::SsaRecord& record) {
                    const auto sector = std::string{record.valueOf("setor_executor")};
                    const auto week = std::string{record.valueOf("semana_executada")};
                    const auto personValue = std::string{record.valueOf("responsavel_execucao")};
                    const auto person = personValue.empty() ? std::string{"-"} : personValue;
                    if (sector.empty() || week.empty() || record.valueOf("numero_ssa").empty()) {
                        return std::optional<std::string>{};
                    }
                    const auto group = byDivision ? sector.substr(0, 3) : sector;
                    grouped[{group, week, person}].insert(
                        std::string{record.valueOf("numero_ssa")});
                    return std::optional<std::string>{};
                },
                stopToken);
            if (!result.ok()) {
                throw std::runtime_error(result.error);
            }
            std::vector<ssa::domain::SsaExecutadasReportRow> rows;
            rows.reserve(grouped.size());
            for (const auto& [key, numbers] : grouped) {
                rows.push_back({std::get<0>(key), std::get<1>(key), std::get<2>(key),
                                static_cast<int>(numbers.size())});
            }
            return rows;
        }

        [[nodiscard]] bool firstStarted() const {
            return firstStarted_.load(std::memory_order_acquire);
        }

        [[nodiscard]] bool firstFinished() const {
            return firstFinished_.load(std::memory_order_acquire);
        }

        void releaseFirstTerminal() const {
            firstTerminalRelease_.release();
        }

        [[nodiscard]] bool firstStopObserved() const {
            return firstStopObserved_.load(std::memory_order_acquire);
        }

        [[nodiscard]] bool firstGateTimedOut() const {
            return firstGateTimedOut_.load(std::memory_order_acquire);
        }

        [[nodiscard]] bool firstStopWaitTimedOut() const {
            return firstStopWaitTimedOut_.load(std::memory_order_acquire);
        }

        [[nodiscard]] bool secondStarted() const {
            return secondStarted_.load(std::memory_order_acquire);
        }

        [[nodiscard]] std::vector<ssa::domain::SsaPageRequest> requests() const {
            const std::scoped_lock lock(mutex_);
            return requests_;
        }

      private:
        mutable std::atomic_int calls_{0};
        mutable std::atomic_bool firstStarted_{false};
        mutable std::atomic_bool firstFinished_{false};
        mutable std::atomic_bool firstStopObserved_{false};
        mutable std::atomic_bool firstGateTimedOut_{false};
        mutable std::atomic_bool firstStopWaitTimedOut_{false};
        mutable std::atomic_bool secondStarted_{false};
        mutable std::condition_variable_any firstGateCondition_;
        mutable std::mutex firstGateMutex_;
        mutable std::binary_semaphore firstTerminalRelease_{0};
        mutable std::mutex mutex_;
        mutable std::vector<ssa::domain::SsaPageRequest> requests_;
    };

    struct StaticReportPort final : ssa::ports::IExecutadasReportPort {
        std::vector<ssa::domain::SsaExecutadasReportRow>
        executadasReport(const ssa::domain::SsaPageRequest&, bool, std::stop_token) const override {
            return {{"MAM2", "202631", "BRUNO", 2}, {"MEG2", "202631", "ANA", 3}};
        }
    };

    class PresentationFilterSmokeTest final : public QObject {
        Q_OBJECT

      private slots:
        void unknown_filter_column_reports_summary_error_and_recovers() {
            ssa::presentation::FilterPanelViewModel model(nullptr);
            QTest::ignoreMessage(QtWarningMsg, "FilterPanelViewModel::rebuildActiveFilters unknown "
                                               "display column: unknown_legacy");

            model.setColumnFilters({{"unknown_legacy", "value"}});

            QVERIFY(model.activeFilterSummary().contains("Falha"));
            QVERIFY(!model.activeFilterEntries().isEmpty());
            model.setColumnFilters({{"situacao", "ABC"}});
            QVERIFY(!model.activeFilterSummary().contains("Falha"));
        }

        void macro_report_is_async_latest_wins_and_does_not_publish_filter_state() {
            auto repository = std::make_shared<BlockingMacroReportRepository>();
            auto releaseFirstTerminal =
                qScopeGuard([repository] { repository->releaseFirstTerminal(); });
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            ssa::presentation::FilterPanelViewModel filterPanel(service);
            auto* advanced = qobject_cast<ssa::presentation::FilterPanelAdvancedViewModel*>(
                filterPanel.advanced());
            QVERIFY(advanced != nullptr);
            auto* macro =
                qobject_cast<ssa::presentation::AdvancedMacroFilterViewModel*>(advanced->macro());
            QVERIFY(macro != nullptr);
            QSignalSpy filterStateSpy(
                macro, &ssa::presentation::AdvancedMacroFilterViewModel::filterStateChanged);
            QSignalSpy reportSpy(macro,
                                 &ssa::presentation::AdvancedMacroFilterViewModel::reportChanged);
            QElapsedTimer elapsed;
            elapsed.start();

            macro->setSelectedMacro(QStringLiteral("ssas_executadas_setor"));

            QVERIFY(elapsed.elapsed() < 100);
            QVERIFY(macro->reportLoading());
            QTRY_VERIFY_WITH_TIMEOUT(repository->firstStarted(), 1000);

            macro->setSelectedMacro(QStringLiteral("ssas_executadas_divisao"));

            QTRY_VERIFY_WITH_TIMEOUT(repository->secondStarted(), 1000);
            QTRY_VERIFY_WITH_TIMEOUT(repository->firstStopObserved(), 1000);
            QVERIFY(!repository->firstFinished());
            QTRY_VERIFY_WITH_TIMEOUT(!macro->reportLoading(), 1000);
            QCOMPARE(macro->reportError(), QString());
            QCOMPARE(macro->reportTitle(), QString("SSA Executadas Divis\xC3\xA3o"));
            QCOMPARE(macro->reportRows().size(), 1);
            QCOMPARE(macro->reportRows().front().toMap().value("group").toString(), QString("MEG"));
            QCOMPARE(filterStateSpy.size(), 0);
            QVERIFY(reportSpy.size() >= 2);
            const auto requests = repository->requests();
            QCOMPARE(requests.size(), std::size_t{2});
            QCOMPARE(requests.at(0).pageSize, std::size_t{0});
            QCOMPARE(requests.at(1).pageSize, std::size_t{0});
            const auto reportSpyCount = reportSpy.count();
            const auto reportRows = macro->reportRows();
            const auto reportText = macro->reportText();
            const auto reportError = macro->reportError();
            const auto reportTitle = macro->reportTitle();
            releaseFirstTerminal.commit();
            QTRY_VERIFY_WITH_TIMEOUT(repository->firstFinished(), 1000);
            QTRY_VERIFY_WITH_TIMEOUT(!macro->hasActiveOperations(), 1000);
            QVERIFY(!repository->firstGateTimedOut());
            QVERIFY(!repository->firstStopWaitTimedOut());
            QCoreApplication::processEvents();
            QCOMPARE(reportSpy.count(), reportSpyCount);
            QCOMPARE(macro->reportRows(), reportRows);
            QCOMPARE(macro->reportText(), reportText);
            QCOMPARE(macro->reportError(), reportError);
            QCOMPARE(macro->reportTitle(), reportTitle);
            QCOMPARE(filterStateSpy.count(), 0);
        }

        void macro_report_failure_is_logged_and_shown() {
            struct FailingReportPort final : ssa::ports::IExecutadasReportPort {
                std::vector<ssa::domain::SsaExecutadasReportRow>
                executadasReport(const ssa::domain::SsaPageRequest&, bool,
                                 std::stop_token) const override {
                    throw ssa::ports::OperationError("Falha ao acessar o banco de dados",
                                                     "executadas report rc=5");
                }
            };
            ssa::presentation::filterpanel::FilterPanelState state;
            ssa::presentation::AdvancedMacroFilterViewModel macro(
                state.advanced(), state, std::make_shared<FailingReportPort>(), nullptr,
                [] { return QDate(2026, 7, 31); });
            // QTest fails the test when an expected message is never emitted.
            QTest::ignoreMessage(QtWarningMsg, "Macro report failed: executadas report rc=5");

            macro.setSelectedMacro(QStringLiteral("ssas_executadas_setor"));

            QTRY_VERIFY_WITH_TIMEOUT(!macro.reportLoading(), 1000);
            QCOMPARE(macro.reportError(), QString("Falha ao acessar o banco de dados"));
        }

        void macro_graph_option_builds_a_weekly_chart_model() {
            auto reportPort = std::make_shared<StaticReportPort>();
            ssa::presentation::filterpanel::FilterPanelState state;
            ssa::presentation::AdvancedMacroFilterViewModel macro(
                state.advanced(), state, reportPort, nullptr, [] { return QDate(2026, 7, 31); });
            QSignalSpy filterStateSpy(
                &macro, &ssa::presentation::AdvancedMacroFilterViewModel::filterStateChanged);

            macro.setSelectedMacro(QStringLiteral("ssas_executadas_grafico"));

            QTRY_VERIFY_WITH_TIMEOUT(!macro.reportLoading(), 1000);
            QVERIFY(macro.reportGraphOnly());
            QVERIFY(!macro.reportRows().isEmpty());
            const auto chart = macro.reportChart();
            QCOMPARE(chart.value(QStringLiteral("categories")).toStringList(),
                     QStringList{QStringLiteral("202631")});
            const auto series = chart.value(QStringLiteral("series")).toList();
            QCOMPARE(series.size(), 2);
            QCOMPARE(series.at(0).toMap().value(QStringLiteral("name")).toString(),
                     QStringLiteral("MAM2 / BRUNO"));
            QCOMPARE(series.at(1).toMap().value(QStringLiteral("name")).toString(),
                     QStringLiteral("MEG2 / ANA"));
            QCOMPARE(filterStateSpy.count(), 0);
        }

        void macro_report_covers_the_execution_range_typed_in_the_panel() {
            struct CapturingReportPort final : ssa::ports::IExecutadasReportPort {
                mutable std::mutex mutex;
                mutable std::vector<ssa::domain::SsaPageRequest> requests;
                std::vector<ssa::domain::SsaExecutadasReportRow>
                executadasReport(const ssa::domain::SsaPageRequest& request, bool,
                                 std::stop_token) const override {
                    const std::scoped_lock lock(mutex);
                    requests.push_back(request);
                    return {{"MEG2", "202641", "ANA", 3}};
                }
                [[nodiscard]] ssa::domain::AdvancedFilterSpec lastFilters() const {
                    const std::scoped_lock lock(mutex);
                    return requests.back().advancedFilters;
                }
            };
            auto port = std::make_shared<CapturingReportPort>();
            ssa::presentation::filterpanel::FilterPanelState state;
            ssa::presentation::AdvancedMacroFilterViewModel macro(
                state.advanced(), state, port, nullptr, [] { return QDate(2026, 7, 31); });
            const auto run = [&macro] {
                macro.setSelectedMacro(QStringLiteral("ssas_executadas_setor"));
                QTRY_VERIFY_WITH_TIMEOUT(!macro.reportLoading(), 1000);
            };
            const auto subtitle = [&macro] {
                return macro.reportChart().value(QStringLiteral("subtitle")).toString();
            };

            // No range typed: the current month, ISO weeks 27 to 31 of 2026.
            run();
            QCOMPARE(port->lastFilters().executionWeekStart, std::optional<int>{202627});
            QCOMPARE(port->lastFilters().executionWeekEnd, std::optional<int>{202631});
            QCOMPARE(macro.reportText(), QStringLiteral("M\u00EAs atual"));
            QCOMPARE(subtitle(), QStringLiteral("M\u00EAs atual"));

            // M3: the range typed in the panel replaces the month, and the texts name it.
            QVERIFY(state.advanced().setExecutionWeekStart(QStringLiteral("202640")));
            QVERIFY(state.advanced().setExecutionWeekEnd(QStringLiteral("202645")));
            run();
            QCOMPARE(port->lastFilters().executionWeekStart, std::optional<int>{202640});
            QCOMPARE(port->lastFilters().executionWeekEnd, std::optional<int>{202645});
            QCOMPARE(macro.reportText(), QStringLiteral("Execu\u00E7\u00E3o 202640-202645"));
            QCOMPARE(subtitle(), QStringLiteral("Execu\u00E7\u00E3o 202640-202645"));

            // An open end stays open, as in the grid.
            QVERIFY(state.advanced().setExecutionWeekEnd(QString()));
            run();
            QCOMPARE(port->lastFilters().executionWeekStart, std::optional<int>{202640});
            QCOMPARE(port->lastFilters().executionWeekEnd, std::optional<int>{});
            QCOMPARE(macro.reportText(), QStringLiteral("Execu\u00E7\u00E3o desde 202640"));
        }

        void macro_report_period_buttons_rerun_the_report_without_touching_the_panel() {
            struct CapturingReportPort final : ssa::ports::IExecutadasReportPort {
                mutable std::mutex mutex;
                mutable std::vector<std::pair<ssa::domain::AdvancedFilterSpec, bool>> calls;
                std::vector<ssa::domain::SsaExecutadasReportRow>
                executadasReport(const ssa::domain::SsaPageRequest& request, bool byDivision,
                                 std::stop_token) const override {
                    const std::scoped_lock lock(mutex);
                    calls.emplace_back(request.advancedFilters, byDivision);
                    return {{"MEG2", "202631", "ANA", 3}};
                }
                [[nodiscard]] std::pair<ssa::domain::AdvancedFilterSpec, bool> last() const {
                    const std::scoped_lock lock(mutex);
                    return calls.back();
                }
                [[nodiscard]] std::size_t count() const {
                    const std::scoped_lock lock(mutex);
                    return calls.size();
                }
            };
            auto port = std::make_shared<CapturingReportPort>();
            ssa::presentation::filterpanel::FilterPanelState state;
            ssa::presentation::AdvancedMacroFilterViewModel macro(
                state.advanced(), state, port, nullptr, [] { return QDate(2026, 7, 31); });
            const auto period = [&macro](const QString& key) {
                macro.showReportPeriod(key);
                QTRY_VERIFY_WITH_TIMEOUT(!macro.reportLoading(), 1000);
            };
            const auto subtitle = [&macro] {
                return macro.reportChart().value(QStringLiteral("subtitle")).toString();
            };

            // No report yet: nothing to rerun.
            QTest::ignoreMessage(QtWarningMsg, QRegularExpression("showReportPeriod ignored"));
            macro.showReportPeriod(QStringLiteral("semana"));
            QCOMPARE(port->count(), std::size_t{0});

            // A panel range is typed; the buttons override it for the report only.
            QVERIFY(state.advanced().setExecutionWeekStart(QStringLiteral("202640")));
            QVERIFY(state.advanced().setExecutionWeekEnd(QStringLiteral("202645")));
            macro.setSelectedMacro(QStringLiteral("ssas_executadas_divisao"));
            QTRY_VERIFY_WITH_TIMEOUT(!macro.reportLoading(), 1000);

            // 2026-07-31 is in ISO week 31; the same macro (by division) reruns.
            period(QStringLiteral("semana"));
            QCOMPARE(port->last().first.executionWeekStart, std::optional<int>{202631});
            QCOMPARE(port->last().first.executionWeekEnd, std::optional<int>{202631});
            QVERIFY(port->last().second);
            QCOMPARE(macro.reportText(), QStringLiteral("Semana 202631"));
            QCOMPARE(subtitle(), QStringLiteral("Semana 202631"));

            period(QStringLiteral("mes"));
            QCOMPARE(port->last().first.executionWeekStart, std::optional<int>{202627});
            QCOMPARE(port->last().first.executionWeekEnd, std::optional<int>{202631});
            QCOMPARE(macro.reportText(), QStringLiteral("M\u00EAs atual"));

            // ISO 2026 starts on a Thursday, so it has 53 weeks.
            period(QStringLiteral("ano"));
            QCOMPARE(port->last().first.executionWeekStart, std::optional<int>{202601});
            QCOMPARE(port->last().first.executionWeekEnd, std::optional<int>{202653});
            QCOMPARE(macro.reportText(), QStringLiteral("Ano 2026"));

            // The panel keeps its range and the report is not out of date for it.
            QCOMPARE(state.advanced().executionWeekStart(), QStringLiteral("202640"));
            QCOMPARE(state.advanced().executionWeekEnd(), QStringLiteral("202645"));
            macro.checkReportFreshness();
            QVERIFY(!macro.reportStale());

            // Picking the macro again goes back to the panel range.
            macro.setSelectedMacro(QStringLiteral("ssas_executadas_setor"));
            QTRY_VERIFY_WITH_TIMEOUT(!macro.reportLoading(), 1000);
            QCOMPARE(port->last().first.executionWeekStart, std::optional<int>{202640});
            QVERIFY(!port->last().second);
            QCOMPARE(macro.reportText(), QStringLiteral("Execu\u00E7\u00E3o 202640-202645"));

            // An unknown period changes nothing.
            const auto calls = port->count();
            QTest::ignoreMessage(QtWarningMsg, QRegularExpression("showReportPeriod ignored"));
            macro.showReportPeriod(QStringLiteral("dia"));
            QCOMPARE(port->count(), calls);
        }

        void macro_current_month_runs_from_its_first_iso_week_to_the_current_week() {
            // November 2026 starts on a Sunday: ISO week 44 (26/10-01/11) belongs to October and
            // weeks 47-49 had not happened on 15/11; both used to enter the "Mes atual" report.
            struct CapturingReportPort final : ssa::ports::IExecutadasReportPort {
                mutable std::mutex mutex;
                mutable std::optional<ssa::domain::AdvancedFilterSpec> lastFilters;
                std::vector<ssa::domain::SsaExecutadasReportRow>
                executadasReport(const ssa::domain::SsaPageRequest& request, bool,
                                 std::stop_token) const override {
                    const std::scoped_lock lock(mutex);
                    lastFilters = request.advancedFilters;
                    return {{"MEG2", "202646", "ANA", 3}};
                }
                [[nodiscard]] std::pair<std::optional<int>, std::optional<int>> weeks() const {
                    const std::scoped_lock lock(mutex);
                    return {lastFilters->executionWeekStart, lastFilters->executionWeekEnd};
                }
            };
            auto port = std::make_shared<CapturingReportPort>();
            ssa::presentation::filterpanel::FilterPanelState state;
            QDate today(2026, 11, 15);
            ssa::presentation::AdvancedMacroFilterViewModel macro(
                state.advanced(), state, port, nullptr, [&today] { return today; });
            using Weeks = std::pair<std::optional<int>, std::optional<int>>;

            // Mid month: weeks 45 (02/11-08/11) and 46, the current one.
            macro.setSelectedMacro(QStringLiteral("ssas_executadas_setor"));
            QTRY_VERIFY_WITH_TIMEOUT(!macro.reportLoading(), 1000);
            QCOMPARE(port->weeks(), (Weeks{202645, 202646}));
            QCOMPARE(macro.reportText(), QStringLiteral("M\u00EAs atual"));

            // The "Mes" button of the chart window uses the same period.
            macro.showReportPeriod(QStringLiteral("mes"));
            QTRY_VERIFY_WITH_TIMEOUT(!macro.reportLoading(), 1000);
            QCOMPARE(port->weeks(), (Weeks{202645, 202646}));

            // 01/11 (Sunday) is in week 44, whose Thursday is in October: October up to it.
            today = QDate(2026, 11, 1);
            macro.showReportPeriod(QStringLiteral("mes"));
            QTRY_VERIFY_WITH_TIMEOUT(!macro.reportLoading(), 1000);
            QCOMPARE(port->weeks(), (Weeks{202640, 202644}));

            // 30/11 (Monday) is in week 49, whose Thursday is 03/12: December, one week so far.
            today = QDate(2026, 11, 30);
            macro.showReportPeriod(QStringLiteral("mes"));
            QTRY_VERIFY_WITH_TIMEOUT(!macro.reportLoading(), 1000);
            QCOMPARE(port->weeks(), (Weeks{202649, 202649}));

            // A month that starts on a Thursday: 01/10/2026 is the first day of week 40.
            today = QDate(2026, 10, 1);
            macro.showReportPeriod(QStringLiteral("mes"));
            QTRY_VERIFY_WITH_TIMEOUT(!macro.reportLoading(), 1000);
            QCOMPARE(port->weeks(), (Weeks{202640, 202640}));
        }

        void macro_report_counts_the_grid_search_and_says_when_the_grid_changed() {
            struct CapturingReportPort final : ssa::ports::IExecutadasReportPort {
                mutable std::mutex mutex;
                mutable std::vector<std::string> searches;
                std::vector<ssa::domain::SsaExecutadasReportRow>
                executadasReport(const ssa::domain::SsaPageRequest& request, bool,
                                 std::stop_token) const override {
                    const std::scoped_lock lock(mutex);
                    searches.push_back(request.searchText);
                    return {{"MEG2", "202641", "ANA", 3}};
                }
                [[nodiscard]] std::vector<std::string> seen() const {
                    const std::scoped_lock lock(mutex);
                    return searches;
                }
            };
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto port = std::make_shared<CapturingReportPort>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository, port);
            auto commands = std::make_shared<FakeCommands>();
            ssa::presentation::MainViewModel model(service, commands);
            auto* browse = model.browse();
            auto& macro = browse->filters()->macroReport();
            const auto showSearch = [browse](const QString& text) {
                browse->search()->setText(text);
                browse->apply();
                QTRY_COMPARE_WITH_TIMEOUT(browse->status()->loading(), false, 1000);
            };
            const auto runReport = [&macro] {
                macro.setSelectedMacro(QStringLiteral("ssas_executadas_setor"));
                QTRY_VERIFY_WITH_TIMEOUT(!macro.reportLoading(), 1000);
            };
            showSearch(QStringLiteral("TRAFO"));
            QTRY_VERIFY_WITH_TIMEOUT(!repository->requests().empty(), 1000);

            // M2: the report counts the search the grid shows, not a draft still being typed.
            browse->search()->setText(QStringLiteral("RASCUNHO"));
            runReport();
            QCOMPARE(port->seen(), std::vector<std::string>{"TRAFO"});
            QVERIFY(!macro.reportStale());
            QCOMPARE(macro.reportText(), QStringLiteral("M\u00EAs atual"));

            // M8: once the grid shows another search the report says it is out of date.
            const auto shownRequests = repository->requests().size();
            showSearch(QStringLiteral("BOMBA"));
            QTRY_VERIFY_WITH_TIMEOUT(repository->requests().size() > shownRequests, 1000);
            QTRY_VERIFY_WITH_TIMEOUT(macro.reportStale(), 1000);
            QCOMPARE(macro.reportText(), QStringLiteral("Desatualizado"));

            // Running the macro again counts the new search and is current again.
            runReport();
            QCOMPARE(port->seen(), (std::vector<std::string>{"TRAFO", "BOMBA"}));
            QVERIFY(!macro.reportStale());
        }

        void successful_workflow_invalidates_cached_distinct_values() {
            auto repository = std::make_shared<MutableDistinctRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<FakeCommands>();
            auto importPort = std::make_shared<CapturingImportPort>();
            auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(importPort);
            ssa::presentation::MainViewModel model(service, commands, nullptr, nullptr, workflows);
            auto* filters = model.browse()->filters();
            const QStringList initialValues{QStringLiteral("A"), QStringLiteral("Longest")};

            filters->refreshColumnValueOptionsFor(QStringLiteral("situacao"));
            QTRY_COMPARE_WITH_TIMEOUT(filters->columnValueOptionsFor(QStringLiteral("situacao")),
                                      initialValues, 1000);
            QCOMPARE(repository->advancedRequests(), 1);
            repository->setValues({"Updated"});

            model.actions()->workflows()->rescanIncremental();
            QTRY_COMPARE_WITH_TIMEOUT(model.actions()->workflows()->lastSucceeded(), true, 1000);
            filters->refreshColumnValueOptionsFor(QStringLiteral("situacao"));

            QTRY_COMPARE_WITH_TIMEOUT(repository->advancedRequests(), 2, 1000);
            const QStringList updatedValues{QStringLiteral("Updated")};
            QTRY_COMPARE_WITH_TIMEOUT(filters->columnValueOptionsFor(QStringLiteral("situacao")),
                                      updatedValues, 1000);
        }

        void export_uses_the_displayed_query_not_the_typed_search() {
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            auto exportPort = std::make_shared<CapturingExportPort>();
            auto workflows =
                std::make_shared<ssa::application::SsaWorkflowService>(nullptr, exportPort);
            ssa::presentation::MainViewModel model(service, commands, nullptr, nullptr, workflows);
            model.browse()->search()->setText(QStringLiteral("APLICADA"));
            model.browse()->apply();
            QTRY_COMPARE_WITH_TIMEOUT(model.browse()->status()->loading(), false, 1000);
            QTRY_COMPARE_WITH_TIMEOUT(repository->requests().size(), std::size_t{1}, 1000);

            // Typed in the search field but not applied: the table still shows "APLICADA".
            model.browse()->search()->setText(QStringLiteral("RASCUNHO"));
            model.actions()->exports()->exportFilteredList(
                QUrl::fromLocalFile(QStringLiteral("/tmp/ssa-export-displayed.csv")));

            QTRY_COMPARE_WITH_TIMEOUT(model.actions()->exports()->running(), false, 1000);
            QCOMPARE(exportPort->request().query.searchText, std::string{"APLICADA"});
        }

        void summary_removal_reloads_only_the_removed_filter_family() {
            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<FakeCommands>();
            ssa::presentation::MainViewModel model(service, commands);
            auto* advanced = qobject_cast<ssa::presentation::FilterPanelAdvancedViewModel*>(
                model.browse()->filters()->advanced());
            QVERIFY(advanced != nullptr);
            auto* text =
                qobject_cast<ssa::presentation::AdvancedTextFilterViewModel*>(advanced->text());
            QVERIFY(text != nullptr);

            model.browse()->filters()->setQuickSector("MEG2");
            model.browse()->filters()->setColumnFilters({{"responsavel_execucao", "Ana"}});
            text->setTextFilter("situacao", "=APV");
            QTRY_COMPARE_WITH_TIMEOUT(model.browse()->filters()->activeFilterEntries().size(), 3,
                                      1000);

            const auto advancedEntry =
                activeFilterEntry(model.browse()->filters(), "advanced_text", "situacao");
            QVERIFY(!advancedEntry.isEmpty());
            QCOMPARE(model.browse()->filters()->removeActiveFilter(advancedEntry), true);

            QTRY_COMPARE_WITH_TIMEOUT(repository->requests().size(), std::size_t{1}, 1000);
            auto request = repository->requests().back();
            QVERIFY(!request.advancedFilters.textFilters.contains("situacao"));
            QCOMPARE(QString::fromStdString(request.quickSector), QString(""));
            QVERIFY(request.advancedFilters.textFilters.contains("setor_executor"));
            QVERIFY(request.columnFilters.contains("responsavel_execucao"));

            const auto quickSectorEntry =
                activeFilterEntry(model.browse()->filters(), "advanced_text", "setor_executor");
            QVERIFY(!quickSectorEntry.isEmpty());
            QCOMPARE(model.browse()->filters()->removeActiveFilter(quickSectorEntry), true);

            QTRY_COMPARE_WITH_TIMEOUT(repository->requests().size(), std::size_t{2}, 1000);
            request = repository->requests().back();
            QCOMPARE(QString::fromStdString(request.quickSector), QString(""));
            QVERIFY(request.columnFilters.contains("responsavel_execucao"));
            QVERIFY(!request.advancedFilters.textFilters.contains("setor_executor"));
            QVERIFY(!request.advancedFilters.textFilters.contains("situacao"));
        }

        void clear_advanced_filters_keeps_column_filters() {
            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            ssa::presentation::FilterPanelViewModel filters(service);
            auto* advanced =
                qobject_cast<ssa::presentation::FilterPanelAdvancedViewModel*>(filters.advanced());
            QVERIFY(advanced != nullptr);
            auto* text =
                qobject_cast<ssa::presentation::AdvancedTextFilterViewModel*>(advanced->text());
            auto* week =
                qobject_cast<ssa::presentation::AdvancedWeekFilterViewModel*>(advanced->week());
            auto* derivation = qobject_cast<ssa::presentation::AdvancedDerivationFilterViewModel*>(
                advanced->derivation());
            QVERIFY(text != nullptr);
            QVERIFY(week != nullptr);
            QVERIFY(derivation != nullptr);
            auto* columns =
                qobject_cast<ssa::presentation::ColumnFilterViewModel*>(filters.columns());
            QVERIFY(columns != nullptr);

            columns->applyFilterFor("descricao_ssa", "bomba");
            filters.setQuickSector("MEG2");
            text->setTextFilter("situacao", "=APV");
            week->setIssueYearFilter("2025");
            derivation->setOnlyReprogrammed(true);
            advanced->clear();

            QVERIFY(filters.columnFilters().at("descricao_ssa") == "bomba");
            QCOMPARE(text->textFilter("situacao"), QString(""));
            QCOMPARE(week->issueYearFilter(), QString(""));
            QCOMPARE(derivation->onlyReprogrammed(), false);
            QCOMPARE(filters.quickSector(), QString(""));
            QCOMPARE(text->textFilter("setor_executor"), QString(""));
            QCOMPARE(qobject_cast<ssa::presentation::FilterPanelSectorViewModel*>(filters.sector())
                         ->excludeScaSesSte(),
                     false);
        }

        void status_shortcuts_cycle_include_exclude_and_disabled() {
            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<FakeCommands>();
            ssa::presentation::MainViewModel model(service, commands);
            auto* advanced = qobject_cast<ssa::presentation::FilterPanelAdvancedViewModel*>(
                model.browse()->filters()->advanced());
            QVERIFY(advanced != nullptr);
            auto* text =
                qobject_cast<ssa::presentation::AdvancedTextFilterViewModel*>(advanced->text());
            QVERIFY(text != nullptr);

            model.browse()->filters()->toggleStatusShortcut("APV");

            QCOMPARE(text->textFilter("situacao"), QString("=APV"));
            QVERIFY(model.browse()->filters()->statusShortcutSelected("APV"));
            QCOMPARE(model.browse()->filters()->statusShortcutState("APV"), 1);
            QTRY_COMPARE_WITH_TIMEOUT(repository->requests().size(), std::size_t{1}, 1000);
            QCOMPARE(QString::fromStdString(
                         repository->requests().back().advancedFilters.textFilters.at("situacao")),
                     QString("=APV"));

            model.browse()->filters()->toggleStatusShortcut("STE");

            QCOMPARE(text->textFilter("situacao"), QString("=APV,=STE"));
            QVERIFY(model.browse()->filters()->statusShortcutSelected("APV"));
            QVERIFY(model.browse()->filters()->statusShortcutSelected("STE"));
            QCOMPARE(model.browse()->filters()->statusShortcutState("APV"), 1);
            QCOMPARE(model.browse()->filters()->statusShortcutState("STE"), 1);

            model.browse()->filters()->toggleStatusShortcut("APV");

            QCOMPARE(text->textFilter("situacao"), QString("=STE,!=APV"));
            QVERIFY(!model.browse()->filters()->statusShortcutSelected("APV"));
            QVERIFY(model.browse()->filters()->statusShortcutSelected("STE"));
            QCOMPARE(model.browse()->filters()->statusShortcutState("APV"), 2);
            QCOMPARE(model.browse()->filters()->statusShortcutState("STE"), 1);
            // Verify the friendly "Exc:" label reaches activeFilterEntries (Python-style
            // formatting).
            {
                bool foundExcLabel = false;
                const auto entries = model.browse()->filters()->activeFilterEntries();
                for (const auto& entry : entries) {
                    const auto label = entry.toMap().value("text").toString();
                    if (label.contains("Exc:") && label.contains("APV")) {
                        foundExcLabel = true;
                        break;
                    }
                }
                QVERIFY2(foundExcLabel,
                         "activeFilterEntries should contain 'Exc: APV' after exclusion");
            }

            model.browse()->filters()->toggleStatusShortcut("APV");

            QCOMPARE(text->textFilter("situacao"), QString("=STE"));
            QVERIFY(!model.browse()->filters()->statusShortcutSelected("APV"));
            QVERIFY(model.browse()->filters()->statusShortcutSelected("STE"));
            QCOMPARE(model.browse()->filters()->statusShortcutState("APV"), 0);
            QCOMPARE(model.browse()->filters()->statusShortcutState("STE"), 1);
        }

        // External review 2026-12-28: the query ignores the case of a code, but the shortcut did
        // not know "=sca", stayed off and added a second term.
        void status_shortcuts_know_a_code_typed_in_lower_case() {
            auto service =
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
            ssa::presentation::MainViewModel model(service, std::make_shared<FakeCommands>());
            auto* filters = model.browse()->filters();
            auto* advanced =
                qobject_cast<ssa::presentation::FilterPanelAdvancedViewModel*>(filters->advanced());
            QVERIFY(advanced != nullptr);
            auto* text =
                qobject_cast<ssa::presentation::AdvancedTextFilterViewModel*>(advanced->text());
            QVERIFY(text != nullptr);
            text->setTextFilter("situacao", "=sca");
            QCOMPARE(filters->statusShortcutState("SCA"), 1);

            filters->toggleStatusShortcut("SCA");
            QCOMPARE(text->textFilter("situacao"), QString("!=SCA"));
            text->setTextFilter("situacao", "=sca");
            filters->clearStatusShortcuts();
            QCOMPARE(text->textFilter("situacao"), QString(""));
        }

        // External review 2026-12-28: a saved year of 52 weeks with week 53 made every query fail.
        void saved_week_53_of_a_year_without_it_is_dropped() {
            auto service =
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
            ssa::presentation::BrowseViewModel browse(service);
            ssa::ports::UserPreferencesSnapshot saved;
            saved.filters.advancedYear = "2025";
            saved.filters.advancedWeek = "53";
            browse.filters()->applyPreferences(saved);
            ssa::ports::UserPreferencesSnapshot kept;
            browse.writePreferences(kept);
            QCOMPARE(kept.filters.advancedYear, std::string("2025"));
            QCOMPARE(kept.filters.advancedWeek, std::string());

            saved.filters.advancedYear = "2026";
            browse.filters()->applyPreferences(saved);
            browse.writePreferences(kept);
            QCOMPARE(kept.filters.advancedWeek, std::string("53"));
        }

        void filter_history_restores_requested_levels_and_consumes_states() {
            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            ssa::presentation::BrowseViewModel browse(service);
            ssa::ports::UserPreferencesSnapshot baseline;
            baseline.filters.searchText = "A";
            baseline.filters.columnFilters = {{"situacao", "=APV"}};
            browse.applyPreferences(baseline);

            auto stateB = baseline;
            stateB.filters.searchText = "B";
            stateB.filters.quickSector.clear();
            stateB.filters.columnFilters = {{"situacao", "=STE"}};
            stateB.filters.advancedTextFilters = {{"descricao_ssa", "=Bomba"}};
            stateB.filters.advancedWeekColumnKey = "semana_executada";
            stateB.filters.advancedYear = "2025";
            stateB.filters.advancedWeek = "3";
            stateB.filters.issueYear = "2026";
            stateB.filters.executionYear = "2027";
            stateB.filters.reprogrammingMode = "lte";
            stateB.filters.reprogrammingValues = "1,3,5";
            stateB.filters.issueWeekStart = "202601";
            stateB.filters.issueWeekEnd = "202620";
            stateB.filters.executionWeekStart = "202701";
            stateB.filters.executionWeekEnd = "202720";
            stateB.filters.derivationMode = "derived";
            stateB.filters.excludeScaSesSte = false;
            stateB.filters.onlyReprogrammed = false;
            browse.search()->setText("B");
            browse.filters()->applyPreferences(stateB);
            browse.apply();
            QTRY_COMPARE_WITH_TIMEOUT(repository->requests().size(), std::size_t{1}, 1000);

            auto stateC = stateB;
            stateC.filters.searchText = "C";
            stateC.filters.columnFilters = {{"situacao", "=SCA"}};
            stateC.filters.advancedTextFilters = {{"descricao_ssa", "=Motor"}};
            stateC.filters.advancedWeek = "4";
            stateC.filters.reprogrammingValues = "2,4";
            stateC.filters.derivationMode = "root";
            browse.search()->setText("C");
            browse.filters()->applyPreferences(stateC);
            browse.apply();
            QTRY_COMPARE_WITH_TIMEOUT(repository->requests().size(), std::size_t{2}, 1000);
            QCOMPARE(browse.filterUndoDepth(), 2);

            QSignalSpy preferencesSaveSpy(
                &browse, &ssa::presentation::BrowseViewModel::preferencesSaveRequested);
            browse.undoFilterLevels(1);
            QTRY_COMPARE_WITH_TIMEOUT(repository->requests().size(), std::size_t{3}, 1000);
            QCOMPARE(browse.search()->text(), QString("B"));
            QCOMPARE(browse.filters()->columnFilters().at("situacao"), std::string("=STE"));
            ssa::ports::UserPreferencesSnapshot restored;
            browse.writePreferences(restored);
            QVERIFY(restored.filters == stateB.filters);
            QCOMPARE(browse.filterUndoDepth(), 1);
            QCOMPARE(preferencesSaveSpy.count(), 1);

            browse.undoFilters();
            QTRY_COMPARE_WITH_TIMEOUT(repository->requests().size(), std::size_t{4}, 1000);
            QCOMPARE(browse.search()->text(), QString("A"));
            QCOMPARE(browse.filterUndoDepth(), 0);
            QCOMPARE(preferencesSaveSpy.count(), 2);

            QTRY_VERIFY_WITH_TIMEOUT(!browse.backgroundWorkRunning(), 1000);
            const auto startedRequestCountBeforeInvalidUndo = repository->startedRequests().size();
            browse.undoFilterLevels(1);
            QVERIFY(!browse.backgroundWorkRunning());
            QCOMPARE(repository->startedRequests().size(), startedRequestCountBeforeInvalidUndo);
            QCOMPARE(repository->requests().size(), std::size_t{4});
            QCOMPARE(preferencesSaveSpy.count(), 2);
        }

        void failed_filter_keeps_conditions_and_previous_table_for_retry_and_undo() {
            auto repository = std::make_shared<FailSecondPageRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            ssa::presentation::BrowseViewModel browse(service);

            browse.search()->setText("A");
            browse.apply();
            QTRY_COMPARE_WITH_TIMEOUT(repository->requests().size(), std::size_t{1}, 1000);
            QTRY_VERIFY_WITH_TIMEOUT(browse.tableModel()->recordAt(0) != nullptr, 1000);
            QCOMPARE(std::string(browse.tableModel()->recordAt(0)->valueOf("descricao_ssa")),
                     std::string{"A"});

            browse.search()->setText("B");
            QTest::ignoreMessage(QtWarningMsg, "Page query failed: filter B failed rc=11");
            browse.apply();
            QTRY_COMPARE_WITH_TIMEOUT(repository->requests().size(), std::size_t{2}, 1000);
            QTRY_COMPARE_WITH_TIMEOUT(browse.status()->error(),
                                      QString("Falha ao acessar o banco de dados"), 1000);
            QVERIFY(!browse.status()->error().contains("rc="));

            QCOMPARE(browse.search()->text(), QString("B"));
            // The failed B query left the table on A, so A is what an export would use.
            QCOMPARE(browse.displayedRequest().searchText, std::string{"A"});
            QCOMPARE(std::string(browse.tableModel()->recordAt(0)->valueOf("descricao_ssa")),
                     std::string{"A"});
            QCOMPARE(browse.status()->message(),
                     QString("Falha ao consultar dados; tabela ainda mostra o resultado anterior"));
            QVERIFY(browse.canUndoFilters());

            browse.apply();
            QTRY_COMPARE_WITH_TIMEOUT(repository->requests().size(), std::size_t{3}, 1000);
            QTRY_COMPARE_WITH_TIMEOUT(
                std::string(browse.tableModel()->recordAt(0)->valueOf("descricao_ssa")),
                std::string{"B"}, 1000);

            browse.undoFilters();
            QTRY_COMPARE_WITH_TIMEOUT(repository->requests().size(), std::size_t{4}, 1000);
            QCOMPARE(browse.search()->text(), QString("A"));
            QTRY_COMPARE_WITH_TIMEOUT(
                std::string(browse.tableModel()->recordAt(0)->valueOf("descricao_ssa")),
                std::string{"A"}, 1000);
        }

        void generic_page_failure_logs_diagnostic_and_redacts_public_error() {
            auto repository = std::make_shared<FailSecondPageRepository>(true);
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            ssa::presentation::BrowseViewModel browse(service);

            browse.search()->setText("A");
            browse.apply();
            QTRY_COMPARE_WITH_TIMEOUT(repository->requests().size(), std::size_t{1}, 1000);
            QTRY_VERIFY_WITH_TIMEOUT(browse.tableModel()->recordAt(0) != nullptr, 1000);

            browse.search()->setText("B");
            QTest::ignoreMessage(QtWarningMsg,
                                 "Page query failed: filter B path=/tmp/private.sqlite rc=11");
            browse.apply();

            QTRY_COMPARE_WITH_TIMEOUT(repository->requests().size(), std::size_t{2}, 1000);
            QTRY_COMPARE_WITH_TIMEOUT(browse.status()->error(), QString("Falha ao consultar dados"),
                                      1000);
            QVERIFY(!browse.status()->error().contains("private.sqlite"));
            QCOMPARE(browse.search()->text(), QString("B"));
            QCOMPARE(std::string(browse.tableModel()->recordAt(0)->valueOf("descricao_ssa")),
                     std::string{"A"});
        }

        void clear_search_applies_once_and_is_undoable() {
            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            ssa::presentation::BrowseViewModel browse(service);
            ssa::ports::UserPreferencesSnapshot baseline;
            baseline.filters.searchText = "active";
            browse.applyPreferences(baseline);

            browse.search()->clear();

            QTRY_COMPARE_WITH_TIMEOUT(repository->requests().size(), std::size_t{1}, 1000);
            QCOMPARE(repository->requests().back().searchText, std::string());
            QCOMPARE(browse.property("canUndoFilters").toBool(), true);
        }

        void filter_undo_starts_immediately_and_only_latest_request_publishes() {
            auto repository = std::make_shared<FakeRepository>(
                ssa::tests::presentation_smoke::FakeRepositoryConfig{
                    .delay = std::chrono::milliseconds{300}});
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            ssa::presentation::BrowseViewModel browse(service);
            ssa::ports::UserPreferencesSnapshot baseline;
            baseline.filters.searchText = "A";
            browse.applyPreferences(baseline);
            QSignalSpy pageChangedSpy(&browse, &ssa::presentation::BrowseViewModel::pageChanged);

            browse.search()->setText("B");
            browse.apply();
            QTRY_COMPARE_WITH_TIMEOUT(repository->startedRequests().size(), std::size_t{1}, 1000);

            browse.undoFilters();

            QTRY_COMPARE_WITH_TIMEOUT(repository->startedRequests().size(), std::size_t{2}, 150);
            QCOMPARE(repository->requests().size(), std::size_t{0});
            QTRY_COMPARE_WITH_TIMEOUT(repository->requests().size(), std::size_t{2}, 1000);
            QTRY_COMPARE_WITH_TIMEOUT(pageChangedSpy.count(), 1, 1000);
            const auto* published = browse.tableModel()->recordAt(0);
            QVERIFY(published != nullptr);
            QCOMPARE(std::string(published->valueOf("descricao_ssa")), std::string("A"));
            QCOMPARE(repository->startedRequests().at(0).searchText, std::string("B"));
            QCOMPARE(repository->startedRequests().at(1).searchText, std::string("A"));
            QCOMPARE(browse.search()->text(), QString("A"));
        }

        void named_saved_filter_persists_applies_and_removes_current_filters() {
            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<FakeCommands>();
            auto preferences = std::make_shared<FakePreferences>();
            ssa::presentation::MainViewModel model(service, commands, preferences);

            model.browse()->search()->setText("bomba");
            model.browse()->filters()->setQuickSector("MEG2");
            QMetaObject::invokeMethod(model.preferenceFlow(), "saveCurrentFilter",
                                      Q_ARG(QString, QString("braba")));

            QTRY_COMPARE_WITH_TIMEOUT(preferences->saveCount(), 1, 1000);
            QCOMPARE(preferences->snapshot().savedFilters.size(), std::size_t{1});
            QCOMPARE(QString::fromStdString(preferences->snapshot().savedFilters.front().name),
                     QString("braba"));
            QCOMPARE(QString::fromStdString(
                         preferences->snapshot().savedFilters.front().filters.searchText),
                     QString("bomba"));

            model.browse()->search()->setText("outra");
            model.browse()->filters()->setQuickSector("MMU3");
            QMetaObject::invokeMethod(model.preferenceFlow(), "applySavedFilter",
                                      Q_ARG(QString, QString("braba")));

            QTRY_COMPARE_WITH_TIMEOUT(repository->requests().size(), std::size_t{1}, 1000);
            QCOMPARE(model.browse()->search()->text(), QString("bomba"));
            QCOMPARE(model.browse()->filters()->quickSector(), QString(""));
            QVERIFY(repository->requests().back().advancedFilters.textFilters.contains(
                "setor_executor"));
            QCOMPARE(
                QString::fromStdString(
                    repository->requests().back().advancedFilters.textFilters.at("setor_executor")),
                QString("=MEG2"));

            QMetaObject::invokeMethod(model.preferenceFlow(), "removeSavedFilter",
                                      Q_ARG(QString, QString("braba")));

            QTRY_COMPARE_WITH_TIMEOUT(preferences->snapshot().savedFilters.size(), std::size_t{0},
                                      1000);
        }

        void filter_preset_export_uses_current_filters_without_search_text() {
            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<FakeCommands>();
            auto preferences = std::make_shared<FakePreferences>();
            auto presets = std::make_shared<FakeFilterPresetStore>();
            ssa::presentation::MainViewModel model(service, commands, preferences, presets);

            model.browse()->search()->setText("nao exportar");
            model.browse()->filters()->setQuickSector("MEG2");
            QMetaObject::invokeMethod(
                model.preferenceFlow(), "exportFilterPreset",
                Q_ARG(QUrl, QUrl::fromLocalFile("/tmp/ssa-filter-preset.json")));

            QTRY_COMPARE_WITH_TIMEOUT(presets->saveCount(), 1, 1000);
            QCOMPARE(QString::fromStdString(presets->saved().filters.quickSector), QString(""));
            QCOMPARE(QString::fromStdString(
                         presets->saved().filters.advancedTextFilters.at("setor_executor")),
                     QString("=MEG2"));
            QCOMPARE(QString::fromStdString(presets->saved().filters.searchText), QString(""));
        }

        void filter_preset_import_preserves_search_text_and_applies_filters() {
            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<FakeCommands>();
            auto preferences = std::make_shared<FakePreferences>();
            auto presets = std::make_shared<FakeFilterPresetStore>();
            ssa::ports::FilterPresetSnapshot preset;
            preset.filters.quickSector = "MMU3";
            preset.filters.columnFilters = {{"situacao", "=APV"}};
            presets->setNextLoad(preset);
            ssa::presentation::MainViewModel model(service, commands, preferences, presets);

            model.browse()->search()->setText("manter busca");
            QMetaObject::invokeMethod(
                model.preferenceFlow(), "importFilterPreset",
                Q_ARG(QUrl, QUrl::fromLocalFile("/tmp/ssa-filter-preset.json")));

            QTRY_COMPARE_WITH_TIMEOUT(repository->requests().size(), std::size_t{1}, 1000);
            QCOMPARE(model.browse()->search()->text(), QString("manter busca"));
            QCOMPARE(model.browse()->filters()->quickSector(), QString(""));
            QCOMPARE(model.browse()->filters()->columnFilters().at("situacao"),
                     std::string("=APV"));
            QCOMPARE(
                QString::fromStdString(
                    repository->requests().back().advancedFilters.textFilters.at("setor_executor")),
                QString("=MMU3"));
        }

        void filter_summary_removal_preserves_sort_and_visible_columns() {
            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<FakeCommands>();
            ssa::ports::UserPreferencesSnapshot initial;
            initial.visibleColumns = {"numero_ssa", "situacao"};
            initial.columnWidths = {{"numero_ssa", 160}, {"situacao", 140}};
            initial.sortColumnKey = "situacao";
            initial.sortAscending = true;
            auto preferences = std::make_shared<FakePreferences>(initial);
            ssa::presentation::MainViewModel model(service, commands, preferences);

            model.browse()->filters()->setColumnFilters({{"situacao", "=APV"}});

            QCOMPARE(model.browse()->filters()->removeActiveFilter(
                         QVariantMap{{QStringLiteral("kind"), QStringLiteral("column")},
                                     {QStringLiteral("key"), QStringLiteral("situacao")}}),
                     true);

            QVERIFY(model.browse()->filters()->columnFilters().empty());
            QCOMPARE(model.browse()->sortColumnKey(), QString("situacao"));
            QCOMPARE(model.browse()->sortAscending(), true);
            const auto visibleColumns = model.browse()->visibleColumns();
            QCOMPARE(visibleColumns.size(), std::size_t{2});
            QCOMPARE(QString::fromStdString(visibleColumns.at(0)), QString("numero_ssa"));
            QCOMPARE(QString::fromStdString(visibleColumns.at(1)), QString("situacao"));
        }

        void table_headers_are_notified_only_when_they_change() {
            // P144: each notification makes the table rebuild every header cell with its menu.
            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<FakeCommands>();
            ssa::ports::UserPreferencesSnapshot initial;
            initial.visibleColumns = {"numero_ssa", "situacao"};
            auto preferences = std::make_shared<FakePreferences>(initial);
            ssa::presentation::MainViewModel model(service, commands, preferences);
            auto* browse = model.browse();
            browse->apply();
            QTRY_COMPARE_WITH_TIMEOUT(browse->tableHeaders().size(), 2, 1000);
            QTRY_COMPARE_WITH_TIMEOUT(browse->status()->loading(), false, 1000);
            const auto filtered = [browse](const QString& key) {
                for (const auto& header : browse->tableHeaders()) {
                    if (header.toMap().value(QStringLiteral("key")).toString() == key) {
                        return header.toMap().value(QStringLiteral("filtered")).toBool();
                    }
                }
                return false;
            };
            QVERIFY(!filtered(QStringLiteral("situacao")));
            QSignalSpy panel(browse->filters(), &ssa::presentation::FilterPanelViewModel::changed);
            QSignalSpy headers(browse, &ssa::presentation::BrowseViewModel::tableHeadersChanged);

            // Typing in the column editor is UI state: the panel notifies, the headers stay.
            browse->filters()->setColumnValue(QStringLiteral("AP"));
            QCOMPARE(panel.size(), 1);
            QCOMPARE(headers.size(), 0);

            // A column filter marks its header, so the table is told.
            browse->filters()->setColumnFilters({{"situacao", "=APV"}});
            QCOMPARE(headers.size(), 1);
            QVERIFY(filtered(QStringLiteral("situacao")));
        }

        void search_term_labels_name_each_term_and_one_term_can_be_removed() {
            // Owner decision 2026-11-12 (item 18, option b): no automatic comma; the summary
            // names each term the way the query reads it.
            ssa::presentation::SearchViewModel search;
            QSignalSpy applied(&search, &ssa::presentation::SearchViewModel::applyRequested);
            QSignalSpy cleared(&search, &ssa::presentation::SearchViewModel::textClearRequested);
            search.setText(QStringLiteral("TRAFO, ^IEE,  !SCA ,=APV, CAIXA\\, FILTRO, !, $3"));
            QCOMPARE(search.termLabels(),
                     QStringList({"cont\xC3\xA9m TRAFO",
                                  "come\xC3\xA7"
                                  "a com IEE",
                                  "exclui SCA", "igual a APV", "cont\xC3\xA9m CAIXA, FILTRO",
                                  "termina com 3"}));

            // Removing the third term keeps the others as typed (escape included) and applies.
            search.removeTerm(2);
            QCOMPARE(search.text(), QStringLiteral("TRAFO, ^IEE, =APV, CAIXA\\, FILTRO, $3"));
            QCOMPARE(applied.size(), 1);

            search.setText(QStringLiteral("!=STE"));
            QCOMPARE(search.termLabels(), QStringList({"diferente de STE"}));
            // The last term gone is the same as clearing the search.
            search.removeTerm(0);
            QCOMPARE(search.text(), QString());
            QCOMPARE(cleared.size(), 1);
        }

        void typed_search_applies_itself_after_a_two_second_pause() {
            // Owner decision E1 (2026-11-11): typed text becomes the applied search after a pause,
            // so paging or sorting never runs a search the table does not show.
            ssa::presentation::SearchViewModel search;
            QSignalSpy applied(&search, &ssa::presentation::SearchViewModel::applyRequested);

            search.edit(QStringLiteral("ST"));
            QTest::qWait(1000);
            search.edit(QStringLiteral("STE"));
            QTest::qWait(1500);
            QCOMPARE(applied.size(), 0);
            QTRY_COMPARE_WITH_TIMEOUT(applied.size(), 1, 1500);
            QCOMPARE(search.text(), QString("STE"));

            // A programmatic text (tab switch, clear) cancels the pending apply.
            search.edit(QStringLiteral("draft"));
            search.setText(QStringLiteral("other tab"));
            QTest::qWait(2500);
            QCOMPARE(applied.size(), 1);

            // Enter applies at once and leaves nothing pending.
            search.edit(QStringLiteral("APV"));
            search.apply();
            QCOMPARE(applied.size(), 2);
            QTest::qWait(2500);
            QCOMPARE(applied.size(), 2);
        }

        void filter_applied_during_the_typing_pause_is_not_applied_again() {
            // P151 (6): a filter applied during the typing pause already takes the typed text.
            // The pending typed apply must not apply it again 2 s later: the page cache answers
            // without the database, but the table is published again and the row the user
            // selected in the meantime is lost.
            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            ssa::presentation::BrowseViewModel browse(service);
            auto* columns = qobject_cast<ssa::presentation::ColumnFilterViewModel*>(
                browse.filters()->columns());
            QVERIFY(columns != nullptr);
            QSignalSpy saves(&browse,
                             &ssa::presentation::BrowseViewModel::preferencesSaveRequested);

            browse.search()->edit(QStringLiteral("bomba"));
            QVERIFY(columns->filterByCellValue("situacao", "APV", false));
            QTRY_COMPARE_WITH_TIMEOUT(repository->requests().size(), std::size_t{1}, 1000);
            QCOMPARE(repository->requests().back().searchText, std::string{"bomba"});
            QTRY_VERIFY_WITH_TIMEOUT(browse.tableModel()->recordAt(0) != nullptr, 1000);
            browse.selectRow(0);
            QCOMPARE(browse.currentRow(), 0);

            QTest::qWait(ssa::presentation::SearchViewModel::kTypingApplyDelayMs + 500);
            QCOMPARE(browse.currentRow(), 0);
            QCOMPARE(saves.size(), 1);
            QCOMPARE(repository->startedRequests().size(), std::size_t{1});
        }

        // Control list item 17 (owner decisions Q2=A, Q3=A, Q4=A).
        void cell_filter_equals_replaces_the_column_filter_and_applies_once() {
            auto service =
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
            ssa::presentation::FilterPanelViewModel filters(service);
            auto* columns =
                qobject_cast<ssa::presentation::ColumnFilterViewModel*>(filters.columns());
            QVERIFY(columns != nullptr);
            auto* advanced =
                qobject_cast<ssa::presentation::FilterPanelAdvancedViewModel*>(filters.advanced());
            QVERIFY(advanced != nullptr);
            auto* text =
                qobject_cast<ssa::presentation::AdvancedTextFilterViewModel*>(advanced->text());
            QVERIFY(text != nullptr);
            columns->applyFilterFor("descricao_ssa", "bomba");
            columns->applyFilterFor("situacao", "=STE");
            text->setTextFilter("solicitante", "=Ana");
            QSignalSpy applied(&filters, &ssa::presentation::FilterPanelViewModel::applyRequested);

            QVERIFY(columns->filterByCellValue("descricao_ssa", "Bomba, motor", false));
            QCOMPARE(applied.size(), 1);
            QCOMPARE(QString::fromStdString(filters.columnFilters().at("descricao_ssa")),
                     QString(R"(=Bomba\, motor)"));
            QCOMPARE(QString::fromStdString(filters.columnFilters().at("situacao")),
                     QString("=STE"));

            // Same value again still applies (the table may show another query by then).
            QVERIFY(columns->filterByCellValue("descricao_ssa", "Bomba, motor", false));
            QCOMPARE(QString::fromStdString(filters.columnFilters().at("descricao_ssa")),
                     QString(R"(=Bomba\, motor)"));

            // The advanced text filter of the same column gives way, like any column filter.
            QVERIFY(columns->filterByCellValue("solicitante", "Bia", false));
            QCOMPARE(text->textFilter("solicitante"), QString(""));
            QCOMPARE(QString::fromStdString(filters.columnFilters().at("solicitante")),
                     QString("=Bia"));
        }

        void cell_filter_different_appends_to_the_column_filter() {
            auto service =
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
            ssa::presentation::FilterPanelViewModel filters(service);
            auto* columns =
                qobject_cast<ssa::presentation::ColumnFilterViewModel*>(filters.columns());
            QVERIFY(columns != nullptr);
            QSignalSpy applied(&filters, &ssa::presentation::FilterPanelViewModel::applyRequested);

            QVERIFY(columns->filterByCellValue("solicitante", "LEIVA, ANA", true));
            QVERIFY(columns->filterByCellValue("solicitante", "Bia", true));
            QCOMPARE(applied.size(), 2);
            QCOMPARE(QString::fromStdString(filters.columnFilters().at("solicitante")),
                     QString(R"(!=LEIVA\, ANA, !=Bia)"));

            // A value with a comma already in the list is found and not added twice.
            QVERIFY(!columns->filterByCellValue("solicitante", "LEIVA, ANA", true));
            QCOMPARE(applied.size(), 2);
            QCOMPARE(QString::fromStdString(filters.columnFilters().at("solicitante")),
                     QString(R"(!=LEIVA\, ANA, !=Bia)"));
        }

        void cell_filter_rejects_empty_value_and_derived_count_column() {
            auto service =
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
            ssa::presentation::FilterPanelViewModel filters(service);
            auto* columns =
                qobject_cast<ssa::presentation::ColumnFilterViewModel*>(filters.columns());
            QVERIFY(columns != nullptr);
            columns->applyFilterFor("situacao", "=STE");
            QSignalSpy applied(&filters, &ssa::presentation::FilterPanelViewModel::applyRequested);

            QVERIFY(columns->canFilterByCell("situacao"));
            QVERIFY(columns->canFilterByCell("data_cadastro"));
            for (const auto* key : {"qtd_derivadas", "id", "", "no_such_column"}) {
                QVERIFY2(!columns->canFilterByCell(key), key);
                QVERIFY2(!columns->filterByCellValue(key, "3", false), key);
            }
            // An empty cell never clears the filter the column already has.
            QVERIFY(!columns->filterByCellValue("situacao", "", false));
            QVERIFY(!columns->filterByCellValue("situacao", "   ", true));
            QCOMPARE(applied.size(), 0);
            QCOMPARE(filters.columnFilters().size(), std::size_t{1});
            QCOMPARE(QString::fromStdString(filters.columnFilters().at("situacao")),
                     QString("=STE"));
        }
    };

} // namespace

QTEST_GUILESS_MAIN(PresentationFilterSmokeTest)

#include "PresentationFilterSmokeTest.moc"
