// QtTest smoke tests of the stage indicators view model: card texts, the count of the search in
// front, recount only on a filter change, error, missing port, cancel and the SSA list of a card.
#include "presentation/StageIndicatorsViewModel.h"

#include <QDate>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTest>
#include <QVariantMap>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace {

    using ssa::domain::SsaPageRequest;
    using ssa::domain::SsaStage;
    using ssa::domain::StageIndicator;
    using ssa::presentation::StageIndicatorsViewModel;

    StageIndicator indicator(const SsaStage stage, const std::optional<std::int64_t> value,
                             const std::optional<std::int64_t> late = {},
                             std::vector<std::int64_t> trend = {}) {
        StageIndicator result;
        result.stage = stage;
        result.value = value;
        result.late = late;
        result.trend = std::move(trend);
        return result;
    }

    std::vector<StageIndicator> fourStages() {
        return {indicator(SsaStage::Emission, 12, {}, {3, 5, 4, 6, 5, 7}),
                indicator(SsaStage::Planning, 48), indicator(SsaStage::Programming, 31, 7),
                indicator(SsaStage::Execution, 120, 14)};
    }

    class FakeStagePort final : public ssa::ports::IStageIndicatorPort {
      public:
        [[nodiscard]] std::vector<StageIndicator>
        stageIndicators(const SsaPageRequest& request, const std::string& observedDate,
                        const std::stop_token stopToken) const override {
            {
                const std::scoped_lock lock(mutex_);
                ++calls_;
                lastRequest_ = request;
                lastDate_ = observedDate;
            }
            while (block && !stopToken.stop_requested()) {
                std::this_thread::sleep_for(std::chrono::milliseconds{1});
            }
            if (block) {
                throw std::system_error(std::make_error_code(std::errc::operation_canceled));
            }
            if (fail) {
                throw std::runtime_error("count failed");
            }
            return fourStages();
        }

        // One SSA per stage, numbered by the stage; the execution card counts 7 of them.
        [[nodiscard]] ssa::domain::StageSsaList
        stageSsas(const SsaPageRequest& request, const SsaStage stage, const std::size_t rowLimit,
                  const ssa::domain::StageSsaOrder order, const std::string& observedDate,
                  const std::stop_token stopToken) const override {
            {
                const std::scoped_lock lock(mutex_);
                lastRequest_ = request;
                listStages_.push_back(stage);
                lastLimit_ = rowLimit;
                listOrders_.push_back(order);
                lastListDate_ = observedDate;
            }
            if (stage == blockListOf) {
                while (!stopToken.stop_requested()) {
                    std::this_thread::sleep_for(std::chrono::milliseconds{1});
                }
                const std::scoped_lock lock(mutex_);
                ++stoppedLists_;
                throw std::system_error(std::make_error_code(std::errc::operation_canceled));
            }
            // A step that does not look at its stop, as a long database read between two checks.
            while (stage == holdListOf && !releaseHeld) {
                std::this_thread::sleep_for(std::chrono::milliseconds{1});
            }
            const auto number = std::to_string(static_cast<int>(stage));
            ssa::domain::StageSsaList list;
            list.rows.push_back(
                {"S" + number, "LOC" + number, "Desc " + number, stage == SsaStage::Execution});
            list.total = stage == SsaStage::Execution ? 7 : 1;
            return list;
        }

        [[nodiscard]] std::vector<SsaStage> listStages() const {
            const std::scoped_lock lock(mutex_);
            return listStages_;
        }

        [[nodiscard]] std::size_t lastLimit() const {
            const std::scoped_lock lock(mutex_);
            return lastLimit_;
        }

        [[nodiscard]] std::vector<ssa::domain::StageSsaOrder> listOrders() const {
            const std::scoped_lock lock(mutex_);
            return listOrders_;
        }

        [[nodiscard]] std::string lastListDate() const {
            const std::scoped_lock lock(mutex_);
            return lastListDate_;
        }

        [[nodiscard]] int stoppedLists() const {
            const std::scoped_lock lock(mutex_);
            return stoppedLists_;
        }

        [[nodiscard]] int calls() const {
            const std::scoped_lock lock(mutex_);
            return calls_;
        }

        [[nodiscard]] SsaPageRequest lastRequest() const {
            const std::scoped_lock lock(mutex_);
            return lastRequest_;
        }

        [[nodiscard]] std::string lastDate() const {
            const std::scoped_lock lock(mutex_);
            return lastDate_;
        }

        // Set before a refresh, never while a count runs.
        bool fail = false;
        bool block = false;
        // The list of this stage waits for its stop; set before the list is asked for.
        std::optional<SsaStage> blockListOf;
        // The list of this stage waits for releaseHeld and ignores its stop.
        std::optional<SsaStage> holdListOf;
        std::atomic_bool releaseHeld{false};

      private:
        mutable std::mutex mutex_;
        mutable int calls_ = 0;
        mutable SsaPageRequest lastRequest_;
        mutable std::string lastDate_;
        mutable std::vector<SsaStage> listStages_;
        mutable std::size_t lastLimit_ = 0;
        mutable int stoppedLists_ = 0;
        mutable std::vector<ssa::domain::StageSsaOrder> listOrders_;
        mutable std::string lastListDate_;
    };

    QVariantMap row(const QVariantList& rows, const int index) {
        return rows.at(index).toMap();
    }

    class StageIndicatorsViewModelTest final : public QObject {
        Q_OBJECT

      private slots:
        void display_rows_give_the_texts_of_each_card() {
            const auto rows = StageIndicatorsViewModel::displayRows(fourStages());

            QCOMPARE(rows.size(), 4);
            QCOMPARE(row(rows, 0).value("family").toString(), QString("Emiss\xC3\xA3o"));
            QCOMPARE(row(rows, 0).value("value").toString(), QString("12"));
            QCOMPARE(row(rows, 0).value("caption").toString(),
                     QString("pendentes de aprova\xC3\xA7\xC3\xA3o"));
            QCOMPARE(row(rows, 0).value("late").toString(), QString());
            QCOMPARE(row(rows, 0).value("trend").toList(),
                     (QVariantList{3LL, 5LL, 4LL, 6LL, 5LL, 7LL}));
            QCOMPARE(row(rows, 1).value("family").toString(), QString("Planejamento"));
            QCOMPARE(row(rows, 1).value("caption").toString(), QString("pendentes"));
            QVERIFY(row(rows, 1).value("trend").toList().isEmpty());
            QCOMPARE(row(rows, 2).value("family").toString(), QString("Programa\xC3\xA7\xC3\xA3o"));
            QCOMPARE(row(rows, 2).value("late").toString(), QString("7 em desvio"));
            QCOMPARE(row(rows, 3).value("family").toString(), QString("Execu\xC3\xA7\xC3\xA3o"));
            QCOMPARE(row(rows, 3).value("late").toString(), QString("14 atrasadas"));
        }

        void display_rows_use_the_singular_and_say_sem_dado() {
            const auto rows = StageIndicatorsViewModel::displayRows(
                {indicator(SsaStage::Emission, 1), indicator(SsaStage::Planning, 1),
                 indicator(SsaStage::Execution, 1, 1), indicator(SsaStage::Execution, 3),
                 indicator(SsaStage::Execution, {}), indicator(SsaStage::Programming, 0, 0)});

            QCOMPARE(row(rows, 0).value("caption").toString(),
                     QString("pendente de aprova\xC3\xA7\xC3\xA3o"));
            QCOMPARE(row(rows, 1).value("caption").toString(), QString("pendente"));
            QCOMPARE(row(rows, 2).value("late").toString(), QString("1 atrasada"));
            // SSAs in the stage, none with a known deadline class.
            QCOMPARE(row(rows, 3).value("late").toString(), QString("atrasadas: sem dado"));
            // A search without rows: no number, no caption, no late line. Owner 2026-12-17 (P157):
            // "Sem dados" (was "sem dado").
            QCOMPARE(row(rows, 4).value("value").toString(), QString("Sem dados"));
            QCOMPARE(row(rows, 4).value("caption").toString(), QString());
            QCOMPARE(row(rows, 4).value("late").toString(), QString());
            // Zero is a count.
            QCOMPARE(row(rows, 5).value("value").toString(), QString("0"));
            QCOMPARE(row(rows, 5).value("late").toString(), QString("0 em desvio"));
        }

        // Owner 2026-12-17 (P196): the Programacao card says how many wait after a partial
        // execution, in a line of its own; the other cards have none.
        void display_rows_give_the_partial_line_only_where_the_port_counted_it() {
            auto programming = indicator(SsaStage::Programming, 5, 2);
            programming.partial = 3;
            auto withoutRows = indicator(SsaStage::Programming, {});
            withoutRows.partial = 3;
            const auto rows = StageIndicatorsViewModel::displayRows(
                {programming, indicator(SsaStage::Execution, 9, 2), withoutRows});

            QCOMPARE(row(rows, 0).value("late").toString(), QString("2 em desvio"));
            QCOMPARE(row(rows, 0).value("partial").toString(),
                     QString("3 com execu\xC3\xA7\xC3\xA3o parcial"));
            QCOMPARE(row(rows, 1).value("partial").toString(), QString());
            QCOMPARE(row(rows, 2).value("partial").toString(), QString());
        }

        void display_rows_give_the_late_number_only_where_the_late_line_has_one() {
            // Owner 2026-12-04: the card color follows this number (none late, some late).
            const auto rows = StageIndicatorsViewModel::displayRows(
                {indicator(SsaStage::Emission, 4), indicator(SsaStage::Programming, 5, 0),
                 indicator(SsaStage::Execution, 9, 2), indicator(SsaStage::Execution, 3),
                 indicator(SsaStage::Programming, {})});

            // No late rule for the stage.
            QVERIFY(!row(rows, 0).value("lateCount").isValid());
            QCOMPARE(row(rows, 1).value("lateCount").toLongLong(), 0LL);
            QCOMPARE(row(rows, 2).value("lateCount").toLongLong(), 2LL);
            // "atrasadas: sem dado" and a search without rows have no number.
            QVERIFY(!row(rows, 3).value("lateCount").isValid());
            QVERIFY(!row(rows, 4).value("lateCount").isValid());
        }

        // Owner 2026-12-04 (item 8): the state of each card by the share of its late line, and
        // "none" where that line has no number.
        void display_rows_give_the_state_of_the_late_share() {
            const auto rows = StageIndicatorsViewModel::displayRows(
                {indicator(SsaStage::Emission, 4), indicator(SsaStage::Programming, 5, 0),
                 indicator(SsaStage::Execution, 100, 5), indicator(SsaStage::Execution, 100, 15),
                 indicator(SsaStage::Execution, 9, 2), indicator(SsaStage::Execution, 3)});

            QCOMPARE(row(rows, 0).value("state").toString(), QString("none"));
            QCOMPARE(row(rows, 1).value("state").toString(), QString("ok"));
            QCOMPARE(row(rows, 2).value("state").toString(), QString("warning"));
            QCOMPARE(row(rows, 3).value("state").toString(), QString("alert"));
            QCOMPARE(row(rows, 4).value("state").toString(), QString("late"));
            QCOMPARE(row(rows, 5).value("state").toString(), QString("none"));
        }

        void refresh_counts_the_search_in_front_off_the_gui_thread() {
            const auto port = std::make_shared<FakeStagePort>();
            SsaPageRequest request;
            request.searchText = "bomba";
            StageIndicatorsViewModel model(port, [&request] { return request; });
            QSignalSpy running(&model, &StageIndicatorsViewModel::runningChanged);

            model.refresh();

            QVERIFY(model.loading());
            QTRY_VERIFY_WITH_TIMEOUT(!model.loading(), 3000);
            QCOMPARE(model.indicators().size(), 4);
            QVERIFY(model.error().isEmpty());
            QCOMPARE(QString::fromStdString(port->lastRequest().searchText), QString("bomba"));
            QCOMPARE(QString::fromStdString(port->lastDate()),
                     QDate::currentDate().toString(Qt::ISODate));
            QTRY_COMPARE_WITH_TIMEOUT(running.count(), 1, 3000);
        }

        void refresh_if_filters_changed_skips_page_sort_and_columns() {
            const auto port = std::make_shared<FakeStagePort>();
            SsaPageRequest request;
            StageIndicatorsViewModel model(port, [&request] { return request; });
            model.refreshIfFiltersChanged();
            QTRY_VERIFY_WITH_TIMEOUT(!model.loading(), 3000);
            QCOMPARE(port->calls(), 1);

            request.pageIndex = 4;
            request.sort.columnKey = "situacao";
            request.visibleColumns = {"numero_ssa"};
            model.refreshIfFiltersChanged();
            QVERIFY(!model.loading());
            QCOMPARE(port->calls(), 1);

            request.columnFilters["setor_executor"] = "IEE3";
            model.refreshIfFiltersChanged();
            QTRY_VERIFY_WITH_TIMEOUT(!model.loading(), 3000);
            QCOMPARE(port->calls(), 2);

            // After an import the same filters count other rows.
            model.refresh();
            QTRY_VERIFY_WITH_TIMEOUT(!model.loading(), 3000);
            QCOMPARE(port->calls(), 3);
        }

        // Owner 2026-12-10: "atrasadas" is counted against today; a new day with the program
        // open counts once more, against the new day.
        void a_new_day_counts_again_once() {
            const auto port = std::make_shared<FakeStagePort>();
            StageIndicatorsViewModel model(port, [] { return SsaPageRequest{}; });
            const auto today = QDate::currentDate();
            model.refreshIfDayChanged(today.addDays(1));
            QCOMPARE(port->calls(), 0);

            model.refresh();
            QTRY_VERIFY_WITH_TIMEOUT(!model.loading(), 3000);
            QCOMPARE(port->calls(), 1);
            QCOMPARE(port->lastDate(), today.toString(Qt::ISODate).toStdString());
            model.refreshIfDayChanged(today);
            QCOMPARE(port->calls(), 1);

            model.refreshIfDayChanged(today.addDays(1));
            QTRY_VERIFY_WITH_TIMEOUT(!model.loading(), 3000);
            QCOMPARE(port->calls(), 2);
        }

        // Review 2026-12-04: each count scans every filtered row, so hidden cards count nothing;
        // shown again, they count the search in front once.
        void hidden_cards_count_nothing_and_count_once_shown_again() {
            const auto port = std::make_shared<FakeStagePort>();
            StageIndicatorsViewModel model(port, [] { return SsaPageRequest{}; });

            model.setShown(false);
            model.refreshIfFiltersChanged();
            model.refresh();
            QVERIFY(!model.loading());
            QVERIFY(!model.running());
            QCOMPARE(port->calls(), 0);

            model.setShown(true);
            QVERIFY(model.loading());
            QTRY_VERIFY_WITH_TIMEOUT(!model.loading(), 3000);
            QCOMPARE(port->calls(), 1);
            QCOMPARE(model.indicators().size(), 4);

            // A new page of the same search counts nothing again.
            model.refreshIfFiltersChanged();
            QVERIFY(!model.loading());
            QCOMPARE(port->calls(), 1);
        }

        void failed_count_reports_an_error_and_clears_the_cards() {
            const auto port = std::make_shared<FakeStagePort>();
            StageIndicatorsViewModel model(port, [] { return SsaPageRequest{}; });
            model.refresh();
            QTRY_VERIFY_WITH_TIMEOUT(!model.loading(), 3000);
            QCOMPARE(model.indicators().size(), 4);
            port->fail = true;
            QTest::ignoreMessage(QtWarningMsg,
                                 QRegularExpression("StageIndicatorsViewModel::refresh.*"));

            model.refresh();

            QTRY_VERIFY_WITH_TIMEOUT(!model.loading(), 3000);
            QCOMPARE(model.error(), QString("Falha ao carregar os indicadores"));
            QVERIFY(model.indicators().isEmpty());
        }

        void missing_port_reports_unavailable() {
            StageIndicatorsViewModel model(nullptr, [] { return SsaPageRequest{}; });
            QSignalSpy changed(&model, &StageIndicatorsViewModel::changed);

            model.refresh();

            QCOMPARE(changed.count(), 1);
            QVERIFY(!model.loading());
            QVERIFY(!model.running());
            QCOMPARE(model.error(), QString("Indicadores indispon\xC3\xADveis"));
            QVERIFY(model.indicators().isEmpty());
        }

        void cancel_stops_the_count_and_publishes_nothing() {
            const auto port = std::make_shared<FakeStagePort>();
            StageIndicatorsViewModel model(port, [] { return SsaPageRequest{}; });
            model.refresh();
            QTRY_VERIFY_WITH_TIMEOUT(!model.loading(), 3000);
            port->block = true;
            model.refresh();
            QTRY_COMPARE_WITH_TIMEOUT(port->calls(), 2, 3000);
            QVERIFY(model.loading());

            model.cancel();

            QVERIFY(!model.loading());
            QCOMPARE(model.error(), QString("Indicadores cancelados"));
            QVERIFY(model.indicators().isEmpty());
            QTRY_VERIFY_WITH_TIMEOUT(!model.running(), 3000);
            QVERIFY(model.indicators().isEmpty());
            QCOMPARE(model.error(), QString("Indicadores cancelados"));
        }

        // Owner 2026-12-16: a click on a card lists the SSAs it counts in the search in front.
        void ssa_list_publishes_the_rows_of_the_card_asked_for() {
            const auto port = std::make_shared<FakeStagePort>();
            SsaPageRequest request;
            request.searchText = "bomba";
            StageIndicatorsViewModel model(port, [&request] { return request; });
            QSignalSpy running(&model, &StageIndicatorsViewModel::runningChanged);

            model.loadSsaList(3);

            QVERIFY(model.ssaListLoading());
            QTRY_VERIFY_WITH_TIMEOUT(!model.ssaListLoading(), 3000);
            QVERIFY(model.ssaListError().isEmpty());
            QCOMPARE(port->listStages(), std::vector<SsaStage>{SsaStage::Execution});
            QCOMPARE(port->lastLimit(), ssa::domain::kStageSsaListLimit);
            QCOMPARE(QString::fromStdString(port->lastRequest().searchText), QString("bomba"));
            const auto rows = model.ssaList();
            QCOMPARE(rows.size(), 1);
            QCOMPARE(row(rows, 0).value("number").toString(), QString("S3"));
            QCOMPARE(row(rows, 0).value("location").toString(), QString("LOC3"));
            QCOMPARE(row(rows, 0).value("description").toString(), QString("Desc 3"));
            // The execution card counts 7 SSAs and the list holds 1: it was cut.
            QCOMPARE(model.ssaListTotal(), 7LL);
            QVERIFY(model.ssaListTruncated());
            QTRY_COMPARE_WITH_TIMEOUT(running.count(), 1, 3000);
            // The list counts no card.
            QCOMPARE(port->calls(), 0);
        }

        void a_second_ssa_list_replaces_the_first() {
            const auto port = std::make_shared<FakeStagePort>();
            port->blockListOf = SsaStage::Emission;
            StageIndicatorsViewModel model(port, [] { return SsaPageRequest{}; });
            model.loadSsaList(0);
            QTRY_COMPARE_WITH_TIMEOUT(port->listStages().size(), std::size_t{1}, 3000);

            model.loadSsaList(1);

            // The first list is stopped; only the second is published.
            QTRY_COMPARE_WITH_TIMEOUT(port->stoppedLists(), 1, 3000);
            QTRY_VERIFY_WITH_TIMEOUT(!model.ssaListLoading(), 3000);
            QTRY_VERIFY_WITH_TIMEOUT(!model.running(), 3000);
            // A late result of the first list would be published here.
            QTest::qWait(50);
            QCOMPARE(port->listStages(),
                     (std::vector<SsaStage>{SsaStage::Emission, SsaStage::Planning}));
            QCOMPARE(model.ssaList().size(), 1);
            QCOMPARE(row(model.ssaList(), 0).value("number").toString(), QString("S1"));
            QCOMPARE(model.ssaListTotal(), 1LL);
            QVERIFY(!model.ssaListTruncated());
            QVERIFY(model.ssaListError().isEmpty());
        }

        // Codex review 2026-12-16: a new count stops the list of the earlier search, and a list
        // reads the search the cards counted, not a newer one they have not counted yet.
        void a_new_count_stops_the_list_and_a_list_reads_the_counted_search() {
            const auto port = std::make_shared<FakeStagePort>();
            port->blockListOf = SsaStage::Emission;
            SsaPageRequest request;
            request.searchText = "velha";
            StageIndicatorsViewModel model(port, [&request] { return request; });
            model.refresh();
            QTRY_VERIFY_WITH_TIMEOUT(!model.loading(), 3000);
            model.loadSsaList(0);
            QTRY_COMPARE_WITH_TIMEOUT(port->listStages().size(), std::size_t{1}, 3000);

            request.searchText = "nova";
            model.refresh();

            QTRY_COMPARE_WITH_TIMEOUT(port->stoppedLists(), 1, 3000);
            QVERIFY(!model.ssaListLoading());
            QVERIFY(model.ssaList().isEmpty());
            QTRY_VERIFY_WITH_TIMEOUT(!model.loading(), 3000);
            request.searchText = "outra";
            model.loadSsaList(1);
            QTRY_VERIFY_WITH_TIMEOUT(!model.ssaListLoading(), 3000);
            QCOMPARE(QString::fromStdString(port->lastRequest().searchText), QString("nova"));
        }

        // pi review 2026-12-16: a list replaced by a newer one still runs until it sees its stop;
        // running() (the shutdown drain) waits for it and its end is announced.
        void running_waits_for_a_replaced_list_that_has_not_ended() {
            const auto port = std::make_shared<FakeStagePort>();
            port->holdListOf = SsaStage::Emission;
            StageIndicatorsViewModel model(port, [] { return SsaPageRequest{}; });
            // Runs before the model's destructor, which waits for the held list, on a failed check.
            const auto releaseOnExit = qScopeGuard([&port] { port->releaseHeld = true; });
            model.loadSsaList(0);
            QTRY_COMPARE_WITH_TIMEOUT(port->listStages().size(), std::size_t{1}, 3000);
            model.loadSsaList(1);
            QTRY_VERIFY_WITH_TIMEOUT(!model.ssaListLoading(), 3000);
            QCOMPARE(row(model.ssaList(), 0).value("number").toString(), QString("S1"));
            QSignalSpy running(&model, &StageIndicatorsViewModel::runningChanged);

            QVERIFY(model.running());

            port->releaseHeld = true;
            QTRY_VERIFY_WITH_TIMEOUT(!model.running(), 3000);
            QCOMPARE(running.count(), 1);
            // The replaced list published nothing.
            QCOMPARE(row(model.ssaList(), 0).value("number").toString(), QString("S1"));
        }

        // Owner 2026-12-17 (P182 (2) and (3)): the list opens worst case first, a header sorts
        // A-Z then Z-A, the stage title goes back to the worst case; the overdue mark of each
        // row is measured to the day the cards counted.
        void ssa_list_opens_worst_case_first_and_sorts_by_header() {
            using Order = ssa::domain::StageSsaOrder;
            const auto port = std::make_shared<FakeStagePort>();
            StageIndicatorsViewModel model(port, [] { return SsaPageRequest{}; });
            model.refresh();
            QTRY_VERIFY_WITH_TIMEOUT(!model.loading(), 3000);
            const auto waitList = [&model] {
                QTRY_VERIFY_WITH_TIMEOUT(!model.ssaListLoading(), 3000);
            };

            model.loadSsaList(3);
            waitList();
            QCOMPARE(model.ssaListSortColumn(), QString());
            // The day the cards counted, not the clock: a run that crosses midnight still passes
            // (cubic review of PR #22).
            QCOMPARE(port->lastListDate(), port->lastDate());
            QVERIFY(!port->lastDate().empty());
            QCOMPARE(row(model.ssaList(), 0).value("overdue").toBool(), true);

            model.sortSsaList("number");
            waitList();
            QCOMPARE(model.ssaListSortColumn(), QString("number"));
            QVERIFY(model.ssaListSortAscending());
            model.sortSsaList("number");
            waitList();
            QVERIFY(!model.ssaListSortAscending());
            model.sortSsaList("location");
            waitList();
            QCOMPARE(model.ssaListSortColumn(), QString("location"));
            QVERIFY(model.ssaListSortAscending());
            model.sortSsaListByWorstCase();
            waitList();
            QCOMPARE(model.ssaListSortColumn(), QString());
            // Another card opens worst case first again.
            model.sortSsaList("number");
            waitList();
            model.loadSsaList(0);
            waitList();
            QCOMPARE(row(model.ssaList(), 0).value("overdue").toBool(), false);

            QCOMPARE(
                port->listOrders(),
                (std::vector<Order>{Order::WorstCase, Order::NumberAscending,
                                    Order::NumberDescending, Order::LocationAscending,
                                    Order::WorstCase, Order::NumberAscending, Order::WorstCase}));
        }
    };

} // namespace

QTEST_GUILESS_MAIN(StageIndicatorsViewModelTest)

#include "StageIndicatorsViewModelTest.moc"
