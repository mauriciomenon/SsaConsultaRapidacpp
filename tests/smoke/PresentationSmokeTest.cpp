// QtTest smoke tests of the main view model: table, details, timeline, sort, columns, workflows.
#include "MeasuredWait.h"
#include "PresentationSmokeFakes.h"
#include "qt/FilesystemPath.h"
#include "qt/StringList.h"

#include "application/ActivityAnalyticsService.h"
#include "application/SsaWorkflowService.h"
#include "domain/ColumnCatalog.h"
#include "domain/SsaTypes.h"
#include "ports/IActivityAnalyticsPort.h"
#include "ports/IStageIndicatorPort.h"
#include "presentation/AdvancedDerivationFilterViewModel.h"
#include "presentation/AdvancedTextFilterViewModel.h"
#include "presentation/AdvancedWeekFilterViewModel.h"
#include "presentation/BackgroundTask.h"
#include "presentation/BrowseQueryState.h"
#include "presentation/BrowseRequestCoordinator.h"
#include "presentation/DerivadasGraphModel.h"
#include "presentation/DetailsViewModel.h"
#include "presentation/ExportViewModel.h"
#include "presentation/FilterPanelAdvancedViewModel.h"
#include "presentation/FilterPanelViewModel.h"
#include "presentation/MainPreferenceFlowCoordinator.h"
#include "presentation/MainViewModel.h"
#include "presentation/PageQueryCoordinator.h"
#include "presentation/SearchViewModel.h"
#include "presentation/SsaColumnDisplayCatalog.h"
#include "presentation/SsaRecordValueFormatter.h"
#include "presentation/SsaTableModel.h"
#include "presentation/SsaTimelineViewModel.h"
#include "presentation/StatusViewModel.h"
#include "query/SsaQueryService.h"

#include <QChar>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QList>
#include <QObject>
#include <QRectF>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QSizeF>
#include <QString>
#include <QTest>
#include <QThreadPool>
#include <QTimer>
#include <QUrl>
#include <QVariantMap>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace {

    using ssa::tests::presentation_smoke::CapturingDerivadasPort;
    using ssa::tests::presentation_smoke::CapturingImportPort;
    using ssa::tests::presentation_smoke::CapturingMaintenancePort;
    using ssa::tests::presentation_smoke::FakeCommands;
    using ssa::tests::presentation_smoke::FakePreferences;
    using ssa::tests::presentation_smoke::FakeRepository;
    using ssa::tests::presentation_smoke::FakeRepositoryConfig;

    class DelayedTerminalExportPort final : public ssa::ports::IExportPort {
      public:
        ssa::ports::WorkflowResult
        exportFilteredList(const ssa::ports::ExportFilteredListRequest&,
                           const std::stop_token stopToken = {}) override {
            started_.store(true, std::memory_order_release);
            while (!stopToken.stop_requested()) {
                std::this_thread::yield();
            }
            stopObserved_.store(true, std::memory_order_release);
            std::unique_lock lock(mutex_);
            condition_.wait(lock, [this] { return release_; });
            return {ssa::ports::WorkflowStatus::Canceled, "Exportacao cancelada"};
        }

        void release() {
            {
                const std::scoped_lock lock(mutex_);
                release_ = true;
            }
            condition_.notify_all();
        }

        [[nodiscard]] bool started() const {
            return started_.load(std::memory_order_acquire);
        }

        [[nodiscard]] bool stopObserved() const {
            return stopObserved_.load(std::memory_order_acquire);
        }

      private:
        std::atomic_bool started_{false};
        std::atomic_bool stopObserved_{false};
        std::mutex mutex_;
        std::condition_variable condition_;
        bool release_{false};
    };

    class SlowDetailsRepository final : public ssa::ports::ISsaRepository {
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
        derivadasDiretas(const ssa::domain::SsaNumber& number,
                         const std::stop_token stopToken = {}) const override {
            if (number.value() == "error") {
                throw std::runtime_error("relation query failed");
            }
            if (number.value() == "202500001") {
                firstStarted_.store(true, std::memory_order_release);
                const auto deadline =
                    std::chrono::steady_clock::now() + std::chrono::milliseconds{500};
                while (!stopToken.stop_requested() && std::chrono::steady_clock::now() < deadline) {
                    std::this_thread::yield();
                }
                std::this_thread::sleep_for(std::chrono::milliseconds{200});
                firstFinished_.store(true, std::memory_order_release);
                if (stopToken.stop_requested()) {
                    throw std::system_error(std::make_error_code(std::errc::operation_canceled));
                }
                return {{"old-child", "APV"}};
            }
            secondStarted_.store(true, std::memory_order_release);
            return {{"new-child", "SES"}};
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

        [[nodiscard]] bool firstStarted() const {
            return firstStarted_.load(std::memory_order_acquire);
        }

        [[nodiscard]] bool firstFinished() const {
            return firstFinished_.load(std::memory_order_acquire);
        }

        [[nodiscard]] bool secondStarted() const {
            return secondStarted_.load(std::memory_order_acquire);
        }

      private:
        mutable std::atomic_bool firstStarted_{false};
        mutable std::atomic_bool firstFinished_{false};
        mutable std::atomic_bool secondStarted_{false};
    };

    // P114: the first page query only ends some time after its stop is requested.
    class SlowCancelPageRepository final : public ssa::ports::ISsaRepository {
      public:
        ssa::domain::SsaPageResult page(const ssa::domain::SsaPageRequest& request,
                                        const std::stop_token stopToken = {}) const override {
            if (request.pageIndex == 0) {
                firstStarted_.store(true, std::memory_order_release);
                while (!stopToken.stop_requested()) {
                    std::this_thread::yield();
                }
                std::this_thread::sleep_for(std::chrono::milliseconds{200});
                throw std::system_error(std::make_error_code(std::errc::operation_canceled));
            }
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

        ssa::ports::SsaReadResult readAll(const ssa::domain::SsaPageRequest&,
                                          ssa::ports::SsaRecordConsumer,
                                          std::stop_token = {}) const override {
            return {};
        }

        [[nodiscard]] bool firstStarted() const {
            return firstStarted_.load(std::memory_order_acquire);
        }

      private:
        mutable std::atomic_bool firstStarted_{false};
    };

    // P102: one SSA with a situation band and the open then closed state of a partial.
    class FakeTimelinePort final : public ssa::ports::ISsaTimelinePort {
      public:
        [[nodiscard]] ssa::ports::SsaTimelineData timeline(const std::string& numeroSsa,
                                                           std::stop_token) const override {
            if (numeroSsa != "202505410") {
                return {};
            }
            const std::map<std::string, std::string> open{{"desde", "09/07/2026 11:07:52"},
                                                          {"ate", "09/07/2029 11:07:52"},
                                                          {"situacao_da_parcial", "APP"}};
            auto closed = open;
            closed["ate"] = "28/08/2026 09:16:37";
            return {{{"2026-07-01 08:00:00", "SEE"}},
                    {{"parciais", 14, "Parcial #14", open, "2026-07-10T14:09:00"},
                     {"parciais", 14, "Parcial #14", closed, "2026-11-04T09:18:00"}}};
        }
    };

    // Holds the query until the test releases it, and keeps the stop token it was given.
    class HeldTimelinePort final : public ssa::ports::ISsaTimelinePort {
      public:
        [[nodiscard]] ssa::ports::SsaTimelineData timeline(const std::string&,
                                                           std::stop_token token) const override {
            {
                const std::scoped_lock lock(mutex_);
                token_ = token;
            }
            started.store(true);
            while (!released.load()) {
                std::this_thread::sleep_for(std::chrono::milliseconds{5});
            }
            return {};
        }

        [[nodiscard]] bool stopRequested() const {
            const std::scoped_lock lock(mutex_);
            return token_.stop_requested();
        }

        mutable std::atomic_bool started{false};
        std::atomic_bool released{false};

      private:
        mutable std::mutex mutex_;
        mutable std::stop_token token_;
    };

    // One parent plus childCount children of the target "T".
    QVariantList derivadasRelations(const int childCount) {
        QVariantList relations{QVariantMap{{QStringLiteral("ssa"), QStringLiteral("P")},
                                           {QStringLiteral("role"), QStringLiteral("parent")}}};
        for (int index = 0; index < childCount; ++index) {
            relations.push_back(
                QVariantMap{{QStringLiteral("ssa"), QStringLiteral("C%1").arg(index)},
                            {QStringLiteral("role"), QStringLiteral("child")}});
        }
        return relations;
    }

    // Owner 2026-12-03 (A33, A34): preferences that can also copy themselves and read another
    // file. The copy keeps the content it had and how many saves came before it.
    class OptionsFilePreferences final : public ssa::ports::IUserPreferencesStore {
      public:
        explicit OptionsFilePreferences(ssa::ports::UserPreferencesSnapshot initial = {})
            : snapshot_(std::move(initial)) {}

        ssa::ports::UserPreferencesSnapshot load(std::stop_token = {}) const override {
            const std::scoped_lock lock(mutex_);
            return snapshot_;
        }

        void save(const ssa::ports::UserPreferencesSnapshot& snapshot,
                  std::stop_token = {}) const override {
            const std::scoped_lock lock(mutex_);
            if (!saveError_.empty()) {
                throw std::runtime_error(saveError_);
            }
            snapshot_ = snapshot;
            ++saveCount_;
        }

        std::optional<std::filesystem::path> backup() const override {
            const std::scoped_lock lock(mutex_);
            if (!backupError_.empty()) {
                throw std::runtime_error(backupError_);
            }
            backupContent_ = snapshot_;
            savesAtBackup_ = saveCount_;
            return std::filesystem::path{"ssa_cpp_preferences.backup-20261203-120000.json"};
        }

        ssa::ports::UserPreferencesSnapshot loadFile(const std::filesystem::path&) const override {
            const std::scoped_lock lock(mutex_);
            if (!fileError_.empty()) {
                throw std::runtime_error(fileError_);
            }
            return file_;
        }

        void failSave(std::string message) {
            const std::scoped_lock lock(mutex_);
            saveError_ = std::move(message);
        }

        void failBackup(std::string message) {
            const std::scoped_lock lock(mutex_);
            backupError_ = std::move(message);
        }

        void setFile(ssa::ports::UserPreferencesSnapshot file) {
            const std::scoped_lock lock(mutex_);
            file_ = std::move(file);
        }

        void failFile(std::string message) {
            const std::scoped_lock lock(mutex_);
            fileError_ = std::move(message);
        }

        [[nodiscard]] ssa::ports::UserPreferencesSnapshot snapshot() const {
            const std::scoped_lock lock(mutex_);
            return snapshot_;
        }

        [[nodiscard]] int saveCount() const {
            const std::scoped_lock lock(mutex_);
            return saveCount_;
        }

        [[nodiscard]] std::optional<ssa::ports::UserPreferencesSnapshot> backupContent() const {
            const std::scoped_lock lock(mutex_);
            return backupContent_;
        }

        [[nodiscard]] int savesAtBackup() const {
            const std::scoped_lock lock(mutex_);
            return savesAtBackup_;
        }

      private:
        mutable ssa::ports::UserPreferencesSnapshot snapshot_;
        mutable std::optional<ssa::ports::UserPreferencesSnapshot> backupContent_;
        ssa::ports::UserPreferencesSnapshot file_;
        std::string saveError_;
        std::string backupError_;
        std::string fileError_;
        mutable int saveCount_{0};
        mutable int savesAtBackup_{-1};
        mutable std::mutex mutex_;
    };

    // A saved filter, column width and SAM sector that no option restore or import may touch.
    ssa::ports::UserPreferencesSnapshot preferencesWithFiltersWidthsAndSam() {
        auto snapshot = ssa::ports::defaultUserPreferences();
        snapshot.savedFilters = {ssa::ports::SavedFilterSnapshot{
            .name = "meu filtro",
            .filters = ssa::ports::FilterPreferencesSnapshot{.searchText = "svp"}}};
        snapshot.columnWidths = {{"situacao", 90}};
        snapshot.samRefresh.executorSectors = "IEE3,MEL4";
        return snapshot;
    }

    // A main view model over empty fakes, its settings and its preferences flow (the P157 (9)
    // slots; jscpd counted the five setup lines as new copies).
    struct PreferencesFlowFixture {
        std::shared_ptr<FakePreferences> preferences = std::make_shared<FakePreferences>();
        ssa::presentation::MainViewModel model{
            std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>()),
            std::make_shared<FakeCommands>(), preferences};
        ssa::presentation::UiSettingsViewModel* ui = model.ui();
        ssa::presentation::MainPreferenceFlowCoordinator* flow =
            qobject_cast<ssa::presentation::MainPreferenceFlowCoordinator*>(model.preferenceFlow());
    };

    class PresentationSmokeTest final : public QObject {
        Q_OBJECT

      private slots:
        // P194 (2026-12-17): the window waits of the GUI tests follow the speed the runner
        // exports; a value out of the runner's range, or none, leaves the base.
        void window_expose_wait_follows_the_speed_the_runner_exports() {
            const QByteArray saved = qgetenv("SSA_TEST_SPEED_PERCENT");
            const bool wasSet = qEnvironmentVariableIsSet("SSA_TEST_SPEED_PERCENT");
            const auto restore = qScopeGuard([&] {
                if (wasSet) {
                    qputenv("SSA_TEST_SPEED_PERCENT", saved);
                } else {
                    qunsetenv("SSA_TEST_SPEED_PERCENT");
                }
            });
            const int base = ssa::tests::kWindowExposeBaseMs;
            // The QML load waits use the same factor (P194, 2026-12-21).
            const int loadBase = ssa::tests::kQmlLoadBaseMs;
            qunsetenv("SSA_TEST_SPEED_PERCENT");
            QCOMPARE(ssa::tests::windowExposeWaitMs(), base);
            QCOMPARE(ssa::tests::qmlLoadWaitMs(), loadBase);
            qputenv("SSA_TEST_SPEED_PERCENT", "121");
            QCOMPARE(ssa::tests::windowExposeWaitMs(), (base * 121 + 99) / 100);
            QCOMPARE(ssa::tests::qmlLoadWaitMs(), (loadBase * 121 + 99) / 100);
            qputenv("SSA_TEST_SPEED_PERCENT", "300");
            QCOMPARE(ssa::tests::windowExposeWaitMs(), base * 3);
            QCOMPARE(ssa::tests::qmlLoadWaitMs(), loadBase * 3);
            for (const char* outOfRange : {"99", "301", "fast"}) {
                qputenv("SSA_TEST_SPEED_PERCENT", outOfRange);
                QCOMPARE(ssa::tests::windowExposeWaitMs(), base);
                QCOMPARE(ssa::tests::qmlLoadWaitMs(), loadBase);
            }
        }

        // The details window opens near 885 px wide with a 226 px tall graph panel.
        void derivadas_graph_uses_the_horizontal_layout_when_it_fits_the_viewport() {
            ssa::presentation::DerivadasGraphModel model;
            model.setViewportSize(850, 226);
            model.buildFromRelations(QStringLiteral("T"), derivadasRelations(2));

            QCOMPARE(model.orientation(), QStringLiteral("horizontal"));
            QVERIFY(model.graphWidth() <= 850);
            QVERIFY(model.graphHeight() <= 226);
        }

        void derivadas_graph_keeps_the_vertical_layout_when_the_horizontal_one_overflows() {
            ssa::presentation::DerivadasGraphModel model;
            model.buildFromRelations(QStringLiteral("T"), derivadasRelations(5));
            QSignalSpy changed(&model, &ssa::presentation::DerivadasGraphModel::graphChanged);

            model.setViewportSize(850, 226);
            QCOMPARE(model.orientation(), QStringLiteral("vertical"));
            QCOMPARE(changed.count(), 1);

            // Above the width threshold the old rule still picks horizontal, even overflowing.
            model.setViewportSize(950, 100);
            QCOMPARE(model.orientation(), QStringLiteral("horizontal"));
            QVERIFY(model.graphHeight() > 100);
            QCOMPARE(changed.count(), 2);
        }

        void derivadas_graph_reevaluates_the_layout_when_the_relations_change() {
            ssa::presentation::DerivadasGraphModel model;
            model.setViewportSize(850, 226);

            model.buildFromRelations(QStringLiteral("T"), derivadasRelations(5));
            QCOMPARE(model.orientation(), QStringLiteral("vertical"));
            model.buildFromRelations(QStringLiteral("T"), derivadasRelations(2));
            QCOMPARE(model.orientation(), QStringLiteral("horizontal"));
            model.buildFromRelations(QStringLiteral("T"), derivadasRelations(5));
            QCOMPARE(model.orientation(), QStringLiteral("vertical"));
        }

        // Review of PR #22: in both layouts each edge leaves the border of its source node
        // and reaches the border of its target node, with its bend between them; the bend all the
        // edges from the target to its children share is one junction with that many branches.
        void derivadas_graph_edges_run_from_border_to_border_in_both_layouts() {
            // The graph panel of the details window (see the layout tests above).
            constexpr qreal kViewportWidth = 850;
            constexpr qreal kViewportHeight = 226;
            constexpr int kHorizontalChildren = 2;
            constexpr int kVerticalChildren = 5;
            for (const int children : {kHorizontalChildren, kVerticalChildren}) {
                ssa::presentation::DerivadasGraphModel model;
                model.setViewportSize(kViewportWidth, kViewportHeight);
                model.buildFromRelations(QStringLiteral("T"), derivadasRelations(children));
                const bool vertical = model.orientation() == QStringLiteral("vertical");
                QCOMPARE(vertical, children == kVerticalChildren);
                QHash<QString, QPointF> centers;
                for (int index = 0; index < model.rowCount(); ++index) {
                    centers.insert(model.nodeSsa(index), model.nodeCenter(index));
                }
                const qreal halfWidth = model.nodeWidth() / 2.0;
                const qreal halfHeight = model.nodeHeight() / 2.0;
                const auto edges = model.edges();
                QCOMPARE(edges.size(), children + 1);
                for (const auto& value : edges) {
                    const auto edge = value.toMap();
                    const auto from = centers.value(edge.value("from").toString());
                    const auto to = centers.value(edge.value("to").toString());
                    const qreal fromX = edge.value("fromX").toReal();
                    const qreal fromY = edge.value("fromY").toReal();
                    const qreal toX = edge.value("toX").toReal();
                    const qreal toY = edge.value("toY").toReal();
                    if (vertical) {
                        QCOMPARE(fromX, from.x());
                        QCOMPARE(fromY, from.y() + halfHeight);
                        QCOMPARE(toX, to.x());
                        QCOMPARE(toY, to.y() - halfHeight);
                        const qreal bend = edge.value("routeY").toReal();
                        QVERIFY(std::min(fromY, toY) <= bend && bend <= std::max(fromY, toY));
                    } else {
                        const qreal side = from.x() <= to.x() ? halfWidth : -halfWidth;
                        QCOMPARE(fromX, from.x() + side);
                        QCOMPARE(fromY, from.y());
                        QCOMPARE(toX, to.x() - side);
                        QCOMPARE(toY, to.y());
                        const qreal bend = edge.value("routeX").toReal();
                        QVERIFY(std::min(fromX, toX) <= bend && bend <= std::max(fromX, toX));
                    }
                }
                // The junctions are exactly the bend points two or more edges share, with their
                // count.
                QMap<QPair<qreal, qreal>, int> shared;
                for (const auto& value : edges) {
                    const auto edge = value.toMap();
                    const qreal x =
                        vertical ? edge.value("fromX").toReal() : edge.value("routeX").toReal();
                    const qreal y =
                        vertical ? edge.value("routeY").toReal() : edge.value("fromY").toReal();
                    ++shared[{x, y}];
                }
                QMap<QPair<qreal, qreal>, int> expected;
                for (auto it = shared.cbegin(); it != shared.cend(); ++it) {
                    if (it.value() >= 2) {
                        expected.insert(it.key(), it.value());
                    }
                }
                QMap<QPair<qreal, qreal>, int> junctions;
                for (const auto& value : model.junctions()) {
                    const auto junction = value.toMap();
                    junctions.insert({junction.value("x").toReal(), junction.value("y").toReal()},
                                     junction.value("branchCount").toInt());
                }
                QCOMPARE(junctions, expected);
            }
        }

        void timeline_tab_lists_situations_and_every_state_of_an_event() {
            ssa::presentation::SsaTimelineViewModel model(std::make_shared<FakeTimelinePort>());

            model.load(QStringLiteral(" 202505410 "));

            QTRY_VERIFY_WITH_TIMEOUT(!model.loading(), 3000);
            QVERIFY(model.error().isEmpty());
            const auto rows = model.entries();
            QCOMPARE(rows.size(), 3);
            // Owner request 2026-11-12 (item 10) changed these assertions: newest first, no
            // "#" in the label, no seconds, no "situacao:" tag and no "visto em" line.
            QCOMPARE(rows[2].toMap().value("title").toString(),
                     QStringLiteral("Situa\u00E7\u00E3o SEE"));
            // Owner 2026-11-25: a snapshot time says what is known ("ate" for the first state).
            QCOMPARE(rows[2].toMap().value("when").toString(),
                     QStringLiteral("at\u00E9 01/07/2026 08:00"));
            const auto open = rows[1].toMap();
            // Owner 2026-11-12 (second review): "1 de 2" without "estado"; the partial's own
            // situation goes after the date (state), not in the detail.
            QCOMPARE(open.value("title").toString(), QStringLiteral("Parcial 14"));
            QCOMPARE(open.value("version").toString(), QStringLiteral("1 de 2"));
            QCOMPARE(open.value("state").toString(), QStringLiteral("APP"));
            QCOMPARE(open.value("detail").toString(),
                     QStringLiteral("de 09/07/2026 11:07 at\u00E9 09/07/2029 11:07"));
            QVERIFY(!open.contains(QStringLiteral("seen")));
            QCOMPARE(rows[0].toMap().value("version").toString(), QStringLiteral("2 de 2"));
            QCOMPARE(rows[2].toMap().value("state").toString(), QString());

            ssa::presentation::SsaTimelineViewModel unavailable(nullptr);
            unavailable.load(QStringLiteral("202505410"));
            QCOMPARE(unavailable.error(), QStringLiteral("Linha do tempo indispon\u00EDvel"));
        }

        void timeline_transitions_pair_situation_changes_with_the_time_between() {
            class TransitionsPort final : public ssa::ports::ISsaTimelinePort {
              public:
                [[nodiscard]] ssa::ports::SsaTimelineData timeline(const std::string&,
                                                                   std::stop_token) const override {
                    return {{{"2026-07-27 09:00:00", "SPG"},
                             {"2026-07-28 09:00:00", "spg"},
                             {"2026-07-29 09:40:00", "SEE"},
                             {"2026-07-29 10:05:00", "STE"}},
                            {}};
                }
            };
            ssa::presentation::SsaTimelineViewModel model(std::make_shared<TransitionsPort>());

            model.load(QStringLiteral("202600001"));
            QTRY_VERIFY_WITH_TIMEOUT(!model.loading(), 3000);

            // Oldest first, like the SAM Transicoes tab; the time drops the seconds.
            const auto rows = model.transitions();
            QCOMPARE(rows.size(), 2);
            const auto first = rows[0].toMap();
            QCOMPARE(first.value("fromCode").toString(), QStringLiteral("SPG"));
            QCOMPARE(first.value("fromName").toString(), QStringLiteral("Servico Programado"));
            // Owner 2026-11-25: snapshot times as the known span, elapsed time marked with "~".
            QCOMPARE(first.value("fromWhen").toString(),
                     QStringLiteral("at\u00E9 27/07/2026 09:00"));
            QCOMPARE(first.value("toCode").toString(), QStringLiteral("SEE"));
            QCOMPARE(first.value("toWhen").toString(),
                     QStringLiteral("entre 28/07/2026 09:00 e 29/07/2026 09:40"));
            QCOMPARE(first.value("elapsed").toString(), QStringLiteral("~2 d 0 h"));
            QCOMPARE(rows[1].toMap().value("elapsed").toString(), QStringLiteral("~25 min"));
            const auto svg = model.transitionsSvg();
            QVERIFY(svg.startsWith(QStringLiteral("<svg ")));
            QCOMPARE(svg.count(QStringLiteral("<rect x=")), 4);
            QVERIFY(svg.contains(QStringLiteral(">~25 min</text>")));

            // A cleared SSA leaves no transitions behind.
            model.load({});
            QVERIFY(model.transitions().isEmpty());
        }

        // P1 (owner, 2026-11-24): each situation time says where it came from; the screen keeps
        // hours and minutes (D3), the elapsed time runs between the times shown.
        void timeline_shows_where_each_situation_time_came_from() {
            class EntryPort final : public ssa::ports::ISsaTimelinePort {
              public:
                [[nodiscard]] ssa::ports::SsaTimelineData timeline(const std::string&,
                                                                   std::stop_token) const override {
                    return {{{"2026-07-27 09:00:00", "SPG", ""},
                             {"2026-08-03 09:30:00", "SEE", "2026-07-29 08:03:45"}},
                            {}};
                }
            };
            ssa::presentation::SsaTimelineViewModel model(std::make_shared<EntryPort>());

            model.load(QStringLiteral("202610534"));
            QTRY_VERIFY_WITH_TIMEOUT(!model.loading(), 3000);

            const auto transition = model.transitions().at(0).toMap();
            // Owner 2026-11-25: "primeira planilha" gave way to the known span and "~".
            QCOMPARE(transition.value("fromWhen").toString(),
                     QStringLiteral("at\u00E9 27/07/2026 09:00"));
            QCOMPARE(transition.value("fromSource").toString(), QString());
            QCOMPARE(transition.value("toWhen").toString(), QStringLiteral("29/07/2026 08:03"));
            QCOMPARE(transition.value("toSource").toString(),
                     QStringLiteral("hora do relat\u00F3rio"));
            QCOMPARE(transition.value("elapsed").toString(), QStringLiteral("~1 d 23 h"));
            const auto newest = model.entries().at(0).toMap();
            QCOMPARE(newest.value("when").toString(), QStringLiteral("29/07/2026 08:03"));
            QCOMPARE(newest.value("whenSource").toString(),
                     QStringLiteral("hora do relat\u00F3rio"));
            const auto svg = model.transitionsSvg();
            QVERIFY(svg.contains(QStringLiteral("29/07/2026 08:03 - hora do relat\u00F3rio")));
            QVERIFY(svg.contains(QStringLiteral(">at\u00E9 27/07/2026 09:00</text>")));
        }

        // Owner 2026-11-25: each situation says how long the SSA stayed there; the current one
        // up to its last snapshot, "~" when a side is a snapshot time.
        void timeline_shows_how_long_each_situation_lasted() {
            class StayPort final : public ssa::ports::ISsaTimelinePort {
              public:
                [[nodiscard]] ssa::ports::SsaTimelineData timeline(const std::string&,
                                                                   std::stop_token) const override {
                    return {{{"2026-07-27 09:00:00", "SPG", ""},
                             {"2026-08-03 09:30:00", "SEE", "2026-07-29 08:03:45"},
                             {"2026-08-04 10:00:00", "SEE", ""}},
                            {}};
                }
            };
            ssa::presentation::SsaTimelineViewModel model(std::make_shared<StayPort>());

            model.load(QStringLiteral("202610534"));
            QTRY_VERIFY_WITH_TIMEOUT(!model.loading(), 3000);

            const auto rows = model.entries();
            QCOMPARE(rows.size(), 2);
            QCOMPARE(rows[0].toMap().value("detail").toString(),
                     QStringLiteral("Tempo nesta situa\u00E7\u00E3o: 6 d 1 h at\u00E9 a "
                                    "\u00FAltima planilha (04/08/2026 10:00)"));
            QCOMPARE(rows[1].toMap().value("detail").toString(),
                     QStringLiteral("Tempo nesta situa\u00E7\u00E3o: ~1 d 23 h"));
            QCOMPARE(rows[1].toMap().value("whenSource").toString(), QString());
        }

        // P122 (owner, 2026-11-29): a closed wait record no snapshot saw shows as a band marked
        // "pelo registro", its stay exact from its start to its end.
        void timeline_marks_a_band_known_only_from_its_record() {
            class RecordPort final : public ssa::ports::ISsaTimelinePort {
              public:
                [[nodiscard]] ssa::ports::SsaTimelineData timeline(const std::string&,
                                                                   std::stop_token) const override {
                    return {
                        {{"2026-11-08 09:00:00", "SPG", ""}, {"2026-11-11 10:00:00", "SEE", ""}},
                        {{"numero_desvios",
                          1,
                          "Desvio #1",
                          {{"desde", "09/11/2026 07:50:39"},
                           {"ate", "09/11/2029 07:50:39"},
                           {"ate_2", "10/11/2026 09:39:02"},
                           {"situacao_de_desvio", "(AMP)"}},
                          "2026-11-25T09:07:00"}}};
                }
            };
            ssa::presentation::SsaTimelineViewModel model(std::make_shared<RecordPort>());

            model.load(QStringLiteral("202615865"));
            QTRY_VERIFY_WITH_TIMEOUT(!model.loading(), 3000);

            QVariantMap wait;
            for (const auto& row : model.entries()) {
                if (row.toMap().value("title").toString() ==
                    QStringLiteral("Situa\u00E7\u00E3o AMP")) {
                    wait = row.toMap();
                }
            }
            QCOMPARE(wait.value("when").toString(), QStringLiteral("09/11/2026 07:50"));
            QCOMPARE(wait.value("whenSource").toString(), QStringLiteral("pelo registro"));
            QCOMPARE(wait.value("detail").toString(),
                     QStringLiteral("Tempo nesta situa\u00E7\u00E3o: 1 d 1 h"));
            const auto transitions = model.transitions();
            QCOMPARE(transitions.size(), 2);
            QCOMPARE(transitions[0].toMap().value("toSource").toString(),
                     QStringLiteral("pelo registro"));
            const auto leaving = transitions[1].toMap();
            QCOMPARE(leaving.value("fromSource").toString(), QStringLiteral("pelo registro"));
            QCOMPARE(leaving.value("elapsed").toString(), QStringLiteral("1 d 1 h"));
            QCOMPARE(leaving.value("toWhen").toString(),
                     QStringLiteral("entre 10/11/2026 09:39 e 11/11/2026 10:00"));
        }

        void timeline_cleared_before_the_query_ends_stays_empty() {
            ssa::presentation::SsaTimelineViewModel model(std::make_shared<FakeTimelinePort>());

            // P114: the first query finishes after the clear; its rows must not come back.
            model.load(QStringLiteral("202505410"));
            model.load({});
            QVERIFY(QThreadPool::globalInstance()->waitForDone(3000));
            QTest::qWait(100);

            QVERIFY(model.ssaNumber().isEmpty());
            QVERIFY(model.entries().isEmpty());
            QVERIFY(!model.loading());
        }

        void cancel_all_and_shutdown_stop_and_wait_for_a_running_timeline() {
            // Scan 2026-11-11, owner decision E2: the timeline follows the standard
            // path, so Cancel All stops it and shutdown waits for it instead of stalling later.
            auto port = std::make_shared<HeldTimelinePort>();
            auto service =
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
            ssa::presentation::MainViewModel model(
                service, std::make_shared<FakeCommands>(), nullptr, nullptr, nullptr, nullptr,
                nullptr, nullptr, nullptr, nullptr, nullptr, {}, true, nullptr, port);
            const auto releaseOnExit = qScopeGuard([&port] { port->released.store(true); });

            model.timeline()->load(QStringLiteral("202505410"));
            QTRY_VERIFY_WITH_TIMEOUT(port->started.load(), 2000);
            model.requestCancelAll();
            QVERIFY(port->stopRequested());
            QVERIFY(!model.timeline()->loading());

            model.requestShutdown();
            QTest::qWait(200);
            QVERIFY(!model.shutdownReady());
            port->released.store(true);
            QTRY_VERIFY_WITH_TIMEOUT(model.shutdownReady(), 3000);
            QVERIFY(model.timeline()->entries().isEmpty());
        }

        void cancel_all_also_stops_the_timeline_of_a_details_window() {
            // P151 (14): a details window loads its own timeline; Cancel All stops it too.
            auto port = std::make_shared<HeldTimelinePort>();
            auto service =
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
            ssa::presentation::MainViewModel model(
                service, std::make_shared<FakeCommands>(), nullptr, nullptr, nullptr, nullptr,
                nullptr, nullptr, nullptr, nullptr, nullptr, {}, true, nullptr, port);
            const auto releaseOnExit = qScopeGuard([&port] {
                port->released.store(true);
                QThreadPool::globalInstance()->waitForDone(3000);
            });
            QObject window;
            auto* windowTimeline = model.timeline()->createForWindow(&window);
            QVERIFY(windowTimeline != nullptr);

            windowTimeline->load(QStringLiteral("202505410"));
            QTRY_VERIFY_WITH_TIMEOUT(port->started.load(), 2000);
            model.requestCancelAll();

            QVERIFY(port->stopRequested());
            QVERIFY(!windowTimeline->loading());
            QCOMPARE(windowTimeline->error(), QStringLiteral("Linha do tempo cancelada"));
        }

        void shutdown_waits_for_the_timeline_of_a_details_window_and_discards_its_late_result() {
            // Detached details window timeline counts as running work and forwards runningChanged
            // so shutdown drains it and discards any late result.
            auto port = std::make_shared<HeldTimelinePort>();
            auto service =
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
            ssa::presentation::MainViewModel model(
                service, std::make_shared<FakeCommands>(), nullptr, nullptr, nullptr, nullptr,
                nullptr, nullptr, nullptr, nullptr, nullptr, {}, true, nullptr, port);
            const auto releaseOnExit = qScopeGuard([&port] {
                port->released.store(true);
                QThreadPool::globalInstance()->waitForDone(3000);
            });
            QObject window;
            auto* windowTimeline = model.timeline()->createForWindow(&window);
            QVERIFY(windowTimeline != nullptr);

            windowTimeline->load(QStringLiteral("202505410"));
            QTRY_VERIFY_WITH_TIMEOUT(port->started.load(), 2000);
            QVERIFY(model.timeline()->running());

            model.requestShutdown();
            QTest::qWait(200);
            QVERIFY(!model.shutdownReady());
            port->released.store(true);
            QTRY_VERIFY_WITH_TIMEOUT(model.shutdownReady(), 3000);
            QVERIFY(!model.timeline()->running());
            QVERIFY(windowTimeline->entries().isEmpty());
        }

        void shutdown_says_it_waits_for_a_sam_download_or_pdf() {
            // External audit 2026-11-30 (lot 3 ordered by the owner); design choice from the
            // audit, not asked to the owner: closing waits for a SAM download or PDF still
            // writing, so its file is not cut, and the status says that is what it waits for.
            auto service =
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
            ssa::presentation::MainViewModel model(service, std::make_shared<FakeCommands>());
            model.actions()->samPage()->transferStarted();

            model.requestShutdown();
            QTest::qWait(200);
            QVERIFY(!model.shutdownReady());
            QCOMPARE(model.browse()->status()->message(),
                     QStringLiteral("Fechando quando o download ou o PDF do SAM terminar"));
            model.actions()->samPage()->transferFinished();
            QTRY_VERIFY_WITH_TIMEOUT(model.shutdownReady(), 3000);
        }

        void shutdown_that_waits_stops_the_timed_sam_refresh() {
            // The program can stay open for minutes behind a SAM download: the timer that fired
            // then started a new refresh, which nothing canceled.
            auto service =
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
            ssa::presentation::MainViewModel model(service, std::make_shared<FakeCommands>());
            ssa::ports::UserPreferencesSnapshot preferences;
            preferences.samRefresh.enabled = true;
            preferences.samRefresh.autoRefreshEnabled = true;
            auto* workflows = model.actions()->workflows();
            workflows->applyPreferences(preferences);
            const auto timers = workflows->findChildren<QTimer*>();
            QCOMPARE(timers.size(), 1);
            QVERIFY(timers.front()->isActive());
            model.actions()->samPage()->transferStarted();

            model.requestShutdown();

            QVERIFY(!model.shutdownReady());
            QVERIFY(!timers.front()->isActive());
            model.actions()->samPage()->transferFinished();
            QTRY_VERIFY_WITH_TIMEOUT(model.shutdownReady(), 3000);
        }

        void shutdown_waits_for_a_background_write() {
            // Owner 2026-12-04 (GUI-thread sweep item 7): an export or another write started by
            // runInBackground holds the exit until it ends, so its file is not cut.
            auto service =
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
            ssa::presentation::MainViewModel model(service, std::make_shared<FakeCommands>());
            const auto release = std::make_shared<std::atomic_bool>(false);
            const auto releaseOnExit = qScopeGuard([release] { release->store(true); });
            QObject owner;
            ssa::presentation::runInBackground(
                owner, "Test write failed:",
                [release] {
                    while (!release->load()) {
                        std::this_thread::sleep_for(std::chrono::milliseconds{1});
                    }
                    return true;
                },
                false, [](bool) {});

            model.requestShutdown();
            QTest::qWait(200);
            QVERIFY(!model.shutdownReady());
            release->store(true);
            QTRY_VERIFY_WITH_TIMEOUT(model.shutdownReady(), 3000);
        }

        // Owner 2026-12-10: every data refresh request counts the stage cards again. "Arquivo >
        // Carregar dados" (BrowseViewModel::reload) only loaded the page again, and a page of the
        // same filters counts nothing (audit 2026-12-10, item 5). Review of the fix (item B): the
        // count runs once, for the page the reload brought (a search typed and not applied yet
        // goes with it), never for the page shown before it.
        void carregar_dados_counts_the_stage_cards_again_with_the_same_filters() {
            class CountingStagePort final : public ssa::ports::IStageIndicatorPort {
              public:
                [[nodiscard]] std::vector<ssa::domain::StageIndicator>
                stageIndicators(const ssa::domain::SsaPageRequest& request, const std::string&,
                                std::stop_token) const override {
                    const std::scoped_lock lock(mutex_);
                    searches_.push_back(request.searchText);
                    return {};
                }
                [[nodiscard]] ssa::domain::StageSsaList
                stageSsas(const ssa::domain::SsaPageRequest&, ssa::domain::SsaStage, std::size_t,
                          ssa::domain::StageSsaOrder, const std::string&,
                          std::stop_token) const override {
                    return {};
                }
                [[nodiscard]] std::vector<std::string> searches() const {
                    const std::scoped_lock lock(mutex_);
                    return searches_;
                }

              private:
                mutable std::mutex mutex_;
                mutable std::vector<std::string> searches_;
            };
            const auto port = std::make_shared<CountingStagePort>();
            auto service =
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
            ssa::presentation::MainViewModel model(service, std::make_shared<FakeCommands>(),
                                                   nullptr, nullptr, nullptr, nullptr, nullptr,
                                                   nullptr, nullptr, nullptr, nullptr, {}, true,
                                                   nullptr, nullptr, nullptr, nullptr, port);
            const auto idle = [&model] {
                return !model.browse()->status()->loading() && !model.stageIndicators()->running();
            };
            model.browse()->load();
            QTRY_COMPARE_WITH_TIMEOUT(port->searches().size(), std::size_t{1}, 2000);
            QTRY_VERIFY_WITH_TIMEOUT(idle(), 2000);

            model.browse()->search()->setText(QStringLiteral("Teste"));
            model.browse()->search()->stopTypingApply();
            model.browse()->reload();
            // Nothing is counted before the page of the reload arrives.
            QVERIFY(!model.stageIndicators()->loading());
            QTRY_COMPARE_WITH_TIMEOUT(port->searches().size(), std::size_t{2}, 2000);
            QTRY_VERIFY_WITH_TIMEOUT(idle(), 2000);
            QTest::qWait(50);
            QCOMPARE(port->searches(), (std::vector<std::string>{"", "Teste"}));
        }

        void tests_load_the_qt_they_were_built_with() {
            // Build review 2026-11-11: tests built with Qt 6.11.3 loaded the 6.11.1 DLLs found
            // first in the machine PATH, so they validated a Qt the package never ships.
            QCOMPARE(QString::fromLatin1(qVersion()), QStringLiteral(QT_VERSION_STR));
        }

        void date_text_formatter_keeps_only_day_month_year() {
            QCOMPARE(ssa::presentation::SsaRecordValueFormatter::valueFor(
                         "2026-04-13 11:21:01", ssa::domain::ColumnType::DateText)
                         .toString(),
                     QString("13/04/2026"));
            QCOMPARE(ssa::presentation::SsaRecordValueFormatter::valueFor(
                         "2026-04-13T12:26:00", ssa::domain::ColumnType::DateText)
                         .toString(),
                     QString("13/04/2026"));
            QCOMPARE(ssa::presentation::SsaRecordValueFormatter::valueFor(
                         "sem data", ssa::domain::ColumnType::DateText)
                         .toString(),
                     QString("sem data"));
        }

        void load_populates_table_and_allows_details_selection() {
            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<FakeCommands>();
            ssa::presentation::MainViewModel model(service, commands);
            QSignalSpy pageSpy(model.browse(), &ssa::presentation::BrowseViewModel::pageChanged);

            model.browse()->search()->setText("Teste");
            model.browse()->apply();

            QTRY_COMPARE_WITH_TIMEOUT(model.browse()->tableModel()->rowCount(), 1, 1000);
            QCOMPARE(model.browse()->totalRows(), 1);
            QCOMPARE(model.browse()->details()->selectedSsa(), QString("202500001"));
            QVERIFY(pageSpy.size() >= 1);
            QCOMPARE(model.browse()->status()->loading(), false);
            QCOMPARE(model.browse()->tableModel()->columnLabel(0), QString("No SSA"));
            QVERIFY(model.browse()->tableModel()->columnWidth(0) > 0);
            QCOMPARE(model.browse()->tableModel()->ssaNumberAt(0), QString("202500001"));
            QCOMPARE(model.browse()->tableModel()->ssaNumberAt(99), QString());
        }

        void details_fields_skip_internal_and_unknown_columns() {
            // Opening the details of an SSA with valores_originais crashed the app: the label
            // lookup threw for a column without a display label.
            ssa::presentation::DetailsViewModel details;
            details.setRecord(ssa::domain::SsaRecord{
                {{"id", "1"},
                 {"numero_ssa", "202500003"},
                 {"situacao", "APV"},
                 {"valores_originais", R"({"data_cadastro":"02/01/2026 10:00:00"})"},
                 {"coluna_legada", "x"}}});

            auto* fields = details.fields();
            QCOMPARE(fields->rowCount(), 2);
            for (int row = 0; row < fields->rowCount(); ++row) {
                const auto key = fields
                                     ->data(fields->index(row, 0),
                                            ssa::presentation::DetailsFieldsModel::KeyRole)
                                     .toString();
                QVERIFY2(key == "numero_ssa" || key == "situacao", qPrintable(key));
                QVERIFY(!fields
                             ->data(fields->index(row, 0),
                                    ssa::presentation::DetailsFieldsModel::LabelRole)
                             .toString()
                             .isEmpty());
            }
        }

        void details_fields_keep_python_priority_order() {
            ssa::presentation::DetailsViewModel details;
            details.setRecord(ssa::domain::SsaRecord{{{"id", "3802"},
                                                      {"responsavel_execucao", "DANILO NADAL"},
                                                      {"descricao_ssa", "Descricao longa"},
                                                      {"numero_ssa", "202500003"},
                                                      {"qtd_derivadas", "2"},
                                                      {"situacao", "APV"},
                                                      {"solicitante", "CARLOS ORTIZ"},
                                                      {"localizacao_codigo", "T075Q002"},
                                                      {"setor_executor", "MEL4"},
                                                      {"responsavel_programacao", "DANILO NADAL"},
                                                      {"setor_emissor", "IEE3"}}});

            auto* fields = details.fields();
            QVERIFY(fields != nullptr);
            QCOMPARE(fields->rowCount(), 10);
            QCOMPARE(
                fields->data(fields->index(0, 0), ssa::presentation::DetailsFieldsModel::LabelRole)
                    .toString(),
                QString("No SSA"));
            QCOMPARE(
                fields->data(fields->index(0, 0), ssa::presentation::DetailsFieldsModel::KeyRole)
                    .toString(),
                QString("numero_ssa"));
            QCOMPARE(
                fields->data(fields->index(1, 0), ssa::presentation::DetailsFieldsModel::LabelRole)
                    .toString(),
                QString("Situa\xC3\xA7\xC3\xA3o"));
            QCOMPARE(
                fields->data(fields->index(2, 0), ssa::presentation::DetailsFieldsModel::LabelRole)
                    .toString(),
                QString("Localiza\xC3\xA7\xC3\xA3o"));
            QCOMPARE(
                fields->data(fields->index(3, 0), ssa::presentation::DetailsFieldsModel::LabelRole)
                    .toString(),
                QString("Emiss\xC3\xA3o"));
            QCOMPARE(
                fields->data(fields->index(4, 0), ssa::presentation::DetailsFieldsModel::LabelRole)
                    .toString(),
                QString("Executor"));
            QCOMPARE(
                fields->data(fields->index(5, 0), ssa::presentation::DetailsFieldsModel::LabelRole)
                    .toString(),
                QString("Qtd Derivadas"));
            QCOMPARE(
                fields->data(fields->index(5, 0), ssa::presentation::DetailsFieldsModel::KeyRole)
                    .toString(),
                QString("qtd_derivadas"));
            QCOMPARE(
                fields->data(fields->index(8, 0), ssa::presentation::DetailsFieldsModel::LabelRole)
                    .toString(),
                // Owner 2026-12-17 (P186): the whole name; was "Resp. Programacao".
                QString("Respons\xC3\xA1vel Programa\xC3\xA7\xC3\xA3o"));
            QCOMPARE(
                fields->data(fields->index(9, 0), ssa::presentation::DetailsFieldsModel::LabelRole)
                    .toString(),
                // Owner 2026-12-17 (P186): the whole name; was "Resp. Execucao".
                QString("Respons\xC3\xA1vel Execu\xC3\xA7\xC3\xA3o"));
            for (int row = 0; row < fields->rowCount(); ++row) {
                QVERIFY(fields
                            ->data(fields->index(row, 0),
                                   ssa::presentation::DetailsFieldsModel::LabelRole)
                            .toString() != QString("ID"));
            }
        }

        void details_fields_end_with_sheet_date_and_file_and_use_full_labels() {
            ssa::presentation::DetailsViewModel details;
            details.setRecord(ssa::domain::SsaRecord{{{"arquivo_origem", "SSAs.xlsx"},
                                                      {"data_planilha", "2026-11-20"},
                                                      {"anomalia", "A1"},
                                                      {"descricao_execucao", "REALIZADO"},
                                                      {"responsavel_execucao", "DANILO"},
                                                      {"derivada_de", "202500001"},
                                                      {"numero_ssa", "202500003"}}});
            auto* fields = details.fields();
            QStringList keys;
            for (int row = 0; row < fields->rowCount(); ++row) {
                keys.push_back(fields
                                   ->data(fields->index(row, 0),
                                          ssa::presentation::DetailsFieldsModel::KeyRole)
                                   .toString());
            }
            // A field outside the order (anomalia) still goes before the sheet date and file.
            QCOMPARE(keys, QStringList({"numero_ssa", "derivada_de", "responsavel_execucao",
                                        "descricao_execucao", "anomalia", "data_planilha",
                                        "arquivo_origem"}));
            QCOMPARE(fields->labels(),
                     QStringList({"No SSA", "Derivada da SSA",
                                  "Respons\xC3\xA1vel Execu\xC3\xA7\xC3\xA3o",
                                  "Descri\xC3\xA7\xC3\xA3o Execu\xC3\xA7\xC3\xA3o", "Anomalia",
                                  "Data Planilha", "Arquivo"}));
            QSignalSpy labelsSpy(fields, &ssa::presentation::DetailsFieldsModel::labelsChanged);
            details.setRecord(ssa::domain::SsaRecord{{{"numero_ssa", "202500004"}}});
            QCOMPARE(labelsSpy.count(), 1);
            QCOMPARE(fields->labels(), QStringList({"No SSA"}));
        }

        void clearing_the_details_turns_the_relation_buttons_off() {
            // The first relation is the current one (index 0): clearing changes only how many
            // relations there are, and the signal of canSelect* was not emitted for that.
            ssa::presentation::DetailsViewModel details;
            details.setRecord(ssa::domain::SsaRecord{
                {{"numero_ssa", "202500003"}, {"numero_ssa_relacionada_1", "202500004"}}});
            QVERIFY(details.canSelectNextRelation());
            QCOMPARE(details.currentRelationIndex(), 0);
            QSignalSpy navigationSpy(
                &details, &ssa::presentation::DetailsViewModel::relationNavigationChanged);

            details.clearRecord();

            QVERIFY(!details.canSelectNextRelation());
            QCOMPARE(navigationSpy.count(), 1);
        }

        void details_relation_query_is_async_latest_wins_and_discards_stale_result() {
            auto repository = std::make_shared<SlowDetailsRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            ssa::presentation::DetailsViewModel details(service);
            QElapsedTimer elapsed;
            elapsed.start();

            details.setRecord(
                ssa::domain::SsaRecord{{{"numero_ssa", "202500001"}, {"situacao", "APV"}}});

            QVERIFY(elapsed.elapsed() < 100);
            QVERIFY(details.relationLoading());
            QTRY_VERIFY_WITH_TIMEOUT(repository->firstStarted(), 1000);

            details.setRecord(
                ssa::domain::SsaRecord{{{"numero_ssa", "202500002"}, {"situacao", "APV"}}});

            QTRY_VERIFY_WITH_TIMEOUT(repository->secondStarted(), 1000);
            QVERIFY(!repository->firstFinished());
            QTRY_VERIFY_WITH_TIMEOUT(!details.relationLoading(), 1000);
            QCOMPARE(details.relationError(), QString());
            QCOMPARE(details.selectedSsaNumber(), QString("202500002"));
            QCOMPARE(details.relationCount(), 2);
            QCOMPARE(details.relations().at(1).toMap().value("ssa").toString(),
                     QString("new-child"));
            QTRY_VERIFY_WITH_TIMEOUT(repository->firstFinished(), 1000);
            QCOMPARE(details.selectedSsaNumber(), QString("202500002"));
            QCOMPARE(details.relationCount(), 2);
        }

        void details_relation_query_exposes_failure_without_erasing_local_record() {
            auto repository = std::make_shared<SlowDetailsRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            ssa::presentation::DetailsViewModel details(service);

            details.setRecord(
                ssa::domain::SsaRecord{{{"numero_ssa", "error"}, {"situacao", "APV"}}});

            QTRY_VERIFY_WITH_TIMEOUT(!details.relationLoading(), 1000);
            QCOMPARE(details.relationError(),
                     QStringLiteral("Falha ao consultar rela\u00E7\u00F5es"));
            QCOMPARE(details.selectedSsaNumber(), QString("error"));
            QCOMPARE(details.relationCount(), 1);
        }

        void sort_cycle_ascends_descends_then_clears() {
            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<FakeCommands>();
            ssa::presentation::MainViewModel model(service, commands);

            model.browse()->load();
            QTRY_COMPARE_WITH_TIMEOUT(model.browse()->tableModel()->rowCount(), 1, 1000);

            model.browse()->sortByColumn(1);
            QCOMPARE(model.browse()->sortColumnKey(), QString("situacao"));
            QCOMPARE(model.browse()->sortAscending(), true);

            model.browse()->sortByColumn(1);
            QCOMPARE(model.browse()->sortColumnKey(), QString("situacao"));
            QCOMPARE(model.browse()->sortAscending(), false);

            model.browse()->sortByColumn(1);
            QCOMPARE(model.browse()->sortColumnKey(), QString(""));
            QCOMPARE(model.browse()->sortAscending(), false);

            model.browse()->sortByColumn(1);
            QCOMPARE(model.browse()->sortColumnKey(), QString("situacao"));
            QCOMPARE(model.browse()->sortAscending(), true);
        }

        void sort_by_column_resets_page_and_saves_preferences() {
            const auto repository = std::make_shared<FakeRepository>(
                FakeRepositoryConfig{.totalRows = std::size_t{21}});
            const auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            const auto commands = std::make_shared<FakeCommands>();
            const auto preferences = std::make_shared<FakePreferences>();
            ssa::presentation::MainViewModel model(service, commands, preferences);
            const auto hasPageWithSort = [&repository] {
                const auto requests = repository->requests();
                return std::any_of(requests.begin(), requests.end(), [](const auto& request) {
                    return request.pageIndex == 0 && request.sort.columnKey == "situacao";
                });
            };

            model.browse()->setPageSize(10);
            QTRY_COMPARE_WITH_TIMEOUT(model.browse()->pageCount(), 3, 1000);
            model.browse()->nextPage();
            QTRY_COMPARE_WITH_TIMEOUT(model.browse()->pageNumber(), 2, 1000);
            QTRY_VERIFY_WITH_TIMEOUT(
                [&repository] {
                    const auto requests = repository->requests();
                    return std::any_of(requests.begin(), requests.end(),
                                       [](const auto& request) { return request.pageIndex == 1; });
                }(),
                1000);

            model.browse()->sortByColumn(1);

            QTRY_VERIFY_WITH_TIMEOUT(hasPageWithSort(), 1000);
            QTRY_COMPARE_WITH_TIMEOUT(model.browse()->pageNumber(), 1, 1000);
            QTRY_COMPARE_WITH_TIMEOUT(QString::fromStdString(preferences->snapshot().sortColumnKey),
                                      QString("situacao"), 1000);
            QTRY_COMPARE_WITH_TIMEOUT(preferences->snapshot().sortAscending, true, 1000);
        }

        void cancelAfterPageWorkerCompletedBeforeTerminalDoesNotPublishSuccess() {
            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            ssa::presentation::PageQueryCoordinator coordinator(service);
            QSignalSpy succeededSpy(&coordinator,
                                    &ssa::presentation::PageQueryCoordinator::succeeded);
            QSignalSpy canceledSpy(&coordinator,
                                   &ssa::presentation::PageQueryCoordinator::canceled);

            coordinator.run({});
            QVERIFY(QThreadPool::globalInstance()->waitForDone(1000));
            QCOMPARE(coordinator.state(), ssa::presentation::PageQueryCoordinator::State::Running);

            coordinator.cancel();

            QCOMPARE(coordinator.state(),
                     ssa::presentation::PageQueryCoordinator::State::Canceling);
            QTRY_COMPARE_WITH_TIMEOUT(coordinator.state(),
                                      ssa::presentation::PageQueryCoordinator::State::Idle, 1000);
            QCOMPARE(succeededSpy.size(), 0);
            QCOMPARE(canceledSpy.size(), 1);
        }

        void page_query_requested_while_canceling_still_runs() {
            auto repository = std::make_shared<SlowCancelPageRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            ssa::presentation::PageQueryCoordinator coordinator(service);
            QSignalSpy succeededSpy(&coordinator,
                                    &ssa::presentation::PageQueryCoordinator::succeeded);
            ssa::domain::SsaPageRequest first;
            first.pageSize = 10;
            auto second = first;
            second.pageIndex = 1;

            coordinator.run(first);
            QTRY_VERIFY_WITH_TIMEOUT(repository->firstStarted(), 1000);
            coordinator.cancel();
            QCOMPARE(coordinator.state(),
                     ssa::presentation::PageQueryCoordinator::State::Canceling);
            // P114: a filter applied right after "Cancelar" must reach the grid.
            coordinator.run(second);

            // Only the second request can succeed: the first one always ends canceled.
            QTRY_COMPARE_WITH_TIMEOUT(succeededSpy.size(), 1, 2000);
            QTRY_COMPARE_WITH_TIMEOUT(coordinator.state(),
                                      ssa::presentation::PageQueryCoordinator::State::Idle, 2000);
            QVERIFY(QThreadPool::globalInstance()->waitForDone(2000));
            QTest::qWait(300);
            QCOMPARE(succeededSpy.size(), 1);
        }

        // Review 2026-12-24: "canceling" was read from the text of the status bar, which has two
        // wordings, so a query canceled by its own owner did not count.
        void status_canceling_follows_the_call_not_the_text() {
            ssa::presentation::StatusViewModel status;
            QSignalSpy changed(&status, &ssa::presentation::StatusViewModel::changed);
            status.setCanceling(QStringLiteral("Parando"));
            QVERIFY(status.canceling());
            QCOMPARE(status.message(), QStringLiteral("Parando"));
            QCOMPARE(changed.count(), 1);
            status.setMessage(QStringLiteral("Cancelando..."));
            QVERIFY(!status.canceling());
            QCOMPARE(changed.count(), 2);

            auto repository = std::make_shared<SlowCancelPageRepository>();
            ssa::presentation::MainViewModel model(
                std::make_shared<ssa::query::SsaQueryService>(repository),
                std::make_shared<FakeCommands>());
            model.browse()->load();
            QTRY_VERIFY_WITH_TIMEOUT(repository->firstStarted(), 2000);
            QVERIFY(!model.cancelingActivity());
            model.browse()->cancelBackgroundWork();
            QVERIFY(model.cancelingActivity());
            QTRY_VERIFY_WITH_TIMEOUT(!model.cancelingActivity(), 3000);
        }

        void page_query_unknown_column_reports_failure_and_allows_retry() {
            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            ssa::presentation::PageQueryCoordinator coordinator(service);
            QSignalSpy failed(&coordinator, &ssa::presentation::PageQueryCoordinator::failed);
            QSignalSpy succeeded(&coordinator, &ssa::presentation::PageQueryCoordinator::succeeded);
            ssa::domain::SsaPageRequest request;
            request.visibleColumns = {"unknown_legacy"};
            QTest::ignoreMessage(QtWarningMsg,
                                 "Page query failed: unknown display column: unknown_legacy");

            coordinator.run(request);

            QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 1, 1000);
            QVERIFY(!failed.first().first().toString().isEmpty());
            QCOMPARE(coordinator.state(), ssa::presentation::PageQueryCoordinator::State::Idle);
            request.visibleColumns = {"numero_ssa"};
            coordinator.run(request);
            QTRY_COMPARE_WITH_TIMEOUT(succeeded.count(), 1, 1000);
            coordinator.cancel();
        }

        // P81: clicks on one header go ascending, descending, then no sort, each back to page 1;
        // the pager never leaves the pages of the result and the page size stays in its range.
        void browse_query_state_cycles_the_sort_and_keeps_the_page_in_range() {
            ssa::presentation::BrowseQueryState state;
            QCOMPARE(state.pageNumber(), 0);
            state.setPageSize(1);
            QCOMPARE(state.pageSize(), ssa::domain::kMinPageSize);
            state.setPageSize(ssa::domain::kMaxPageSize + 1);
            QCOMPARE(state.pageSize(), ssa::domain::kMaxPageSize);
            state.setPageSize(10);
            state.applyPageResult({{}, 25, 0, 10}, 40);
            QCOMPARE(state.pageCount(), 3);
            QCOMPARE(state.totalRowsAll(), qlonglong{40});

            QVERIFY(state.nextPage());
            QVERIFY(state.nextPage());
            QVERIFY(!state.nextPage());
            QCOMPARE(state.pageNumber(), 3);
            QVERIFY(state.previousPage());
            QVERIFY(state.previousPage());
            QVERIFY(!state.previousPage());
            QCOMPARE(state.pageNumber(), 1);

            QVERIFY(state.nextPage());
            state.sortByColumnKey("situacao");
            QCOMPARE(state.sortColumnKey(), QString("situacao"));
            QVERIFY(state.sortAscending());
            QCOMPARE(state.pageNumber(), 1);
            QVERIFY(!state.buildRequest({}, {}, {}, false, {}).sort.statusLast);
            state.sortByColumnKey("situacao");
            QVERIFY(!state.sortAscending());
            state.sortByColumnKey("situacao");
            QVERIFY(state.sortColumnKey().isEmpty());
            // Only the SSA number sort carries the status-last tie breaker.
            state.sortByColumnKey("numero_ssa");
            QVERIFY(state.buildRequest({}, {}, {}, false, {}).sort.statusLast);
        }

        // P81: a canceled or failed query puts page, page size and sort back to the request on
        // screen; the SSA number column always comes first.
        void browse_query_state_restores_the_shown_position_and_keeps_the_ssa_number_column() {
            ssa::presentation::BrowseQueryState state;
            state.setPageSize(10);
            state.applyPageResult({{}, 30, 0, 10}, 30);
            QVERIFY(state.nextPage());
            state.applyColumnSettings({"situacao"}, {{"situacao", 90}});
            QCOMPARE(state.visibleColumns(), (std::vector<std::string>{"numero_ssa", "situacao"}));
            QCOMPARE(state.pageNumber(), 1);

            QVERIFY(state.nextPage());
            const auto shown = state.buildRequest("A", {}, {}, false, {});
            state.setPageSize(20);
            state.sortByColumnKey("situacao");
            state.restorePosition(shown);
            QCOMPARE(state.pageNumber(), 2);
            QCOMPARE(state.buildRequest("A", {}, {}, false, {}), shown);

            // A saved sort on a column this version does not know leaves the current sort.
            state.sortByColumnKey("situacao");
            ssa::ports::UserPreferencesSnapshot saved;
            saved.sortColumnKey = "unknown_legacy";
            state.applyPreferences(saved);
            QCOMPARE(state.sortColumnKey(), QString("situacao"));
            QVERIFY(state.sortAscending());
        }

        // P81: the request on screen is the one the last page answered, never a query that failed
        // after it; the failed query puts the sort back and says so with sortChanged.
        void browse_request_coordinator_keeps_the_shown_request_when_a_query_fails() {
            const auto service =
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
            ssa::presentation::BrowseQueryState queryState;
            ssa::presentation::SearchViewModel search;
            ssa::presentation::FilterPanelViewModel filters(nullptr);
            ssa::presentation::StatusViewModel status;
            ssa::presentation::SsaTableModel table("numero_ssa");
            ssa::presentation::BrowseRequestCoordinator coordinator(service, queryState, search,
                                                                    filters, status, table);
            QSignalSpy pageChanged(&coordinator,
                                   &ssa::presentation::BrowseRequestCoordinator::pageChanged);
            QSignalSpy sortChanged(&coordinator,
                                   &ssa::presentation::BrowseRequestCoordinator::sortChanged);
            queryState.applyColumnSettings({"situacao"}, {});
            search.setText("A");

            // Before the first page, the current inputs.
            QCOMPARE(coordinator.displayedRequest().searchText, std::string{"A"});
            QVERIFY(!coordinator.publishedState().has_value());

            coordinator.loadCurrentRequest();
            QTRY_COMPARE_WITH_TIMEOUT(pageChanged.size(), 1, 1000);
            const auto shown = coordinator.displayedRequest();
            QCOMPARE(shown.searchText, std::string{"A"});
            QVERIFY(coordinator.publishedState().has_value());
            QCOMPARE(coordinator.publishedState()->filters.searchText, std::string{"A"});
            // Text typed after the page is not part of the request on screen.
            search.setText("B");
            QCOMPARE(coordinator.displayedRequest(), shown);

            queryState.sortByColumnKey("situacao");
            queryState.applyColumnSettings({"unknown_legacy"}, {});
            QTest::ignoreMessage(QtWarningMsg,
                                 "Page query failed: unknown display column: unknown_legacy");
            coordinator.loadCurrentRequest();

            QTRY_COMPARE_WITH_TIMEOUT(pageChanged.size(), 2, 1000);
            QVERIFY(!status.error().isEmpty());
            QCOMPARE(sortChanged.size(), 1);
            QCOMPARE(queryState.sortColumnKey().toStdString(), shown.sort.columnKey);
            QCOMPARE(queryState.sortAscending(), shown.sort.ascending);
            QCOMPARE(coordinator.displayedRequest(), shown);
            QCOMPARE(coordinator.publishedState()->filters.searchText, std::string{"A"});
        }

        void apply_column_settings_persists_applied_snapshot_not_later_staging() {
            ssa::ports::UserPreferencesSnapshot initial;
            initial.visibleColumns = {"numero_ssa", "situacao", "setor_executor"};
            initial.columnWidths = {
                {"numero_ssa", 140}, {"situacao", 160}, {"setor_executor", 180}};

            const auto repository = std::make_shared<FakeRepository>();
            const auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            const auto commands = std::make_shared<FakeCommands>();
            const auto preferences = std::make_shared<FakePreferences>(initial);
            ssa::presentation::MainViewModel model(service, commands, preferences);

            QVERIFY(model.columns()->setColumnVisibleByKey("setor_executor", false));
            QVERIFY(model.columns()->setColumnWidth("numero_ssa", 220));
            QMetaObject::invokeMethod(model.columnFlow(), "applyColumnSettings");

            QVERIFY(model.columns()->setColumnVisibleByKey("situacao", false));
            QVERIFY(model.columns()->setColumnWidth("numero_ssa", 300));

            QTRY_COMPARE_WITH_TIMEOUT(preferences->snapshot().visibleColumns.size(), std::size_t{2},
                                      1000);
            const auto saved = preferences->snapshot();
            QCOMPARE(QString::fromStdString(saved.visibleColumns.at(0)), QString("numero_ssa"));
            QCOMPARE(QString::fromStdString(saved.visibleColumns.at(1)), QString("situacao"));
            QCOMPARE(saved.columnWidths.at("numero_ssa"), 220);
        }

        // Review of pull request 31: "Sit." starts with 60 px, and a step of its width box or a
        // drag of its title jumped to 80, with no way back to 60.
        void a_column_narrower_than_the_general_minimum_goes_back_to_its_default_width() {
            constexpr int kDefaultWidth = 60;
            constexpr int kWiderWidth = 65;
            const auto service =
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
            ssa::presentation::MainViewModel model(service, std::make_shared<FakeCommands>(),
                                                   std::make_shared<FakePreferences>());
            auto* columns = model.columns();
            QVERIFY(kWiderWidth < columns->minColumnWidth());
            QCOMPARE(columns->columnWidths().at("situacao"), kDefaultWidth);

            for (const int width : {kWiderWidth, kDefaultWidth}) {
                QVERIFY(columns->setColumnWidth("situacao", width));
                QCOMPARE(columns->columnWidths().at("situacao"), width);
            }
            QVERIFY(columns->setColumnWidth("situacao", 10));
            QCOMPARE(columns->columnWidths().at("situacao"), kDefaultWidth);
            QVERIFY(columns->setColumnWidth("descricao_ssa", 10));
            QCOMPARE(columns->columnWidths().at("descricao_ssa"), columns->minColumnWidth());

            for (const int width : {kWiderWidth, kDefaultWidth}) {
                bool applied = false;
                QVERIFY(QMetaObject::invokeMethod(
                    model.columnFlow(), "setColumnWidthAndApply", Q_RETURN_ARG(bool, applied),
                    Q_ARG(QString, QString("situacao")), Q_ARG(int, width)));
                QVERIFY(applied);
                QCOMPARE(model.browse()->columnWidths().at("situacao"), width);
            }
        }

        void column_visibility_flow_persists_and_reloads_query() {
            ssa::ports::UserPreferencesSnapshot initial;
            initial.visibleColumns = {"numero_ssa", "situacao"};
            initial.columnWidths = {{"numero_ssa", 140}, {"situacao", 160}};

            const auto repository = std::make_shared<FakeRepository>();
            const auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            const auto commands = std::make_shared<FakeCommands>();
            const auto preferences = std::make_shared<FakePreferences>(initial);
            ssa::presentation::MainViewModel model(service, commands, preferences);

            model.browse()->load();
            QTRY_COMPARE_WITH_TIMEOUT(model.browse()->tableModel()->rowCount(), 1, 1000);
            bool changed = false;
            QMetaObject::invokeMethod(model.columnFlow(), "setColumnVisibleAndApply",
                                      qReturnArg(changed), Q_ARG(QString, "situacao"),
                                      Q_ARG(bool, false));

            QCOMPARE(changed, true);
            QTRY_COMPARE_WITH_TIMEOUT(repository->requests().size(), std::size_t{2}, 1000);
            QCOMPARE(repository->requests().back().visibleColumns.size(), std::size_t{1});
            QCOMPARE(QString::fromStdString(repository->requests().back().visibleColumns.front()),
                     QString("numero_ssa"));
            QTRY_COMPARE_WITH_TIMEOUT(preferences->snapshot().visibleColumns.size(), std::size_t{1},
                                      1000);
        }

        void ssa_number_column_cannot_be_hidden() {
            ssa::ports::UserPreferencesSnapshot initial;
            initial.visibleColumns = {"situacao", "setor_executor"};
            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<FakeCommands>();
            auto preferences = std::make_shared<FakePreferences>(initial);
            ssa::presentation::MainViewModel model(service, commands, preferences);

            model.browse()->load();
            QTRY_COMPARE_WITH_TIMEOUT(repository->requests().size(), std::size_t{1}, 1000);
            QCOMPARE(QString::fromStdString(repository->requests().back().visibleColumns.front()),
                     QString("numero_ssa"));

            QVERIFY(!model.columns()->setColumnVisibleByKey("numero_ssa", false));
            bool canHide = true;
            QMetaObject::invokeMethod(model.columnFlow(), "canHideColumn", qReturnArg(canHide),
                                      Q_ARG(QString, "numero_ssa"));
            QVERIFY(!canHide);
            bool changed = true;
            QMetaObject::invokeMethod(model.columnFlow(), "setColumnVisibleAndApply",
                                      qReturnArg(changed), Q_ARG(QString, "numero_ssa"),
                                      Q_ARG(bool, false));
            QVERIFY(!changed);
        }

        void theme_preference_is_saved() {
            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<FakeCommands>();
            auto preferences = std::make_shared<FakePreferences>();
            ssa::presentation::MainViewModel model(service, commands, preferences);

            model.ui()->setTheme("tokyo-night");

            QTRY_COMPARE_WITH_TIMEOUT(preferences->saveCount(), 1, 1000);
            QCOMPARE(model.ui()->theme(), QString("tokyo-night"));
            QCOMPARE(QString::fromStdString(preferences->snapshot().theme), QString("tokyo-night"));
        }

        void details_fields_follow_the_field_order_given() {
            const auto keys = [](ssa::presentation::DetailsFieldsModel* fields) {
                QStringList result;
                for (int row = 0; row < fields->rowCount(); ++row) {
                    result.push_back(fields
                                         ->data(fields->index(row, 0),
                                                ssa::presentation::DetailsFieldsModel::KeyRole)
                                         .toString());
                }
                return result;
            };
            ssa::presentation::DetailsViewModel details;
            auto* fields = details.fields();
            // anomalia and destino have no default position: record order, after the others.
            details.setRecord(ssa::domain::SsaRecord{{{"anomalia", "A1"},
                                                      {"destino", "D1"},
                                                      {"numero_ssa", "202500003"},
                                                      {"situacao", "APV"},
                                                      {"solicitante", "CARLOS ORTIZ"}}});
            const QStringList defaultRows{"numero_ssa", "situacao", "solicitante", "anomalia",
                                          "destino"};
            QCOMPARE(keys(fields), defaultRows);

            // A new order is applied to the record already on screen.
            fields->setFieldOrder({"destino", "solicitante", "numero_ssa", "situacao"});
            const QStringList customRows{"destino", "solicitante", "numero_ssa", "situacao",
                                         "anomalia"};
            QCOMPARE(keys(fields), customRows);
            details.setRecord(ssa::domain::SsaRecord{
                {{"destino", "D2"}, {"numero_ssa", "202500004"}, {"situacao", "APG"}}});
            const QStringList nextRecordRows{"destino", "numero_ssa", "situacao"};
            QCOMPARE(keys(fields), nextRecordRows);
        }

        void details_field_order_setting_is_saved_and_restored() {
            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<FakeCommands>();
            auto preferences = std::make_shared<FakePreferences>();
            const auto defaults = ssa::domain::ColumnCatalog::defaultDetailsFieldKeys();
            const auto defaultCount = static_cast<int>(defaults.size());
            std::vector<std::string> edited;
            {
                ssa::presentation::MainViewModel model(service, commands, preferences);
                auto* order = model.ui()->detailsFieldOrder();
                QCOMPARE(order->order(), defaults);
                QCOMPARE(order->orderedCount(), defaultCount);
                // The other display columns are listed after the ordered ones, not ordered.
                QVERIFY(order->rowCount() > defaultCount);
                QVERIFY(!order
                             ->data(order->index(defaultCount, 0),
                                    ssa::presentation::DetailsFieldOrderModel::OrderedRole)
                             .toBool());
                QCOMPARE(order
                             ->data(order->index(0, 0),
                                    ssa::presentation::DetailsFieldOrderModel::LabelRole)
                             .toString(),
                         QString("No SSA"));

                // Rejected moves change nothing and save nothing.
                model.ui()->moveDetailsField(0, defaultCount);
                model.ui()->moveDetailsField(-1, 0);
                model.ui()->includeDetailsField(0);
                QCOMPARE(order->order(), defaults);
                QTest::qWait(400);
                QCOMPARE(preferences->saveCount(), 0);

                model.ui()->moveDetailsField(1, 0);
                model.ui()->includeDetailsField(order->rowCount() - 1);
                edited = order->order();
                QCOMPARE(order->orderedCount(), defaultCount + 1);
                QCOMPARE(edited.at(0), std::string("situacao"));
                QCOMPARE(edited.at(1), std::string("numero_ssa"));
                QVERIFY(std::ranges::find(defaults, edited.back()) == defaults.end());
                QTRY_COMPARE_WITH_TIMEOUT(preferences->saveCount(), 1, 1000);
                QCOMPARE(preferences->snapshot().detailsFieldOrder, edited);
            }

            ssa::presentation::MainViewModel restored(service, commands, preferences);
            QCOMPARE(restored.ui()->detailsFieldOrder()->order(), edited);
            const auto savesBeforeReset = preferences->saveCount();
            restored.ui()->resetDetailsFieldOrder();
            QCOMPARE(restored.ui()->detailsFieldOrder()->order(), defaults);
            QTRY_VERIFY_WITH_TIMEOUT(preferences->saveCount() > savesBeforeReset, 1000);
            QTRY_COMPARE_WITH_TIMEOUT(preferences->snapshot().detailsFieldOrder, defaults, 1000);
        }

        void details_panel_width_setting_sets_the_details_width_and_is_saved_and_restored() {
            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<FakeCommands>();
            auto preferences = std::make_shared<FakePreferences>();
            {
                ssa::presentation::MainViewModel model(service, commands, preferences);
                auto* ui = model.ui();
                ui->setDetailsViewportWidth(1580);
                QCOMPARE(ui->detailsPanelWidth(), 560);
                QCOMPARE(ui->detailsPreferredWidth(), 560);

                QSignalSpy layoutChanged(
                    ui, &ssa::presentation::UiSettingsViewModel::detailsWidthLayoutChanged);
                ui->setDetailsPanelWidth(700);
                QCOMPARE(layoutChanged.count(), 1);
                QCOMPARE(ui->detailsPreferredWidth(), 700);

                // The details never take more than half of the window; the chosen width is
                // kept for when the window grows again.
                ui->setDetailsViewportWidth(1180);
                QCOMPARE(ui->detailsPreferredWidth(), 590);
                QCOMPARE(ui->detailsPanelWidth(), 700);
                ui->setDetailsViewportWidth(1580);
                QCOMPARE(ui->detailsPreferredWidth(), 700);

                // Out of range values are bounded, never rejected.
                ui->setDetailsPanelWidth(5000);
                QCOMPARE(ui->detailsPanelWidth(), 1200);
                QCOMPARE(ui->detailsPreferredWidth(), 790);
                ui->setDetailsPanelWidth(10);
                QCOMPARE(ui->detailsPanelWidth(), 320);
                QCOMPARE(ui->detailsPreferredWidth(), 320);

                ui->setDetailsPanelWidth(700);
                QTRY_COMPARE_WITH_TIMEOUT(preferences->snapshot().detailsPanelWidth, 700, 1000);
            }

            ssa::presentation::MainViewModel restored(service, commands, preferences);
            restored.ui()->setDetailsViewportWidth(1580);
            QCOMPARE(restored.ui()->detailsPanelWidth(), 700);
            QCOMPARE(restored.ui()->detailsPreferredWidth(), 700);
        }

        void details_panel_width_share_follows_the_window_and_is_saved_and_restored() {
            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<FakeCommands>();
            auto preferences = std::make_shared<FakePreferences>();
            {
                ssa::presentation::MainViewModel model(service, commands, preferences);
                auto* ui = model.ui();
                ui->setDetailsViewportWidth(1580);
                ui->setDetailsPanelWidth(700);
                QVERIFY(!ui->detailsWidthFollowsWindow());
                QCOMPARE(ui->detailsWidthShare(), 44);

                // Owner item 15: turning it on keeps the current width as a share of the window.
                ui->setDetailsWidthFollowsWindow(true);
                QCOMPARE(ui->detailsPanelWidthPercent(), 44);
                QCOMPARE(ui->detailsPreferredWidth(), 695);
                ui->setDetailsViewportWidth(2400);
                QCOMPARE(ui->detailsPreferredWidth(), 1056);
                ui->setDetailsViewportWidth(1180);
                QCOMPARE(ui->detailsPreferredWidth(), 519);

                // The share keeps the pixel bounds and the half-window ceiling.
                ui->setDetailsPanelWidthPercent(80);
                QCOMPARE(ui->detailsPanelWidthPercent(), 50);
                QCOMPARE(ui->detailsPreferredWidth(), 590);
                ui->setDetailsPanelWidthPercent(5);
                QCOMPARE(ui->detailsPreferredWidth(), 320);
                QCOMPARE(ui->detailsWidthShare(), 27);

                // A drag (or a typed width) while following becomes the new share; the saved
                // pixel width stays valid, even when the drag leaves it as it was.
                ui->setDetailsViewportWidth(1580);
                ui->setDetailsPanelWidth(632);
                QCOMPARE(ui->detailsPanelWidthPercent(), 40);
                QCOMPARE(ui->detailsPreferredWidth(), 632);
                QCOMPARE(ui->detailsPanelWidth(), 632);
                ui->setDetailsViewportWidth(2400);
                QCOMPARE(ui->detailsPreferredWidth(), 960);
                ui->setDetailsPanelWidth(632);
                QCOMPARE(ui->detailsPanelWidthPercent(), 26);
                QCOMPARE(ui->detailsPreferredWidth(), 624);

                // Off again: the fixed width of before, whatever the window.
                ui->setDetailsWidthFollowsWindow(false);
                QCOMPARE(ui->detailsPanelWidthPercent(), 0);
                QCOMPARE(ui->detailsPreferredWidth(), 632);

                ui->setDetailsPanelWidthPercent(40);
                QTRY_COMPARE_WITH_TIMEOUT(preferences->snapshot().detailsPanelWidthPercent, 40,
                                          1000);
                QCOMPARE(preferences->snapshot().detailsPanelWidth, 632);
            }

            ssa::presentation::MainViewModel restored(service, commands, preferences);
            restored.ui()->setDetailsViewportWidth(2400);
            QVERIFY(restored.ui()->detailsWidthFollowsWindow());
            QCOMPARE(restored.ui()->detailsPanelWidth(), 632);
            QCOMPARE(restored.ui()->detailsPreferredWidth(), 960);
        }

        // Owner 2026-12-03: the dragged height of the bottom pane and "Mostrar filtros".
        void bottom_pane_height_and_the_filters_switch_are_bounded_saved_and_restored() {
            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<FakeCommands>();
            auto preferences = std::make_shared<FakePreferences>();
            {
                ssa::presentation::MainViewModel model(service, commands, preferences);
                auto* ui = model.ui();
                // Until the user says otherwise the pane follows the window and the filters show.
                QCOMPARE(ui->bottomPaneHeight(), 0);
                QVERIFY(ui->filtersVisible());

                QSignalSpy optionsChanged(
                    ui, &ssa::presentation::UiSettingsViewModel::bottomPaneOptionsChanged);
                ui->setBottomPaneHeight(431);
                QCOMPARE(ui->bottomPaneHeight(), 431);
                QCOMPARE(optionsChanged.count(), 1);
                ui->setBottomPaneHeight(431);
                QCOMPARE(optionsChanged.count(), 1);

                // Out of range heights are bounded; zero or less follows the window again.
                ui->setBottomPaneHeight(50);
                QCOMPARE(ui->bottomPaneHeight(), 200);
                ui->setBottomPaneHeight(9000);
                QCOMPARE(ui->bottomPaneHeight(), 2000);
                ui->setBottomPaneHeight(-1);
                QCOMPARE(ui->bottomPaneHeight(), 0);

                // Each change asks for its own save: the height is on disk before the filters
                // change, so the second save is the one of the filters.
                ui->setBottomPaneHeight(431);
                QTRY_COMPARE_WITH_TIMEOUT(preferences->snapshot().bottomPaneHeight, 431, 1000);
                QVERIFY(preferences->snapshot().filtersVisible);
                const auto changesBeforeFilters = optionsChanged.count();
                ui->setFiltersVisible(false);
                QVERIFY(!ui->filtersVisible());
                QCOMPARE(optionsChanged.count(), changesBeforeFilters + 1);
                ui->setFiltersVisible(false);
                QCOMPARE(optionsChanged.count(), changesBeforeFilters + 1);
                QTRY_VERIFY_WITH_TIMEOUT(!preferences->snapshot().filtersVisible, 1000);
            }

            ssa::presentation::MainViewModel restored(service, commands, preferences);
            QCOMPARE(restored.ui()->bottomPaneHeight(), 431);
            QVERIFY(!restored.ui()->filtersVisible());

            // A stored height out of range is bounded on the way in as well.
            ssa::ports::UserPreferencesSnapshot outOfRange;
            outOfRange.bottomPaneHeight = 50;
            ssa::presentation::MainViewModel bounded(service, commands,
                                                     std::make_shared<FakePreferences>(outOfRange));
            QCOMPARE(bounded.ui()->bottomPaneHeight(), 200);
        }

        void hidden_advanced_filter_cards_are_saved_and_restored() {
            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<FakeCommands>();
            auto preferences = std::make_shared<FakePreferences>();
            const QStringList hidden{"situacao", "macro", "derivation"};
            const std::vector<std::string> savedHidden{"situacao", "macro", "derivation"};
            {
                ssa::presentation::MainViewModel model(service, commands, preferences);
                auto* ui = model.ui();
                QSignalSpy changed(
                    ui, &ssa::presentation::UiSettingsViewModel::advancedFilterHiddenCardsChanged);
                QVERIFY(ui->advancedFilterHiddenCards().isEmpty());

                // Unknown cards and changes that change nothing are ignored and save nothing.
                ui->setAdvancedFilterCardShown("numero_ssa", false);
                ui->setAdvancedFilterCardShown("situacao", true);
                ui->showAllAdvancedFilterCards();
                QVERIFY(ui->advancedFilterHiddenCards().isEmpty());
                QCOMPARE(changed.count(), 0);
                QTest::qWait(400);
                QCOMPARE(preferences->saveCount(), 0);

                // The list follows the card order, not the order of the clicks.
                ui->setAdvancedFilterCardShown("derivation", false);
                ui->setAdvancedFilterCardShown("situacao", false);
                ui->setAdvancedFilterCardShown("macro", false);
                ui->setAdvancedFilterCardShown("macro", false);
                ui->setAdvancedFilterCardShown("anomalia", false);
                ui->setAdvancedFilterCardShown("anomalia", true);
                QCOMPARE(ui->advancedFilterHiddenCards(), hidden);
                QCOMPARE(changed.count(), 5);
                QTRY_COMPARE_WITH_TIMEOUT(preferences->snapshot().advancedFilterHiddenCards,
                                          savedHidden, 1000);
            }

            ssa::presentation::MainViewModel restored(service, commands, preferences);
            QCOMPARE(restored.ui()->advancedFilterHiddenCards(), hidden);
            QCOMPARE(restored.ui()->property("advancedFilterHiddenCards").toStringList(), hidden);
            const auto savesBeforeShowAll = preferences->saveCount();
            restored.ui()->showAllAdvancedFilterCards();
            QVERIFY(restored.ui()->advancedFilterHiddenCards().isEmpty());
            QTRY_VERIFY_WITH_TIMEOUT(preferences->saveCount() > savesBeforeShowAll, 1000);
            QTRY_VERIFY_WITH_TIMEOUT(preferences->snapshot().advancedFilterHiddenCards.empty(),
                                     1000);
        }

        // Owner 2026-12-06: "Campos..." also chooses the lines of the per-column filters.
        void hidden_column_filter_lines_are_saved_and_restored_apart_from_the_cards() {
            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<FakeCommands>();
            auto preferences = std::make_shared<FakePreferences>();
            const QStringList hidden{"situacao", "setor_executor"};
            const std::vector<std::string> savedHidden{"situacao", "setor_executor"};
            {
                ssa::presentation::MainViewModel model(service, commands, preferences);
                auto* ui = model.ui();
                QSignalSpy changed(
                    ui, &ssa::presentation::UiSettingsViewModel::columnFilterHiddenColumnsChanged);
                QSignalSpy cardsChanged(
                    ui, &ssa::presentation::UiSettingsViewModel::advancedFilterHiddenCardsChanged);
                QVERIFY(ui->columnFilterHiddenColumns().isEmpty());

                // Unknown columns and changes that change nothing save nothing.
                ui->setColumnFilterShown("removed_column", false);
                ui->setColumnFilterShown("situacao", true);
                ui->showAllColumnFilters();
                QCOMPARE(changed.count(), 0);
                QTest::qWait(400);
                QCOMPARE(preferences->saveCount(), 0);

                // Line order (situacao first), not click order; the cards do not change.
                ui->setColumnFilterShown("setor_executor", false);
                ui->setColumnFilterShown("situacao", false);
                QCOMPARE(ui->columnFilterHiddenColumns(), hidden);
                QCOMPARE(changed.count(), 2);
                QCOMPARE(cardsChanged.count(), 0);
                QVERIFY(ui->advancedFilterHiddenCards().isEmpty());
                QTRY_COMPARE_WITH_TIMEOUT(preferences->snapshot().columnFilterHiddenColumns,
                                          savedHidden, 1000);
                QVERIFY(preferences->snapshot().advancedFilterHiddenCards.empty());
            }

            ssa::presentation::MainViewModel restored(service, commands, preferences);
            QCOMPARE(restored.ui()->property("columnFilterHiddenColumns").toStringList(), hidden);
            restored.ui()->showAllColumnFilters();
            QVERIFY(restored.ui()->columnFilterHiddenColumns().isEmpty());
            QTRY_VERIFY_WITH_TIMEOUT(preferences->snapshot().columnFilterHiddenColumns.empty(),
                                     1000);
        }

        // Owner 2026-12-09 (P181 (3)): the order of the advanced cards and of the per-column lines,
        // moved by key in Preferencias, saved and restored; "Restaurar padrao" brings back the
        // default order and shows every card again.
        void filter_orders_move_by_key_are_saved_and_reset() {
            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<FakeCommands>();
            auto preferences = std::make_shared<FakePreferences>();
            const auto cards = ssa::qt::toQStringList(std::vector<std::string>(
                ssa::domain::ColumnCatalog::advancedFilterCardKeys().begin(),
                ssa::domain::ColumnCatalog::advancedFilterCardKeys().end()));
            const auto lines =
                ssa::qt::toQStringList(ssa::domain::ColumnCatalog::orderedFilterColumnKeys());
            QStringList movedCards = cards;
            movedCards.move(movedCards.indexOf("derivation"), 0);
            QStringList movedLines = lines;
            movedLines.move(0, movedLines.indexOf("setor_executor"));
            {
                ssa::presentation::MainViewModel model(service, commands, preferences);
                auto* ui = model.ui();
                QSignalSpy cardsMoved(
                    ui, &ssa::presentation::UiSettingsViewModel::advancedFilterCardOrderChanged);
                QSignalSpy linesMoved(
                    ui, &ssa::presentation::UiSettingsViewModel::columnFilterOrderChanged);
                QCOMPARE(ui->advancedFilterCardOrder(), cards);
                QCOMPARE(ui->columnFilterOrder(), lines);

                // An unknown key or a move onto itself changes and saves nothing.
                ui->moveAdvancedFilterCard("removed_card", "macro");
                ui->moveAdvancedFilterCard("macro", "macro");
                ui->moveColumnFilter("situacao", "id");
                QCOMPARE(cardsMoved.count(), 0);
                QCOMPARE(linesMoved.count(), 0);
                QTest::qWait(400);
                QCOMPARE(preferences->saveCount(), 0);

                // Up (to the place of an earlier key) and down (to a later one).
                ui->moveAdvancedFilterCard("derivation", cards.front());
                ui->moveColumnFilter("situacao", "setor_executor");
                QCOMPARE(ui->advancedFilterCardOrder(), movedCards);
                QCOMPARE(ui->columnFilterOrder(), movedLines);
                QCOMPARE(cardsMoved.count(), 1);
                QCOMPARE(linesMoved.count(), 1);
                ui->setAdvancedFilterCardShown("macro", false);
                QTRY_COMPARE_WITH_TIMEOUT(
                    ssa::qt::toQStringList(preferences->snapshot().columnFilterOrder), movedLines,
                    1000);
            }

            ssa::presentation::MainViewModel restored(service, commands, preferences);
            auto* ui = restored.ui();
            QCOMPARE(ui->property("advancedFilterCardOrder").toStringList(), movedCards);
            QCOMPARE(ui->property("columnFilterOrder").toStringList(), movedLines);
            ui->resetAdvancedFilterCards();
            ui->resetColumnFilters();
            QCOMPARE(ui->advancedFilterCardOrder(), cards);
            QCOMPARE(ui->columnFilterOrder(), lines);
            QVERIFY(ui->advancedFilterHiddenCards().isEmpty());
            QTRY_COMPARE_WITH_TIMEOUT(
                ssa::qt::toQStringList(preferences->snapshot().advancedFilterCardOrder), cards,
                1000);
            QVERIFY(preferences->snapshot().advancedFilterHiddenCards.empty());
        }

        void saved_filter_apply_matches_name_case_insensitively() {
            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<FakeCommands>();
            auto preferences = std::make_shared<FakePreferences>();
            ssa::presentation::MainViewModel model(service, commands, preferences);

            model.browse()->search()->setText("saved query");
            QVERIFY(QMetaObject::invokeMethod(model.preferenceFlow(), "saveCurrentFilter",
                                              Q_ARG(QString, QString("Mixed Case"))));
            QCOMPARE(model.preferenceFlow()->property("savedFilters").toList().size(), 1);

            model.browse()->search()->setText("changed query");
            QVERIFY(QMetaObject::invokeMethod(model.preferenceFlow(), "applySavedFilter",
                                              Q_ARG(QString, QString("mixed case"))));

            QCOMPARE(model.browse()->search()->text(), QString("saved query"));
        }

        // External review 2026-12-28: the column options of a new profile had another order than
        // the table and widened its narrow columns to 80 px, so "Aplicar" changed both.
        void column_options_of_a_new_profile_match_the_table() {
            auto service =
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
            ssa::presentation::MainViewModel model(service, std::make_shared<FakeCommands>(),
                                                   std::make_shared<FakePreferences>());
            auto* columns = model.columns();
            QVERIFY(columns->visibleKeys() == model.browse()->visibleColumns());
            const auto defaultWidths = columns->columnWidths();
            QCOMPARE(defaultWidths.at("situacao"), 60);
            // What hiding or resizing another column does.
            columns->applyPreferences(columns->visibleKeys(), defaultWidths);
            QVERIFY(columns->columnWidths() == defaultWidths);

            const auto rows = columns->rowCount();
            columns->setFilterText("responsavel programacao");
            QVERIFY(columns->rowCount() >= 1);
            QVERIFY(columns->rowCount() < rows);
        }

        // External review 2026-12-28: a filter by one sector was always named "Filtro combinado N".
        void suggested_filter_name_is_the_search_then_the_lone_sector() {
            auto service =
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
            ssa::presentation::MainViewModel model(service, std::make_shared<FakeCommands>(),
                                                   std::make_shared<FakePreferences>());
            const auto* flow = qobject_cast<ssa::presentation::MainPreferenceFlowCoordinator*>(
                model.preferenceFlow());
            QVERIFY(flow != nullptr);
            QCOMPARE(flow->suggestedFilterName(), QString("IEE3")); // the sector of a new profile
            model.browse()->filters()->setQuickSector("MEG2");
            QCOMPARE(flow->suggestedFilterName(), QString("MEG2"));
            model.browse()->filters()->setQuickSector("");
            QCOMPARE(flow->suggestedFilterName(), QString("Filtro combinado 1"));
            model.browse()->search()->setText("trafo");
            QCOMPARE(flow->suggestedFilterName(), QString("trafo"));
        }

        void rescan_incremental_uses_workflow_port_and_updates_status() {
            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<FakeCommands>();
            auto importPort = std::make_shared<CapturingImportPort>();
            auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(importPort);
            ssa::presentation::MainViewModel model(service, commands, nullptr, nullptr, workflows);

            model.actions()->workflows()->rescanIncremental();

            QTRY_COMPARE_WITH_TIMEOUT(importPort->requests().size(), std::size_t{1}, 1000);
            QCOMPARE(importPort->requests().back().mode, ssa::ports::RescanMode::Incremental);
            QTRY_COMPARE_WITH_TIMEOUT(model.browse()->status()->message(),
                                      QString("Reescaneamento conclu\xC3\xAD"
                                              "do"),
                                      1000);
        }

        void import_success_with_warning_reloads_and_preserves_warning_detail() {
            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<FakeCommands>();
            auto importPort = std::make_shared<CapturingImportPort>(ssa::ports::WorkflowResult{
                ssa::ports::WorkflowStatus::Succeeded, "consolidation canceled", true});
            auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(importPort);
            ssa::presentation::MainViewModel model(service, commands, nullptr, nullptr, workflows);
            QSignalSpy pageSpy(model.browse(), &ssa::presentation::BrowseViewModel::pageChanged);
            QVariantList selectedFiles;
            selectedFiles.push_back(QUrl::fromLocalFile("/tmp/entrada.xlsx"));

            model.actions()->workflows()->importExternalFiles(selectedFiles);

            QTRY_COMPARE_WITH_TIMEOUT(importPort->importRequests().size(), std::size_t{1}, 1000);
            QTRY_COMPARE_WITH_TIMEOUT(repository->countCalls(), std::size_t{1}, 1000);
            QTRY_VERIFY_WITH_TIMEOUT(pageSpy.size() >= 1, 1000);
            QCOMPARE(model.actions()->workflows()->lastSucceeded(), true);
            QTRY_COMPARE_WITH_TIMEOUT(model.browse()->status()->message(),
                                      QString("Importa\xC3\xA7\xC3\xA3o conclu\xC3\xAD"
                                              "da com avisos: consolida\xC3\xA7\xC3\xA3o "
                                              "cancelada"),
                                      1000);
            QTRY_COMPARE_WITH_TIMEOUT(model.browse()->status()->error(), QString{}, 1000);
        }

        void workflow_success_keeps_reload_error_visible() {
            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<FakeCommands>();
            auto importPort = std::make_shared<CapturingImportPort>(
                ssa::ports::WorkflowResult{ssa::ports::WorkflowStatus::Succeeded, "imported"});
            auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(importPort);
            ssa::presentation::MainViewModel model(service, commands, nullptr, nullptr, workflows);
            QSignalSpy pageSpy(model.browse(), &ssa::presentation::BrowseViewModel::pageChanged);
            repository->failNextPage();
            QVariantList selectedFiles;
            selectedFiles.push_back(QUrl::fromLocalFile("/tmp/entrada.xlsx"));

            model.actions()->workflows()->importExternalFiles(selectedFiles);

            QTRY_VERIFY_WITH_TIMEOUT(pageSpy.size() >= 1, 1000);
            QTRY_VERIFY_WITH_TIMEOUT(!model.browse()->status()->error().isEmpty(), 1000);
            QVERIFY(model.browse()->status()->message() !=
                    model.actions()->workflows()->successMessage());
        }

        void import_external_files_rejects_non_local_url() {
            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<FakeCommands>();
            auto importPort = std::make_shared<CapturingImportPort>();
            auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(importPort);
            ssa::presentation::MainViewModel model(service, commands, nullptr, nullptr, workflows);

            QVariantList selectedFiles;
            selectedFiles.push_back(QUrl("https://example.com/entrada.xlsx"));
            model.actions()->workflows()->importExternalFiles(selectedFiles);

            QTRY_COMPARE_WITH_TIMEOUT(importPort->importRequests().size(), std::size_t{0}, 1000);
            QTRY_COMPARE_WITH_TIMEOUT(model.browse()->status()->message(),
                                      QString("Falha ao importar arquivos"), 1000);
            QTRY_COMPARE_WITH_TIMEOUT(
                model.browse()->status()->error(),
                QString("Falha ao importar arquivos: apenas arquivos locais s\xC3\xA3o suportados"),
                1000);
        }

        void derivadas_import_dispatches_local_files_and_updates_status() {
            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<FakeCommands>();
            auto derivadasPort = std::make_shared<CapturingDerivadasPort>();
            auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(
                std::make_shared<CapturingImportPort>(), nullptr, nullptr, derivadasPort);
            ssa::presentation::MainViewModel model(service, commands, nullptr, nullptr, workflows);
            // Owner 2026-12-04: the LibreOffice lookup runs on a worker and answers by signal.
            QSignalSpy converterChecked(
                model.actions()->workflows(),
                &ssa::presentation::WorkflowCommandViewModel::legacyDerivadasConverterChecked);
            model.actions()->workflows()->checkLegacyDerivadasConverter();
            QTRY_COMPARE_WITH_TIMEOUT(converterChecked.count(), 1, 1000);
            QCOMPARE(converterChecked.front().at(0).toBool(), true);
            ssa::ports::UserPreferencesSnapshot preferences;
            preferences.importExecution.rowsPerChunk = 321;
            preferences.importExecution.sqliteBusyWaitMs = 125;
            model.actions()->workflows()->applyPreferences(preferences);
            const auto first = QDir::temp().filePath(QStringLiteral("derivadas.csv"));
            const auto second = QDir::temp().filePath(QStringLiteral("derivadas.xlsx"));
            QVariantList selectedFiles{QUrl::fromLocalFile(first), QUrl::fromLocalFile(second)};

            model.actions()->workflows()->importDerivations(selectedFiles);

            QTRY_COMPARE_WITH_TIMEOUT(derivadasPort->importRequests().size(), std::size_t{1}, 1000);
            const auto requests = derivadasPort->importRequests();
            QCOMPARE(requests.front().files.size(), std::size_t{2});
            QCOMPARE(requests.front().files[0], ssa::qt::toFileSystemPath(first));
            QCOMPARE(requests.front().files[1], ssa::qt::toFileSystemPath(second));
            QCOMPARE(requests.front().execution.rowsPerChunk, std::size_t{321});
            QCOMPARE(requests.front().execution.sqliteBusyWait, std::chrono::milliseconds{125});
            QTRY_COMPARE_WITH_TIMEOUT(model.browse()->status()->message(),
                                      QString("Importa\xC3\xA7\xC3\xA3o de derivadas conclu\xC3\xAD"
                                              "da"),
                                      1000);
            QCOMPARE(model.actions()->workflows()->lastSucceeded(), true);
        }

        void compact_database_runs_maintenance_workflow() {
            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<FakeCommands>();
            auto maintenancePort = std::make_shared<CapturingMaintenancePort>();
            auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(
                std::make_shared<CapturingImportPort>(), nullptr, maintenancePort, nullptr);
            ssa::presentation::MainViewModel model(service, commands, nullptr, nullptr, workflows);

            model.actions()->workflows()->compactDatabase();

            QTRY_COMPARE_WITH_TIMEOUT(maintenancePort->vacuumAnalyzeCalls(), std::size_t{1}, 1000);
            QTRY_COMPARE_WITH_TIMEOUT(model.browse()->status()->message(),
                                      QString("Banco compactado"), 1000);
            QCOMPARE(model.actions()->workflows()->lastSucceeded(), true);
        }

        void load_data_menu_rereads_database_instead_of_serving_cache() {
            auto repository = std::make_shared<FakeRepository>(
                FakeRepositoryConfig{.totalRows = std::size_t{25}, .rowCount = std::size_t{10}});
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<FakeCommands>();
            ssa::presentation::MainViewModel model(service, commands);
            auto* browse = model.browse();
            const auto firstPageRequests = [&repository] {
                return std::ranges::count_if(repository->requests(), [](const auto& request) {
                    return request.pageIndex == 0;
                });
            };

            browse->setPageSize(10);
            browse->load();
            // Page 1 plus the two prefetched pages.
            QTRY_COMPARE_WITH_TIMEOUT(repository->requests().size(), std::size_t{3}, 1000);
            QTRY_COMPARE_WITH_TIMEOUT(browse->status()->loading(), false, 1000);
            QCOMPARE(repository->countCalls(), std::size_t{1});
            browse->nextPage();
            QTRY_COMPARE_WITH_TIMEOUT(browse->pageNumber(), 2, 1000);
            QTRY_COMPARE_WITH_TIMEOUT(browse->status()->loading(), false, 1000);
            const auto requestsBeforeLoad = repository->requests().size();

            // An unchanged request is served from the page cache.
            browse->load();
            QCoreApplication::processEvents();
            QCOMPARE(repository->requests().size(), requestsBeforeLoad);

            QSignalSpy optionsResetSpy(
                browse->filters(),
                &ssa::presentation::FilterPanelViewModel::columnValueOptionsReset);
            // "Carregar dados" reads the database again (page, total and filter options) and
            // returns to the first page, since the page count may have shrunk.
            QVERIFY(QMetaObject::invokeMethod(browse, "reload"));

            QTRY_COMPARE_WITH_TIMEOUT(firstPageRequests(), 2, 1000);
            QTRY_COMPARE_WITH_TIMEOUT(repository->countCalls(), std::size_t{2}, 1000);
            QTRY_COMPARE_WITH_TIMEOUT(browse->pageNumber(), 1, 1000);
            QCOMPARE(optionsResetSpy.size(), 1);
        }

        void export_preparation_errors_are_visible_and_allow_retry_data() {
            QTest::addColumn<int>("failure");
            QTest::newRow("factory") << 0;
            QTest::newRow("unknown-column") << 1;
            QTest::newRow("unknown-exception") << 2;
        }

        void export_preparation_errors_are_visible_and_allow_retry() {
            QFETCH(int, failure);
            auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(nullptr);
            bool fail = true;
            ssa::presentation::ExportViewModel model(workflows, [&] {
                ssa::domain::SsaPageRequest request;
                if (fail && failure == 0) {
                    throw std::runtime_error("request factory failed");
                }
                if (fail && failure == 2) {
                    throw 42;
                }
                request.visibleColumns = fail ? std::vector<std::string>{"unknown_legacy"}
                                              : std::vector<std::string>{"numero_ssa"};
                return request;
            });
            QSignalSpy results(&model, &ssa::presentation::ExportViewModel::lastResultChanged);
            QTest::ignoreMessage(QtWarningMsg,
                                 QRegularExpression("ExportViewModel::exportFilteredList.*"));

            model.exportFilteredList(QUrl::fromLocalFile("/ssa-export.csv"));

            QCOMPARE(results.count(), 1);
            QVERIFY(!model.running());
            QVERIFY(!model.lastSucceeded());
            QCOMPARE(model.lastStatus(), QString("failed"));
            QVERIFY(model.lastMessage().contains("Falha"));
            fail = false;
            model.exportFilteredList(QUrl::fromLocalFile("/ssa-export.csv"));
            QTRY_COMPARE_WITH_TIMEOUT(results.count(), 2, 1000);
            QVERIFY(!model.running());
        }

        void second_export_while_one_runs_is_rejected_visibly() {
            auto exportPort = std::make_shared<DelayedTerminalExportPort>();
            auto workflows =
                std::make_shared<ssa::application::SsaWorkflowService>(nullptr, exportPort);
            ssa::presentation::ExportViewModel viewModel(
                workflows, [] { return ssa::domain::SsaPageRequest{}; });
            viewModel.exportFilteredList(QUrl::fromLocalFile("/tmp/ssa-export-first.csv"));
            QTRY_VERIFY_WITH_TIMEOUT(exportPort->started(), 1000);
            QSignalSpy resultSpy(&viewModel,
                                 &ssa::presentation::ExportViewModel::lastResultChanged);

            viewModel.exportFilteredList(QUrl::fromLocalFile("/tmp/ssa-export-second.csv"));
            const auto resultsAfterSecond = resultSpy.count();
            const auto statusAfterSecond = viewModel.lastStatus();
            const bool succeededAfterSecond = viewModel.lastSucceeded();
            const bool firstStillRunning = viewModel.running();
            // Release the first export before asserting so a failure never blocks the worker.
            viewModel.cancel();
            QTRY_VERIFY_WITH_TIMEOUT(exportPort->stopObserved(), 1000);
            exportPort->release();
            QTRY_VERIFY_WITH_TIMEOUT(!viewModel.running(), 1000);

            // The user chose a second file: say it was not written instead of returning silently.
            QCOMPARE(resultsAfterSecond, 1);
            QCOMPARE(statusAfterSecond, QString("rejected"));
            QVERIFY(!succeededAfterSecond);
            QVERIFY(firstStillRunning);
        }

        // Review 2026-12-24 (gui-behavior.md, public errors): the status bar showed the text of
        // the exception.
        void an_export_that_throws_shows_a_public_text_and_logs_the_exception() {
            class ThrowingExportPort final : public ssa::ports::IExportPort {
              public:
                ssa::ports::WorkflowResult
                exportFilteredList(const ssa::ports::ExportFilteredListRequest&,
                                   std::stop_token = {}) override {
                    throw std::runtime_error("disk path=/private/list.csv rc=13");
                }
            };
            ssa::presentation::ExportViewModel viewModel(
                std::make_shared<ssa::application::SsaWorkflowService>(
                    nullptr, std::make_shared<ThrowingExportPort>()),
                [] { return ssa::domain::SsaPageRequest{}; });
            QTest::ignoreMessage(QtWarningMsg,
                                 QRegularExpression("ExportViewModel worker failed:.*rc=13"));

            viewModel.exportFilteredList(QUrl::fromLocalFile("/tmp/ssa-export.csv"));

            QTRY_COMPARE_WITH_TIMEOUT(viewModel.lastStatus(), QString("failed"), 1000);
            QCOMPARE(viewModel.lastMessage(), QStringLiteral("Falha ao exportar dados"));
        }

        void application_shutdownKeepsEventsResponsiveUntilAllTerminals() {
            auto exportPort = std::make_shared<DelayedTerminalExportPort>();
            auto workflows =
                std::make_shared<ssa::application::SsaWorkflowService>(nullptr, exportPort);
            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<FakeCommands>();
            ssa::presentation::MainViewModel model(service, commands, nullptr, nullptr, workflows);
            model.actions()->exports()->exportFilteredList(
                QUrl::fromLocalFile("/tmp/ssa-shutdown-export.csv"));
            QTRY_VERIFY_WITH_TIMEOUT(exportPort->started(), 1000);

            bool eventDelivered = false;
            QTimer::singleShot(0, this, [&eventDelivered] { eventDelivered = true; });
            QElapsedTimer timer;
            timer.start();
            model.requestShutdown();

            QVERIFY(timer.elapsed() < 50);
            QVERIFY(model.shutdownInProgress());
            QVERIFY(!model.shutdownReady());
            QTRY_VERIFY_WITH_TIMEOUT(eventDelivered, 1000);
            QTRY_VERIFY_WITH_TIMEOUT(exportPort->stopObserved(), 1000);
            QVERIFY(!model.shutdownReady());

            exportPort->release();
            QTRY_VERIFY_WITH_TIMEOUT(model.shutdownReady(), 1000);
        }

        void column_header_move_reorders_and_persists_visible_order() {
            ssa::ports::UserPreferencesSnapshot initial;
            initial.visibleColumns = {"situacao", "numero_ssa"};

            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<FakeCommands>();
            auto preferences = std::make_shared<FakePreferences>(initial);
            ssa::presentation::MainViewModel model(service, commands, preferences);

            auto* flow =
                qobject_cast<ssa::presentation::MainColumnFlowCoordinator*>(model.columnFlow());
            QVERIFY(flow != nullptr);
            QVERIFY(flow->moveVisibleColumnAndApply(0, 1));
            const std::vector<std::string> expectedOrder{"numero_ssa", "situacao"};
            QCOMPARE(model.browse()->visibleColumns(), expectedOrder);
            QTRY_COMPARE_WITH_TIMEOUT(preferences->snapshot().visibleColumns.front(),
                                      std::string("numero_ssa"), 1000);
            QCOMPARE(preferences->snapshot().visibleColumns.at(1), std::string("situacao"));
        }

        // Owner 2026-12-08 (item 25): options_section_user_default_comes_back_and_leaves_the_other_
        // sections, which called the four functions for one section alone, went with them.

        // P154 (questionnaire 4): "Aplicar"/"Descartar" was requested by the owner; the immediate
        // in-memory draft and the user default of every section at once are a design choice
        // 2026-12-07, not asked to the owner. "Descartar" puts every section and the filters
        // switch back, "Aplicar" keeps them, and the user default covers every section at once.
        void options_edit_discards_or_applies_and_the_user_default_covers_every_section() {
            auto service =
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
            auto preferences = std::make_shared<OptionsFilePreferences>();
            ssa::presentation::MainViewModel model(service, std::make_shared<FakeCommands>(),
                                                   preferences);
            auto* flow = qobject_cast<ssa::presentation::MainPreferenceFlowCoordinator*>(
                model.preferenceFlow());
            QVERIFY(flow != nullptr);
            auto* ui = model.ui();
            const auto theme = ui->theme();
            const int pageSize = model.browse()->pageSize();

            flow->beginOptionsEdit();
            ui->setTheme("nord");
            ui->setFiltersVisible(false);
            ui->setDetailsVisible(false);
            model.browse()->setPageSize(pageSize + 5);
            flow->discardOptionsEdit();
            QCOMPARE(ui->theme(), theme);
            QVERIFY(ui->filtersVisible());
            QVERIFY(ui->detailsVisible());
            QCOMPARE(model.browse()->pageSize(), pageSize);
            QTRY_COMPARE_WITH_TIMEOUT(QString::fromStdString(preferences->snapshot().theme), theme,
                                      1000);

            // "Aplicar" then the close of the window: the change stays.
            flow->beginOptionsEdit();
            ui->setTheme("nord");
            flow->applyOptionsEdit();
            flow->discardOptionsEdit();
            QCOMPARE(ui->theme(), QString("nord"));

            QVERIFY(!flow->hasAnyUserDefault());
            flow->restoreAllUserDefaults();
            QCOMPARE(flow->defaultsMessage(),
                     QString("Nenhum padr\xC3\xA3o do usu\xC3\xA1rio salvo"));
            ui->setDensity("comfortable");
            QSignalSpy userDefaultsChanged(
                flow, &ssa::presentation::MainPreferenceFlowCoordinator::userDefaultsChanged);
            flow->saveAllAsUserDefault();
            QCOMPARE(userDefaultsChanged.count(), 1);
            // Owner 2026-12-08 (item 25): hasUserDefault(section) is gone; the saved options
            // hold the user default of every section.
            QTRY_COMPARE_WITH_TIMEOUT(preferences->snapshot().userDefaults.size(),
                                      ssa::ports::kPreferenceSections.size(), 1000);
            for (const auto& section : ssa::ports::kPreferenceSections) {
                QVERIFY(preferences->snapshot().userDefaults.contains(std::string{section.name}));
            }
            QCOMPARE(flow->defaultsMessage(), QString("Padr\xC3\xA3o do usu\xC3\xA1rio salvo"));
            ui->setTheme("gruvbox");
            ui->setDensity("compact");
            ui->setDetailsVisible(false);
            // Review 2026-12-07; fix not asked to
            // the owner: one pass over the screen, not one per section.
            QSignalSpy settingsChanged(ui,
                                       &ssa::presentation::UiSettingsViewModel::settingsChanged);
            flow->restoreAllUserDefaults();
            QCOMPARE(settingsChanged.count(), 1);
            QCOMPARE(ui->theme(), QString("nord"));
            QCOMPARE(ui->density(), QString("comfortable"));
            QVERIFY(ui->detailsVisible());
            QCOMPARE(flow->defaultsMessage(), QString("Padr\xC3\xA3o do usu\xC3\xA1rio carregado"));
        }

        // Review 2026-12-07; fix not asked to the
        // owner: "Descartar" puts the SAM tab back too, and closing without a change touches
        // nothing (before, every close applied the options again).
        void options_edit_discard_puts_back_the_sam_tab_and_a_close_without_change_does_nothing() {
            auto service =
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
            ssa::presentation::MainViewModel model(service, std::make_shared<FakeCommands>(),
                                                   std::make_shared<OptionsFilePreferences>());
            auto* flow = qobject_cast<ssa::presentation::MainPreferenceFlowCoordinator*>(
                model.preferenceFlow());
            QVERIFY(flow != nullptr);
            auto* workflows = model.actions()->workflows();
            const int interval = workflows->samIntervalMinutes();

            flow->beginOptionsEdit();
            workflows->setSamIntervalMinutes(interval == 60 ? 90 : 60);
            flow->discardOptionsEdit();
            QCOMPARE(workflows->samIntervalMinutes(), interval);

            QSignalSpy detailsOptions(
                model.ui(), &ssa::presentation::UiSettingsViewModel::detailsOptionsChanged);
            flow->beginOptionsEdit();
            flow->discardOptionsEdit();
            QCOMPARE(detailsOptions.count(), 0);
        }

        // Unapplied Preferencias edits must not flush to disk before "Aplicar", and shutting down
        // with an open draft must persist the opening values rather than the draft.
        void options_edit_draft_waits_for_apply_and_shutdown_keeps_opening_state() {
            auto service =
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
            auto preferences = std::make_shared<OptionsFilePreferences>();
            ssa::presentation::MainViewModel model(service, std::make_shared<FakeCommands>(),
                                                   preferences);
            auto* flow = qobject_cast<ssa::presentation::MainPreferenceFlowCoordinator*>(
                model.preferenceFlow());
            QVERIFY(flow != nullptr);
            auto* ui = model.ui();
            const auto initialTheme = ui->theme();

            flow->beginOptionsEdit();
            ui->setTheme("nord");
            ui->setFiltersVisible(false);
            // Wait past both UiSettingsViewModel (250 ms) and UserPreferencesCoordinator (500 ms).
            QTest::qWait(900);
            QCOMPARE(preferences->saveCount(), 0);
            QCOMPARE(QString::fromStdString(preferences->snapshot().theme), initialTheme);

            flow->discardOptionsEdit();
            QTest::qWait(600);
            QCOMPARE(preferences->saveCount(), 0);
            QCOMPARE(ui->theme(), initialTheme);

            // Applying flushes the edited option to disk.
            flow->beginOptionsEdit();
            ui->setTheme("nord");
            flow->applyOptionsEdit();
            QTRY_COMPARE_WITH_TIMEOUT(QString::fromStdString(preferences->snapshot().theme),
                                      QString("nord"), 1500);
            const int savesAfterApply = preferences->saveCount();
            QVERIFY(savesAfterApply >= 1);

            // Shutdown while another draft is open keeps the last applied state ("nord").
            flow->beginOptionsEdit();
            ui->setTheme("gruvbox");
            QTest::qWait(350);
            QCOMPARE(preferences->saveCount(), savesAfterApply);
            model.requestShutdown();
            QTRY_VERIFY_WITH_TIMEOUT(model.shutdownReady(), 3000);
            QCOMPARE(QString::fromStdString(preferences->snapshot().theme), QString("nord"));
        }

        // A delayed save already scheduled before Preferencias opens must write the opening state,
        // never the unapplied draft edited while the 500 ms timer is still counting down.
        void delayed_save_started_before_options_edit_does_not_leak_draft() {
            auto service =
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
            auto preferences = std::make_shared<OptionsFilePreferences>();
            ssa::presentation::MainViewModel model(service, std::make_shared<FakeCommands>(),
                                                   preferences);
            auto* flow = qobject_cast<ssa::presentation::MainPreferenceFlowCoordinator*>(
                model.preferenceFlow());
            QVERIFY(flow != nullptr);
            auto* ui = model.ui();

            ui->setTheme("nord");
            // Past UiSettingsViewModel (250 ms) so scheduleSavePreferences() ran, still inside
            // UserPreferencesCoordinator (500 ms) so the disk write has not happened yet.
            QTest::qWait(350);
            QCOMPARE(preferences->saveCount(), 0);

            flow->beginOptionsEdit();
            ui->setTheme("gruvbox");
            QTRY_VERIFY_WITH_TIMEOUT(preferences->saveCount() >= 1, 1500);
            QCOMPARE(QString::fromStdString(preferences->snapshot().theme), QString("nord"));

            flow->discardOptionsEdit();
            QCOMPARE(ui->theme(), QString("nord"));
            QCOMPARE(QString::fromStdString(preferences->snapshot().theme), QString("nord"));
        }

        // Owner 2026-12-08 (item 25): options_program_default_of_one_section_keeps_the_rest, which
        // called the program default of one section alone, went with that function.

        // Owner 2026-12-03 (A33): "restaurar tudo" copies the options before changing anything,
        // then every section takes the program defaults; saved filters, column widths, SAM and
        // "meu padrao" stay.
        void options_restore_everything_copies_first_and_keeps_filters_widths_sam_and_meu_padrao() {
            auto initial = preferencesWithFiltersWidthsAndSam();
            initial.theme = "gruvbox";
            initial.fontSize = "large";
            initial.mainLayout = "b";
            initial.detailsCompactFields = true;
            initial.pageSize = 100;
            initial.advancedFilterHiddenCards = {"macro"};
            initial.importExecution.rowsPerChunk = 200;
            auto appearance = std::make_shared<ssa::ports::UserPreferencesSnapshot>();
            appearance->theme = "nord";
            initial.userDefaults = {{"appearance", appearance}};
            auto service =
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
            auto preferences = std::make_shared<OptionsFilePreferences>(initial);
            ssa::presentation::MainViewModel model(service, std::make_shared<FakeCommands>(),
                                                   preferences);
            auto* flow = qobject_cast<ssa::presentation::MainPreferenceFlowCoordinator*>(
                model.preferenceFlow());
            QVERIFY(flow != nullptr);
            auto* ui = model.ui();
            // Owner 2026-12-08 (item 25): hasUserDefault("appearance") before; the appearance is
            // the only user default here, and the saved file is read at the end.
            QVERIFY(flow->hasAnyUserDefault());

            flow->restoreEverything();
            // Owner 2026-12-04 (P148 o7): the copy runs on a worker and nothing changes before it
            // is done.
            QCOMPARE(ui->theme(), QString("gruvbox"));
            QTRY_COMPARE_WITH_TIMEOUT(ui->theme(), QString("ssa-dark"), 1000);
            const auto copied = preferences->backupContent();
            QVERIFY(copied.has_value());
            // The copy holds the options before the restore. Before P148 o2 this read
            // `savesAtBackup() == 0`; now a save still waiting is written first, with the same
            // values, so the contract is the copied content and the restore saved after it.
            QCOMPARE(copied->theme, std::string("gruvbox"));
            QCOMPARE(flow->defaultsMessage(),
                     QString("Op\xC3\xA7\xC3\xB5"
                             "es restauradas. C\xC3\xB3pia em "
                             "ssa_cpp_preferences.backup-20261203-120000.json."));
            QCOMPARE(ui->fontSize(), QString("normal"));
            QCOMPARE(ui->mainLayout(), QString("a"));
            QVERIFY(!ui->detailsCompactFields());
            QCOMPARE(model.browse()->pageSize(), ssa::domain::kDefaultPageSize);
            QVERIFY(ui->advancedFilterHiddenCards().isEmpty());
            QCOMPARE(model.actions()->workflows()->importRowsPerChunk(),
                     ssa::ports::ImportExecutionPreferencesSnapshot::kDefaultRowsPerChunk);
            QVERIFY(flow->hasAnyUserDefault());

            QTRY_COMPARE_WITH_TIMEOUT(QString::fromStdString(preferences->snapshot().theme),
                                      QString("ssa-dark"), 1000);
            QVERIFY(preferences->saveCount() > preferences->savesAtBackup());
            const auto saved = preferences->snapshot();
            QCOMPARE(saved.fontSize, std::string("normal"));
            QCOMPARE(saved.mainLayout, std::string("a"));
            QVERIFY(!saved.detailsCompactFields);
            QCOMPARE(saved.pageSize, ssa::domain::kDefaultPageSize);
            QVERIFY(saved.advancedFilterHiddenCards.empty());
            QCOMPARE(saved.importExecution.rowsPerChunk,
                     ssa::ports::ImportExecutionPreferencesSnapshot::kDefaultRowsPerChunk);
            QCOMPARE(saved.columnWidths.at("situacao"), 90);
            QCOMPARE(saved.savedFilters.size(), std::size_t{1});
            QCOMPARE(saved.savedFilters.front().name, std::string("meu filtro"));
            QCOMPARE(saved.samRefresh.executorSectors, std::string("IEE3,MEL4"));
            QCOMPARE(saved.userDefaults.at("appearance")->theme, std::string("nord"));
        }

        // Review R4 2026-12-09: the program default of the table section alone (item 25, gone)
        // was the only test that brought the visible columns back; "Restaurar tudo" does it now.
        void options_restore_everything_brings_back_the_default_columns() {
            auto initial = preferencesWithFiltersWidthsAndSam();
            auto fewer = ssa::domain::ColumnCatalog::defaultVisibleKeys();
            fewer.pop_back();
            initial.visibleColumns = fewer;
            auto service =
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
            auto preferences = std::make_shared<OptionsFilePreferences>(initial);
            ssa::presentation::MainViewModel model(service, std::make_shared<FakeCommands>(),
                                                   preferences);
            auto* flow = qobject_cast<ssa::presentation::MainPreferenceFlowCoordinator*>(
                model.preferenceFlow());
            QVERIFY(flow != nullptr);
            QCOMPARE(model.browse()->visibleColumns(), fewer);

            flow->restoreEverything();
            QTRY_COMPARE_WITH_TIMEOUT(model.browse()->visibleColumns(),
                                      ssa::domain::ColumnCatalog::defaultVisibleKeys(), 1000);
            QTRY_COMPARE_WITH_TIMEOUT(preferences->snapshot().visibleColumns,
                                      ssa::domain::ColumnCatalog::defaultVisibleKeys(), 1000);
            QCOMPARE(preferences->snapshot().columnWidths.at("situacao"), 90);
        }

        // Owner 2026-12-03 (A33): without the copy nothing is restored and the message says why.
        void options_restore_everything_changes_nothing_when_the_copy_fails() {
            auto initial = preferencesWithFiltersWidthsAndSam();
            initial.theme = "gruvbox";
            auto service =
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
            auto preferences = std::make_shared<OptionsFilePreferences>(initial);
            preferences->failBackup("disco cheio");
            ssa::presentation::MainViewModel model(service, std::make_shared<FakeCommands>(),
                                                   preferences);
            auto* flow = qobject_cast<ssa::presentation::MainPreferenceFlowCoordinator*>(
                model.preferenceFlow());
            QVERIFY(flow != nullptr);

            flow->restoreEverything();
            // P148 o7: the answer of the copy comes back from its worker.
            QTRY_COMPARE_WITH_TIMEOUT(
                flow->defaultsMessage(),
                QString("Op\xC3\xA7\xC3\xB5"
                        "es n\xC3\xA3o restauradas: c\xC3\xB3pia n\xC3\xA3o criada (disco cheio)"),
                1000);
            QCOMPARE(model.ui()->theme(), QString("gruvbox"));
            QTest::qWait(400);
            // Before P148 o2 this read `saveCount() == 0`; a save still waiting may now be
            // written before the copy, with the same values, so the contract is what is saved.
            QCOMPARE(preferences->snapshot().theme, std::string("gruvbox"));
        }

        // External review 2026-12-28: with Preferencias open, the copy took the edits still
        // waiting for "Aplicar", and the restore saved the ones that no section holds.
        void options_restore_everything_leaves_out_the_edits_that_wait_for_apply() {
            auto initial = preferencesWithFiltersWidthsAndSam();
            initial.theme = "gruvbox";
            auto service =
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
            auto preferences = std::make_shared<OptionsFilePreferences>(initial);
            ssa::presentation::MainViewModel model(service, std::make_shared<FakeCommands>(),
                                                   preferences);
            auto* flow = qobject_cast<ssa::presentation::MainPreferenceFlowCoordinator*>(
                model.preferenceFlow());
            QVERIFY(flow != nullptr);
            QVERIFY(model.ui()->filtersVisible());

            flow->beginOptionsEdit();
            model.ui()->setTheme(QStringLiteral("nord"));
            model.ui()->setFiltersVisible(false);
            flow->restoreEverything();
            QTRY_COMPARE_WITH_TIMEOUT(model.ui()->theme(), QString("ssa-dark"), 1000);
            const auto copied = preferences->backupContent();
            QVERIFY(copied.has_value());
            QCOMPARE(copied->theme, std::string("gruvbox"));
            QVERIFY(copied->filtersVisible);
            QTRY_COMPARE_WITH_TIMEOUT(preferences->snapshot().theme, std::string("ssa-dark"), 1000);
            QVERIFY(preferences->snapshot().filtersVisible);

            flow->discardOptionsEdit();
            QVERIFY(model.ui()->filtersVisible());
            QCOMPARE(model.ui()->theme(), QString("ssa-dark"));
        }

        // External review 2026-12-28: when the options on screen could not be saved, the copy was
        // made without them and "Restaurar tudo" went on.
        void options_restore_everything_changes_nothing_when_the_save_before_the_copy_fails() {
            auto initial = preferencesWithFiltersWidthsAndSam();
            initial.theme = "gruvbox";
            auto service =
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
            auto preferences = std::make_shared<OptionsFilePreferences>(initial);
            ssa::presentation::MainViewModel model(service, std::make_shared<FakeCommands>(),
                                                   preferences);
            auto* flow = qobject_cast<ssa::presentation::MainPreferenceFlowCoordinator*>(
                model.preferenceFlow());
            QVERIFY(flow != nullptr);
            preferences->failSave("disco cheio");
            model.ui()->setTheme(QStringLiteral("nord"));

            flow->restoreEverything();
            QTRY_COMPARE_WITH_TIMEOUT(
                flow->defaultsMessage(),
                QString("Op\xC3\xA7\xC3\xB5"
                        "es n\xC3\xA3o restauradas: c\xC3\xB3pia n\xC3\xA3o criada (disco cheio)"),
                1000);
            QCOMPARE(model.ui()->theme(), QString("nord"));
            QVERIFY(!preferences->backupContent().has_value());
        }

        // Owner 2026-12-04 (P148 o1): with no options file "Restaurar tudo" has nothing to copy,
        // applies the program defaults and says so.
        void options_restore_everything_without_a_file_applies_the_program_defaults() {
            auto initial = preferencesWithFiltersWidthsAndSam();
            initial.theme = "gruvbox";
            auto service =
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
            // FakePreferences keeps the port's backup(): no file, nothing to copy.
            auto preferences = std::make_shared<FakePreferences>(initial);
            ssa::presentation::MainViewModel model(service, std::make_shared<FakeCommands>(),
                                                   preferences);
            auto* flow = qobject_cast<ssa::presentation::MainPreferenceFlowCoordinator*>(
                model.preferenceFlow());
            QVERIFY(flow != nullptr);

            flow->restoreEverything();
            QTRY_COMPARE_WITH_TIMEOUT(model.ui()->theme(), QString("ssa-dark"), 1000);
            QCOMPARE(
                flow->defaultsMessage(),
                QString("Nenhuma prefer\xC3\xAAncia salva; padr\xC3\xA3o do programa aplicado."));
            QTRY_COMPARE_WITH_TIMEOUT(QString::fromStdString(preferences->snapshot().theme),
                                      QString("ssa-dark"), 1000);
            QCOMPARE(preferences->snapshot().savedFilters.size(), std::size_t{1});
        }

        // Owner 2026-12-04 (P148 o2): a change still waiting for its delayed save is written
        // before the copy, so the copy holds it.
        void options_copy_holds_the_change_still_waiting_to_be_saved() {
            auto initial = preferencesWithFiltersWidthsAndSam();
            initial.theme = "gruvbox";
            auto service =
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
            auto preferences = std::make_shared<OptionsFilePreferences>(initial);
            ssa::presentation::MainViewModel model(service, std::make_shared<FakeCommands>(),
                                                   preferences);
            auto* flow = qobject_cast<ssa::presentation::MainPreferenceFlowCoordinator*>(
                model.preferenceFlow());
            QVERIFY(flow != nullptr);

            model.ui()->setTheme(QStringLiteral("nord"));
            flow->restoreEverything();
            // A second request while the first is copying changes nothing and says why.
            flow->restoreEverything();
            QCOMPARE(
                flow->defaultsMessage(),
                QString(
                    "Aguarde: a opera\xC3\xA7\xC3\xA3o anterior ainda est\xC3\xA1 em andamento"));
            QTRY_COMPARE_WITH_TIMEOUT(model.ui()->theme(), QString("ssa-dark"), 1000);
            const auto copied = preferences->backupContent();
            QVERIFY(copied.has_value());
            QCOMPARE(copied->theme, std::string("nord"));
            QVERIFY(preferences->savesAtBackup() >= 1);
        }

        // Owner 2026-12-03 (A34): a file read whole gives its sections and "meu padrao" and never
        // the SAM settings or the saved filters; a file with a wrong-typed key, of a newer
        // version or not local changes nothing and the message says why.
        void options_import_applies_the_sections_and_refuses_a_file_it_cannot_read_whole() {
            auto initial = preferencesWithFiltersWidthsAndSam();
            initial.theme = "nord";
            auto file = ssa::ports::defaultUserPreferences();
            file.theme = "gruvbox";
            file.fontSize = "larger";
            file.mainLayout = "today";
            file.pageSize = 100;
            file.samRefresh.executorSectors = "MEL4";
            file.savedFilters = {ssa::ports::SavedFilterSnapshot{
                .name = "do arquivo",
                .filters = ssa::ports::FilterPreferencesSnapshot{.searchText = "outro"}}};
            auto details = std::make_shared<ssa::ports::UserPreferencesSnapshot>();
            details->detailsVisible = false;
            file.userDefaults = {{"details", details}};
            auto service =
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
            auto preferences = std::make_shared<OptionsFilePreferences>(initial);
            preferences->setFile(file);
            ssa::presentation::MainViewModel model(service, std::make_shared<FakeCommands>(),
                                                   preferences);
            auto* flow = qobject_cast<ssa::presentation::MainPreferenceFlowCoordinator*>(
                model.preferenceFlow());
            QVERIFY(flow != nullptr);
            auto* ui = model.ui();
            const auto url = QUrl::fromLocalFile(QStringLiteral("/opcoes/outro.json"));

            flow->importFrom(url);
            // P148 o7: the file is read and the options copied on a worker; nothing changes
            // before both are done.
            QCOMPARE(ui->theme(), QString("nord"));
            QTRY_COMPARE_WITH_TIMEOUT(ui->theme(), QString("gruvbox"), 1000);
            // Review 2026-12-04: the options in use are copied before the file replaces them.
            const auto copied = preferences->backupContent();
            QVERIFY(copied.has_value());
            QCOMPARE(copied->theme, std::string("nord"));
            QCOMPARE(ui->theme(), QString("gruvbox"));
            QCOMPARE(ui->fontSize(), QString("larger"));
            QCOMPARE(ui->mainLayout(), QString("today"));
            QCOMPARE(model.browse()->pageSize(), 100);
            // Owner 2026-12-08 (item 25): hasUserDefault("details") before; the file brings the
            // only user default here, and the saved file is read below.
            QVERIFY(flow->hasAnyUserDefault());
            QCOMPARE(flow->defaultsMessage(),
                     QString("Op\xC3\xA7\xC3\xB5"
                             "es recuperadas de outro.json. C\xC3\xB3pia em "
                             "ssa_cpp_preferences.backup-20261203-120000.json."));
            QTRY_COMPARE_WITH_TIMEOUT(QString::fromStdString(preferences->snapshot().theme),
                                      QString("gruvbox"), 1000);
            const auto saved = preferences->snapshot();
            QCOMPARE(saved.samRefresh.executorSectors, std::string("IEE3,MEL4"));
            QCOMPARE(saved.savedFilters.size(), std::size_t{1});
            QCOMPARE(saved.savedFilters.front().name, std::string("meu filtro"));
            QCOMPARE(saved.columnWidths.at("situacao"), 90);
            QVERIFY(!saved.userDefaults.at("details")->detailsVisible);

            auto wrong = file;
            wrong.theme = "dark";
            wrong.pageSize = 200;
            wrong.ignoredKeys = {"theme", "user_defaults.table.page_size"};
            preferences->setFile(wrong);
            flow->importFrom(url);
            QTRY_COMPARE_WITH_TIMEOUT(flow->defaultsMessage(),
                                      QString("Arquivo recusado: valor de tipo errado em theme, "
                                              "user_defaults.table.page_size"),
                                      1000);
            QCOMPARE(ui->theme(), QString("gruvbox"));
            QCOMPARE(model.browse()->pageSize(), 100);

            preferences->failFile("unsupported future schema_version in preferences file");
            flow->importFrom(url);
            QTRY_COMPARE_WITH_TIMEOUT(flow->defaultsMessage(),
                                      QString("Arquivo recusado: unsupported future "
                                              "schema_version in preferences file"),
                                      1000);
            QCOMPARE(ui->theme(), QString("gruvbox"));

            flow->importFrom(QUrl(QStringLiteral("https://exemplo.test/opcoes.json")));
            QCOMPARE(flow->defaultsMessage(),
                     QString("Arquivo recusado: n\xC3\xA3o \xC3\xA9 um arquivo local"));

            // Review 2026-12-04: without the copy a file read whole changes nothing either.
            preferences->failFile({});
            preferences->setFile(file);
            preferences->failBackup("disco cheio");
            ui->setTheme(QStringLiteral("nord"));
            flow->importFrom(url);
            QTRY_COMPARE_WITH_TIMEOUT(
                flow->defaultsMessage(),
                QString("Op\xC3\xA7\xC3\xB5"
                        "es n\xC3\xA3o recuperadas: c\xC3\xB3pia n\xC3\xA3o criada (disco cheio)"),
                1000);
            QCOMPARE(ui->theme(), QString("nord"));
        }

        // PR #18 review: a user theme this version cannot read no longer refuses the whole
        // file; the rest is applied and the message names the theme. Another ignored key still
        // refuses it (slot above).
        void options_import_applies_a_file_with_an_unread_user_theme_and_names_it() {
            auto initial = preferencesWithFiltersWidthsAndSam();
            initial.theme = "nord";
            auto file = ssa::ports::defaultUserPreferences();
            file.theme = "gruvbox";
            file.ignoredKeys = {"user_themes.Meu tema"};
            auto service =
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
            auto preferences = std::make_shared<OptionsFilePreferences>(initial);
            preferences->setFile(file);
            ssa::presentation::MainViewModel model(service, std::make_shared<FakeCommands>(),
                                                   preferences);
            auto* flow = qobject_cast<ssa::presentation::MainPreferenceFlowCoordinator*>(
                model.preferenceFlow());
            QVERIFY(flow != nullptr);

            flow->importFrom(QUrl::fromLocalFile(QStringLiteral("/opcoes/outro.json")));
            QTRY_COMPARE_WITH_TIMEOUT(model.ui()->theme(), QString("gruvbox"), 1000);
            QCOMPARE(flow->defaultsMessage(),
                     QString("Op\xC3\xA7\xC3\xB5"
                             "es recuperadas de outro.json. C\xC3\xB3pia em "
                             "ssa_cpp_preferences.backup-20261203-120000.json. Temas "
                             "n\xC3\xA3o lidos: Meu tema."));
        }

        // Review 2026-12-24: "Recuperar de arquivo" brings the themes of the user that are missing
        // here and puts the one the file names on screen (the theme before it stayed); a theme
        // with the same name keeps its colors. "Descartar" brings no deleted theme back.
        void options_import_adds_the_missing_user_themes() {
            auto initial = ssa::ports::defaultUserPreferences();
            initial.theme = "nord";
            initial.userThemes = {{"Meu", {.base = "nord", .colors = {{"accent", "#aa0000"}}}}};
            auto file = ssa::ports::defaultUserPreferences();
            file.theme = "Do arquivo";
            file.userThemes = {
                {"Meu", {.base = "paper", .colors = {{"accent", "#00bb00"}}}},
                {"Do arquivo", {.base = "gruvbox", .colors = {{"text", "#010203"}}}}};
            // The reader names a theme that lost a color as it names one left out whole.
            file.ignoredKeys = {"user_themes.Do arquivo", "user_themes.Estragado"};
            auto preferences = std::make_shared<OptionsFilePreferences>(initial);
            preferences->setFile(file);
            ssa::presentation::MainViewModel model(
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>()),
                std::make_shared<FakeCommands>(), preferences);
            auto* flow = qobject_cast<ssa::presentation::MainPreferenceFlowCoordinator*>(
                model.preferenceFlow());
            QVERIFY(flow != nullptr);
            auto* ui = model.ui();

            flow->beginOptionsEdit();
            flow->importFrom(QUrl::fromLocalFile(QStringLiteral("/opcoes/outro.json")));
            QTRY_COMPARE_WITH_TIMEOUT(ui->theme(), QString("Do arquivo"), 1000);
            QVERIFY(flow->defaultsMessage().endsWith(QStringLiteral(
                " Temas n\u00E3o lidos: Estragado. Temas lidos em parte: Do arquivo.")));
            QCOMPARE(ui->userThemes().size(), 2);
            QTRY_COMPARE_WITH_TIMEOUT(preferences->snapshot().theme, std::string("Do arquivo"),
                                      1000);
            const auto saved = preferences->snapshot();
            QVERIFY(saved.userThemes.at("Meu") == initial.userThemes.at("Meu"));
            QVERIFY(saved.userThemes.at("Do arquivo") == file.userThemes.at("Do arquivo"));

            QCOMPARE(ui->deleteUserTheme("Do arquivo"), QString{});
            flow->discardOptionsEdit();
            QVERIFY(!ui->userThemes().contains("Do arquivo"));
            QCOMPARE(ui->theme(), QString("gruvbox"));
        }

        void options_import_names_the_user_themes_over_the_limit() {
            const ssa::ports::UserThemeSnapshot theme{.base = "nord", .colors = {}};
            auto initial = ssa::ports::defaultUserPreferences();
            for (std::size_t index = 1; index < ssa::ports::kMaxUserThemes; ++index) {
                initial.userThemes.emplace("Tema " + std::to_string(index), theme);
            }
            auto file = ssa::ports::defaultUserPreferences();
            file.userThemes = {{"A cabe", theme}, {"B sobra", theme}, {"Tema 1", theme}};
            auto preferences = std::make_shared<OptionsFilePreferences>(initial);
            preferences->setFile(file);
            ssa::presentation::MainViewModel model(
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>()),
                std::make_shared<FakeCommands>(), preferences);
            auto* flow = qobject_cast<ssa::presentation::MainPreferenceFlowCoordinator*>(
                model.preferenceFlow());
            QVERIFY(flow != nullptr);

            flow->importFrom(QUrl::fromLocalFile(QStringLiteral("/opcoes/outro.json")));
            QTRY_COMPARE_WITH_TIMEOUT(
                flow->defaultsMessage(),
                QString("Op\xC3\xA7\xC3\xB5"
                        "es recuperadas de outro.json. C\xC3\xB3pia em "
                        "ssa_cpp_preferences.backup-20261203-120000.json. Temas "
                        "n\xC3\xA3o lidos: B sobra."),
                1000);
            QCOMPARE(model.ui()->userThemes().size(),
                     static_cast<qsizetype>(ssa::ports::kMaxUserThemes));
            QVERIFY(model.ui()->userThemes().contains("A cabe"));
        }

        // Plan finding 12 (2026-12-03): a value changed just before a restore, whose delayed save
        // is still waiting, must not come back once the save queue drains.
        void options_restore_wins_over_a_change_still_waiting_to_be_saved() {
            auto service =
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
            auto preferences = std::make_shared<FakePreferences>();
            ssa::presentation::MainViewModel model(service, std::make_shared<FakeCommands>(),
                                                   preferences);
            auto* flow = qobject_cast<ssa::presentation::MainPreferenceFlowCoordinator*>(
                model.preferenceFlow());
            QVERIFY(flow != nullptr);
            auto* ui = model.ui();
            // Owner 2026-12-08 (item 25): the restore was restoreSectionFactoryDefault(
            // "appearance"); now the user default, saved here with the starting values.
            QCOMPARE(ui->density(), QString("compact"));
            QCOMPARE(ui->mainLayout(), QString("a"));
            flow->saveAllAsUserDefault();

            ui->setDensity("comfortable");
            ui->setMainLayout("b");
            // The view model already asked for the save; the delayed save itself still waits.
            QTest::qWait(300);
            flow->restoreAllUserDefaults();
            // Every delayed save has run by now.
            QTest::qWait(1200);
            QCOMPARE(ui->density(), QString("compact"));
            QCOMPARE(ui->mainLayout(), QString("a"));
            QCOMPARE(preferences->snapshot().density, std::string("compact"));
            QCOMPARE(preferences->snapshot().mainLayout, std::string("a"));
        }

        // Review R4 2026-12-09 (finding 3): "Carregar padrao", the only user default path since
        // item 25, leaves the saved filters, the column widths and Atualizacao SAM as they are now,
        // also when they changed after the default was saved.
        void options_user_default_keeps_filters_widths_and_sam_refresh() {
            // The wait added to this slot follows the measured speed (MeasuredWait.h); the base is
            // the fixed wait of the older slots of this file.
            constexpr int kSavedBaseMs = 1000;
            auto service =
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
            auto preferences =
                std::make_shared<FakePreferences>(preferencesWithFiltersWidthsAndSam());
            ssa::presentation::MainViewModel model(service, std::make_shared<FakeCommands>(),
                                                   preferences);
            auto* flow = qobject_cast<ssa::presentation::MainPreferenceFlowCoordinator*>(
                model.preferenceFlow());
            QVERIFY(flow != nullptr);
            flow->saveAllAsUserDefault();

            model.browse()->search()->setText("segundo");
            QVERIFY(QMetaObject::invokeMethod(flow, "saveCurrentFilter",
                                              Q_ARG(QString, QString("segundo filtro"))));
            QVERIFY(model.columns()->setColumnWidth("situacao", 120));
            QMetaObject::invokeMethod(model.columnFlow(), "applyColumnSettings");
            model.ui()->setMainLayout("b");
            // The store has "a" from the start, so the wait for "a" below ended at once and the
            // slot read the store before the saves above reached it: a save asked while another
            // one runs waits for the event loop (Windows CI of pull request 25: 1 saved filter).
            // With "b" saved first, that wait is for the save the restore makes.
            QTRY_COMPARE_WITH_TIMEOUT(QString::fromStdString(preferences->snapshot().mainLayout),
                                      QString("b"), ssa::tests::measuredWaitMs(kSavedBaseMs));

            flow->restoreAllUserDefaults();
            QCOMPARE(model.ui()->mainLayout(), QString("a"));
            QTRY_COMPARE_WITH_TIMEOUT(QString::fromStdString(preferences->snapshot().mainLayout),
                                      QString("a"), 1000);
            const auto saved = preferences->snapshot();
            QCOMPARE(saved.savedFilters.size(), std::size_t{2});
            QCOMPARE(saved.columnWidths.at("situacao"), 120);
            QCOMPARE(saved.samRefresh.executorSectors, std::string("IEE3,MEL4"));
        }

        // Review R4 2026-12-09 (finding 4): "Restaurar tudo" also puts the page, the zoom and the
        // column width of the Navegador do SAM back to their defaults (their own section since
        // 2026-12-08, design choice, not asked to the owner).
        void options_restore_everything_puts_back_the_sam_browser_options() {
            auto initial = preferencesWithFiltersWidthsAndSam();
            initial.samPageMode = "dark";
            initial.samZoomPercent = 150;
            initial.samColumnPercent = 65;
            auto service =
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
            auto preferences = std::make_shared<OptionsFilePreferences>(initial);
            ssa::presentation::MainViewModel model(service, std::make_shared<FakeCommands>(),
                                                   preferences);
            auto* flow = qobject_cast<ssa::presentation::MainPreferenceFlowCoordinator*>(
                model.preferenceFlow());
            QVERIFY(flow != nullptr);
            auto* ui = model.ui();
            QCOMPARE(ui->samZoomPercent(), 150);

            flow->restoreEverything();
            QTRY_COMPARE_WITH_TIMEOUT(ui->samZoomPercent(), 90,
                                      1000); // owner 2026-12-09: 90 by default
            QCOMPARE(ui->samPageMode(), QString("theme"));
            QCOMPARE(ui->samColumnPercent(), 50);
            QTRY_COMPARE_WITH_TIMEOUT(preferences->snapshot().samZoomPercent, 90, 1000);
            QCOMPARE(preferences->snapshot().samRefresh.executorSectors, std::string("IEE3,MEL4"));
        }

        // Owner 2026-12-03 (A25, A26 and the main window split): font size, main layout and the
        // compact field order are saved and restored; the compact order never moves the standard
        // one.
        void ui_font_size_main_layout_and_compact_field_order_are_saved_and_restored() {
            auto service =
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
            auto commands = std::make_shared<FakeCommands>();
            auto preferences = std::make_shared<FakePreferences>();
            const auto defaults = ssa::domain::ColumnCatalog::defaultDetailsFieldKeys();
            std::vector<std::string> edited;
            {
                ssa::presentation::MainViewModel model(service, commands, preferences);
                auto* ui = model.ui();
                QCOMPARE(ui->fontSize(), QString("normal"));
                QCOMPARE(ui->mainLayout(), QString("a"));
                ui->setFontSize("huge");
                ui->setMainLayout("c");
                QCOMPARE(ui->fontSize(), QString("normal"));
                QCOMPARE(ui->mainLayout(), QString("a"));
                QSignalSpy fontSizeChanged(
                    ui, &ssa::presentation::UiSettingsViewModel::fontSizeChanged);
                QSignalSpy mainLayoutChanged(
                    ui, &ssa::presentation::UiSettingsViewModel::mainLayoutChanged);
                ui->setFontSize("large");
                ui->setMainLayout("today");
                QCOMPARE(fontSizeChanged.count(), 1);
                QCOMPARE(mainLayoutChanged.count(), 1);

                auto* compact = ui->detailsCompactFieldOrder();
                QCOMPARE(compact->order(), defaults);
                ui->moveDetailsCompactField(1, 0);
                ui->includeDetailsCompactField(compact->rowCount() - 1);
                edited = compact->order();
                QCOMPARE(edited.at(0), defaults.at(1));
                QCOMPARE(edited.size(), defaults.size() + 1);
                QCOMPARE(ui->detailsFieldOrder()->order(), defaults);
                QTRY_COMPARE_WITH_TIMEOUT(preferences->snapshot().detailsCompactFieldOrder, edited,
                                          1000);
                QCOMPARE(preferences->snapshot().fontSize, std::string("large"));
                QCOMPARE(preferences->snapshot().mainLayout, std::string("today"));
                QCOMPARE(preferences->snapshot().detailsFieldOrder, defaults);
            }

            ssa::presentation::MainViewModel restored(service, commands, preferences);
            QCOMPARE(restored.ui()->fontSize(), QString("large"));
            QCOMPARE(restored.ui()->mainLayout(), QString("today"));
            QCOMPARE(restored.ui()->detailsCompactFieldOrder()->order(), edited);
            QCOMPARE(restored.ui()->detailsFieldOrder()->order(), defaults);
            restored.ui()->resetDetailsCompactFieldOrder();
            QCOMPARE(restored.ui()->detailsCompactFieldOrder()->order(), defaults);
            QTRY_COMPARE_WITH_TIMEOUT(preferences->snapshot().detailsCompactFieldOrder, defaults,
                                      1000);
        }

        // Owner 2026-12-08 (items 17 and 19): the page mode, the zoom and the column width of the
        // SAM browser are saved and read back. Design recommendation, no owner answer on it: they
        // are kept inside their ranges, and "Descartar" of Preferencias gives them back.
        void sam_browser_options_are_saved_restored_and_discarded() {
            auto service =
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
            auto commands = std::make_shared<FakeCommands>();
            auto preferences = std::make_shared<FakePreferences>();
            {
                ssa::presentation::MainViewModel model(service, commands, preferences);
                auto* ui = model.ui();
                QCOMPARE(ui->samPageMode(), QString("theme"));
                QCOMPARE(ui->samZoomPercent(), 90); // owner 2026-12-09: 90 by default
                QCOMPARE(ui->samColumnPercent(), 50);
                QSignalSpy changed(
                    ui, &ssa::presentation::UiSettingsViewModel::samBrowserOptionsChanged);
                // An unknown mode and values that change nothing are not a change.
                ui->setSamPageMode("inverted");
                ui->setSamZoomPercent(90);
                ui->setSamColumnPercent(50);
                QCOMPARE(changed.count(), 0);
                QCOMPARE(ui->samPageMode(), QString("theme"));

                ui->setSamPageMode("dark");
                // The range of the web view.
                ui->setSamZoomPercent(9000);
                QCOMPARE(ui->samZoomPercent(), 500);
                ui->setSamZoomPercent(1);
                QCOMPARE(ui->samZoomPercent(), 25);
                ui->setSamZoomPercent(150);
                // Owner 2026-12-10: the share of the SAM column, 30 to 70 (was a width in px,
                // 0 for half).
                ui->setSamColumnPercent(65);
                QTRY_COMPARE_WITH_TIMEOUT(preferences->snapshot().samColumnPercent, 65, 1000);
                QCOMPARE(preferences->snapshot().samPageMode, std::string("dark"));
                QCOMPARE(preferences->snapshot().samZoomPercent, 150);
            }

            ssa::presentation::MainViewModel restored(service, commands, preferences);
            auto* ui = restored.ui();
            QCOMPARE(ui->samPageMode(), QString("dark"));
            QCOMPARE(ui->samZoomPercent(), 150);
            QCOMPARE(ui->samColumnPercent(), 65);

            auto* flow = qobject_cast<ssa::presentation::MainPreferenceFlowCoordinator*>(
                restored.preferenceFlow());
            QVERIFY(flow != nullptr);
            flow->beginOptionsEdit();
            ui->setSamPageMode("light");
            ui->setSamZoomPercent(80);
            ui->setSamColumnPercent(40);
            flow->discardOptionsEdit();
            QCOMPARE(ui->samPageMode(), QString("dark"));
            QCOMPARE(ui->samZoomPercent(), 150);
            QCOMPARE(ui->samColumnPercent(), 65);
        }

        // Owner 2026-12-10 ("0,50 corresponde a metade ... deixar faixa entre 30% e 70%"): the
        // share of the SAM column is half by default and stays in 30 to 70, every value of the
        // range its own (no value means "half of the window").
        void sam_column_share_is_half_by_default_and_stays_in_its_range() {
            auto service =
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
            auto preferences = std::make_shared<FakePreferences>();
            ssa::presentation::MainViewModel model(service, std::make_shared<FakeCommands>(),
                                                   preferences);
            auto* ui = model.ui();
            QCOMPARE(ui->samColumnPercent(), 50);
            QCOMPARE(ui->samMinimumColumnPercent(), 30);
            QCOMPARE(ui->samMaximumColumnPercent(), 70);
            const std::array<std::pair<int, int>, 7> cases{
                {{0, 30}, {29, 30}, {30, 30}, {45, 45}, {70, 70}, {71, 70}, {100, 70}}};
            for (const auto& [typed, kept] : cases) {
                ui->setSamColumnPercent(typed);
                QCOMPARE(ui->samColumnPercent(), kept);
            }
            QTRY_COMPARE_WITH_TIMEOUT(preferences->snapshot().samColumnPercent, 70, 1000);
        }

        // Owner 2026-12-08 (items 18, 19): the choices of the Analises window are saved, read
        // back in their ranges and given back by "Descartar" of Preferencias.
        void analytics_options_are_saved_restored_and_discarded() {
            auto service =
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
            auto commands = std::make_shared<FakeCommands>();
            auto preferences = std::make_shared<FakePreferences>();
            {
                ssa::presentation::MainViewModel model(service, commands, preferences);
                auto* ui = model.ui();
                QCOMPARE(ui->analyticsOptions().value("metric").toInt(), 1);
                QCOMPARE(ui->analyticsOptions().size(),
                         qsizetype(ssa::ports::kAnalyticsOptions.size()));
                QSignalSpy changed(
                    ui, &ssa::presentation::UiSettingsViewModel::analyticsOptionsChanged);
                // An unknown key and the value already kept are not a change.
                ui->setAnalyticsOption("colour", 1);
                ui->setAnalyticsOption("metric", 1);
                QCOMPARE(changed.count(), 0);
                // Out of range is the default.
                ui->setAnalyticsOption("person_role", 0);
                ui->setAnalyticsOption("person_role", 7);
                QCOMPARE(ui->analyticsOptions().value("person_role").toInt(), 2);
                ui->setAnalyticsOption("metric", 8);
                ui->setAnalyticsOption("chart_table", 1);
                QCOMPARE(changed.count(), 4);
                QTRY_COMPARE_WITH_TIMEOUT(preferences->snapshot().analyticsOptions.at("metric"), 8,
                                          1000);
                QCOMPARE(preferences->snapshot().analyticsOptions.at("chart_table"), 1);
            }

            ssa::presentation::MainViewModel restored(service, commands, preferences);
            auto* ui = restored.ui();
            QCOMPARE(ui->analyticsOptions().value("metric").toInt(), 8);
            QCOMPARE(ui->analyticsOptions().value("chart_table").toInt(), 1);

            auto* flow = qobject_cast<ssa::presentation::MainPreferenceFlowCoordinator*>(
                restored.preferenceFlow());
            QVERIFY(flow != nullptr);
            flow->beginOptionsEdit();
            ui->setAnalyticsOption("metric", 3);
            flow->discardOptionsEdit();
            QCOMPARE(ui->analyticsOptions().value("metric").toInt(), 8);
        }

        // Owner 2026-12-09: a theme of the program is never overwritten; changed colors are
        // saved as a theme of the user, put on screen and kept for the next start.
        void user_themes_never_overwrite_a_program_theme_and_are_restored() {
            auto service =
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
            auto commands = std::make_shared<FakeCommands>();
            auto preferences = std::make_shared<FakePreferences>();
            {
                ssa::presentation::MainViewModel model(service, commands, preferences);
                auto* ui = model.ui();
                const QVariantMap colors{{"accent", "#AA0000"}};
                QVERIFY(!ui->saveUserTheme("catppuccin", "nord", colors).isEmpty());
                QVERIFY(!ui->saveUserTheme("  ", "nord", colors).isEmpty());
                QVERIFY(!ui->saveUserTheme("Meu", "system", colors).isEmpty());
                QVERIFY(!ui->saveUserTheme("Meu", "nord", {{"accent", "red"}}).isEmpty());
                QVERIFY(!ui->saveUserTheme("Meu", "nord", {{"glow", "#000000"}}).isEmpty());
                QVERIFY(ui->userThemes().isEmpty());

                QSignalSpy changed(ui, &ssa::presentation::UiSettingsViewModel::userThemesChanged);
                QCOMPARE(ui->saveUserTheme(" Meu ", "nord", colors), QString{});
                QCOMPARE(changed.count(), 1);
                QCOMPARE(ui->theme(), QString{"Meu"});
                const auto saved = ui->userThemes().value("Meu").toMap();
                QCOMPARE(saved.value("base").toString(), QString{"nord"});
                QCOMPARE(saved.value("colors").toMap().value("accent").toString(),
                         QString{"#aa0000"});
                // From a theme of the user: its base and colors stay, the new color is added.
                QCOMPARE(ui->saveUserTheme("Meu 2", "Meu", {{"text", "#010203"}}), QString{});
                const auto second = ui->userThemes().value("Meu 2").toMap();
                QCOMPARE(second.value("base").toString(), QString{"nord"});
                QCOMPARE(second.value("colors").toMap().size(), 2);
                QTRY_COMPARE_WITH_TIMEOUT(preferences->snapshot().userThemes.size(), std::size_t{2},
                                          1000);
                QCOMPARE(preferences->snapshot().theme, std::string{"Meu 2"});
            }

            ssa::presentation::MainViewModel restored(service, commands, preferences);
            auto* ui = restored.ui();
            QCOMPARE(ui->theme(), QString{"Meu 2"});
            QCOMPARE(ui->userThemes().size(), 2);

            // Inside Preferencias a saved theme is written at once; the other choices and the
            // theme on screen still wait for "Aplicar", and "Descartar" keeps the saved theme.
            auto* flow = qobject_cast<ssa::presentation::MainPreferenceFlowCoordinator*>(
                restored.preferenceFlow());
            QVERIFY(flow != nullptr);
            flow->beginOptionsEdit();
            ui->setDensity("comfortable");
            QCOMPARE(ui->saveUserTheme("Meu 3", "paper", {{"window", "#fefefe"}}), QString{});
            QTRY_COMPARE_WITH_TIMEOUT(preferences->snapshot().userThemes.size(), std::size_t{3},
                                      1000);
            QCOMPARE(preferences->snapshot().theme, std::string{"Meu 2"});
            QVERIFY(preferences->snapshot().density != "comfortable");
            flow->discardOptionsEdit();
            QCOMPARE(ui->theme(), QString{"Meu 2"});
            QCOMPARE(ui->userThemes().size(), 3);
        }

        // The name field of the theme editor stops at 40 characters (ThemeColorsEditor.qml); the
        // check counts characters too, so a name with accents (2 bytes each in UTF-8) still fits.
        void user_theme_name_limit_counts_characters_not_bytes() {
            auto service =
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
            ssa::presentation::MainViewModel model(service, std::make_shared<FakeCommands>(),
                                                   std::make_shared<FakePreferences>());
            auto* ui = model.ui();
            const QVariantMap colors{{"accent", "#AA0000"}};
            // 37 + 3 accented letters = 40 characters, 43 bytes.
            const QString longest =
                QString(37, u'a') + QString::fromUtf8("\xC3\xA9\xC3\xA7\xC3\xA3");
            QCOMPARE(ui->saveUserTheme(longest, "nord", colors), QString{});
            QCOMPARE(ui->saveUserTheme(longest + u'a', "nord", colors),
                     QStringLiteral("Nome longo demais."));
        }

        // Owner 2026-12-20 (P157 (9), "e logico que sim"): a theme of the user is renamed or
        // deleted; the theme on screen, the theme Preferencias opened with and "meu padrao" follow
        // it (deleted: its base), and the file is written at once, as for a save.
        void user_themes_are_renamed_and_deleted() {
            PreferencesFlowFixture fixture;
            auto* ui = fixture.ui;
            auto* flow = fixture.flow;
            const auto& preferences = fixture.preferences;
            QVERIFY(flow != nullptr);
            const QVariantMap colors{{"accent", "#AA0000"}};
            QCOMPARE(ui->saveUserTheme("Meu", "nord", colors), QString{});
            QCOMPARE(ui->saveUserTheme("Outro", "paper", colors), QString{});
            ui->setTheme("Meu");
            flow->saveAllAsUserDefault();

            QVERIFY(!ui->renameUserTheme("Nenhum", "Novo").isEmpty());
            QVERIFY(!ui->renameUserTheme("Meu", "catppuccin").isEmpty());
            QVERIFY(!ui->renameUserTheme("Meu", "Outro").isEmpty());
            QVERIFY(!ui->renameUserTheme("Meu", "  ").isEmpty());
            QCOMPARE(ui->theme(), QString{"Meu"});

            flow->beginOptionsEdit();
            QSignalSpy replaced(ui, &ssa::presentation::UiSettingsViewModel::userThemeReplaced);
            QCOMPARE(ui->renameUserTheme("Meu", " Meu novo "), QString{});
            QCOMPARE(replaced.count(), 1);
            QCOMPARE(ui->theme(), QString{"Meu novo"});
            QVERIFY(ui->userThemes().contains("Meu novo"));
            QVERIFY(!ui->userThemes().contains("Meu"));
            QTRY_COMPARE_WITH_TIMEOUT(preferences->snapshot().theme, std::string{"Meu novo"}, 1000);
            QVERIFY(preferences->snapshot().userThemes.contains("Meu novo"));
            QCOMPARE(preferences->snapshot().userDefaults.at("appearance")->theme,
                     std::string{"Meu novo"});
            flow->discardOptionsEdit();
            QCOMPARE(ui->theme(), QString{"Meu novo"});

            flow->beginOptionsEdit();
            QVERIFY(!ui->deleteUserTheme("Meu").isEmpty());
            QCOMPARE(ui->deleteUserTheme("Meu novo"), QString{});
            QCOMPARE(ui->theme(), QString{"nord"});
            QCOMPARE(ui->userThemes().size(), 1);
            QTRY_COMPARE_WITH_TIMEOUT(preferences->snapshot().userThemes.size(), std::size_t{1},
                                      1000);
            QCOMPARE(preferences->snapshot().theme, std::string{"nord"});
            QCOMPARE(preferences->snapshot().userDefaults.at("appearance")->theme,
                     std::string{"nord"});
            flow->discardOptionsEdit();
            QCOMPARE(ui->theme(), QString{"nord"});
            // A theme of the user that is not on screen goes without moving the screen.
            QCOMPARE(ui->deleteUserTheme("Outro"), QString{});
            QCOMPARE(ui->theme(), QString{"nord"});
            QVERIFY(ui->userThemes().isEmpty());
        }

        // Owner 2026-12-20 (P157 (9)): the height of the bottom band set in Preferencias waits for
        // "Aplicar", as "Filtros" does; "Descartar" puts it back.
        void bottom_pane_height_from_preferences_waits_for_apply() {
            PreferencesFlowFixture fixture;
            auto* ui = fixture.ui;
            auto* flow = fixture.flow;
            const auto& preferences = fixture.preferences;
            QVERIFY(flow != nullptr);
            QCOMPARE(ui->minimumBottomPaneHeight(), ssa::ports::kMinBottomPaneHeight);
            ui->setBottomPaneHeight(300);
            QTRY_COMPARE_WITH_TIMEOUT(preferences->snapshot().bottomPaneHeight, 300, 1000);

            flow->beginOptionsEdit();
            ui->setBottomPaneHeight(450);
            const int savesBefore = preferences->saveCount();
            flow->savePreferences();
            QTRY_VERIFY_WITH_TIMEOUT(preferences->saveCount() > savesBefore, 1000);
            QCOMPARE(preferences->snapshot().bottomPaneHeight, 300);
            flow->discardOptionsEdit();
            QCOMPARE(ui->bottomPaneHeight(), 300);

            flow->beginOptionsEdit();
            ui->setBottomPaneHeight(0);
            flow->applyOptionsEdit();
            QTRY_COMPARE_WITH_TIMEOUT(preferences->snapshot().bottomPaneHeight, 0, 1000);
        }

        // Owner 2026-12-20 (P157 (9)): "Ordenar por" and "Ordem" of Preferencias > Tabela set the
        // sort at once, as a header click does, over every display column by its whole name; an
        // unknown key or the sort already shown changes nothing.
        void browse_sort_is_set_from_preferences() {
            // The two waits of this slot for a query follow the measured speed (MeasuredWait.h);
            // the base is the fixed wait the slot had for its last query.
            constexpr int kQueryBaseMs = 2000;
            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto preferences = std::make_shared<FakePreferences>();
            ssa::presentation::MainViewModel model(service, std::make_shared<FakeCommands>(),
                                                   preferences);
            auto* browse = model.browse();
            const ssa::presentation::SsaColumnDisplayCatalog catalog;
            const auto choices = browse->sortColumnChoices();
            QCOMPARE(choices.size(), static_cast<qsizetype>(catalog.all().size()));
            QStringList keys;
            for (const auto& choice : choices) {
                const auto map = choice.toMap();
                const auto key = map.value("key").toString();
                QCOMPARE(map.value("label").toString(),
                         QString::fromStdString(catalog.wholeLabel(key.toStdString())));
                keys << key;
            }
            QVERIFY(keys.contains("numero_ssa"));
            QVERIFY(!keys.contains("valores_originais"));

            QSignalSpy sortChanged(browse, &ssa::presentation::BrowseViewModel::sortChanged);
            browse->setSort("situacao", true);
            QCOMPARE(sortChanged.count(), 1);
            QCOMPARE(browse->sortColumnKey(), QString{"situacao"});
            QVERIFY(browse->sortAscending());
            browse->setSort("situacao", true);
            browse->setSort("nao_existe", false);
            QCOMPARE(sortChanged.count(), 1);
            QCOMPARE(browse->sortColumnKey(), QString{"situacao"});
            // Each query runs on a thread of its own and the fake records the requests as they
            // arrive. Without this wait the ascending query could reach the fake after the
            // descending one, and the last request the fake holds stayed the older one (Release
            // package run of 2026-12-25 on a loaded machine; 3 of 24 runs with 8 copies at once).
            QTRY_COMPARE_WITH_TIMEOUT(repository->requests().size(), std::size_t{1},
                                      ssa::tests::measuredWaitMs(kQueryBaseMs));
            browse->setSort("situacao", false);
            QCOMPARE(sortChanged.count(), 2);
            QVERIFY(!browse->sortAscending());
            QTRY_VERIFY_WITH_TIMEOUT(!repository->requests().empty() &&
                                         repository->requests().back().sort.columnKey ==
                                             "situacao" &&
                                         !repository->requests().back().sort.ascending,
                                     ssa::tests::measuredWaitMs(kQueryBaseMs));
            QTRY_COMPARE_WITH_TIMEOUT(preferences->snapshot().sortColumnKey,
                                      std::string{"situacao"}, 1000);
            QVERIFY(!preferences->snapshot().sortAscending);
        }

        // Owner 2026-12-08 (questionnaire 15): a check box per field shows or hides it. Assumed
        // reading: a hidden field leaves the rows and "copiar tudo" and comes back at its place;
        // the order of the fields is never touched.
        void details_fields_drop_the_hidden_fields_and_give_them_back_in_place() {
            using ssa::presentation::DetailsFieldsModel;
            ssa::presentation::DetailsViewModel details;
            auto* fields = details.fields();
            // anomalia has no default position: the box applies to a field outside the order too.
            details.setRecord(ssa::domain::SsaRecord{{{"numero_ssa", "202500003"},
                                                      {"situacao", "APV"},
                                                      {"solicitante", "CARLOS ORTIZ"},
                                                      {"anomalia", "A1"}}});
            const QStringList allRows{"numero_ssa", "situacao", "solicitante", "anomalia"};
            QCOMPARE(fields->keys(), allRows);
            const auto order = fields->fieldOrder();
            QSignalSpy hiddenChanged(fields, &DetailsFieldsModel::hiddenFieldsChanged);
            QSignalSpy labelsChanged(fields, &DetailsFieldsModel::labelsChanged);

            const QStringList hidden{"situacao", "anomalia"};
            fields->setHiddenFields(hidden);
            const QStringList shownRows{"numero_ssa", "solicitante"};
            const QStringList shownLabels{"No SSA", "Solicitante"};
            QCOMPARE(fields->keys(), shownRows);
            QCOMPARE(fields->labels(), shownLabels);
            QVERIFY(!fields->allText().contains(QString::fromUtf8("Situa\xC3\xA7\xC3\xA3o")));
            QCOMPARE(fields->fieldOrder(), order);
            QCOMPARE(hiddenChanged.count(), 1);
            QCOMPARE(labelsChanged.count(), 1);
            // The same list again changes nothing.
            fields->setHiddenFields(hidden);
            QCOMPARE(hiddenChanged.count(), 1);

            // The next record keeps the cut; showing the field again gives its place back.
            details.setRecord(ssa::domain::SsaRecord{
                {{"situacao", "APG"}, {"numero_ssa", "202500004"}, {"solicitante", "ANA"}}});
            QCOMPARE(fields->keys(), shownRows);
            fields->setHiddenFields({});
            const QStringList backRows{"numero_ssa", "situacao", "solicitante"};
            QCOMPARE(fields->keys(), backRows);

            // The compact grid sizes its label column from every label a record can show, so
            // the column keeps its width from one record to the next; the row id is never shown.
            const auto every = DetailsFieldsModel::allLabels();
            QCOMPARE(every.size(),
                     static_cast<qsizetype>(ssa::domain::ColumnCatalog::all().size()) - 1);
            // Owner 2026-12-17 (P186): the whole name; was "Resp. Programacao".
            QVERIFY(
                every.contains(QString::fromUtf8("Respons\xC3\xA1vel Programa\xC3\xA7\xC3\xA3o")));
            QVERIFY(every.contains(QStringLiteral("Derivada da SSA")));
            QVERIFY(!every.contains(QStringLiteral("ID")));
        }

        // Owner 2026-12-08 (questionnaire 11 and 15): the columns of the compact fields and the
        // hidden fields of each list are saved and restored; each list keeps its own marks.
        // Assumed reading: "Restaurar padrao" of a list shows its fields again.
        void details_compact_columns_and_hidden_fields_are_saved_and_restored() {
            auto service =
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
            auto commands = std::make_shared<FakeCommands>();
            auto preferences = std::make_shared<FakePreferences>();
            const QStringList hidden{"numero_ssa", "situacao"};
            const QStringList compactHidden{"anomalia"};
            const std::vector<std::string> savedHidden{"numero_ssa", "situacao"};
            const std::vector<std::string> savedCompactHidden{"anomalia"};
            {
                ssa::presentation::MainViewModel model(service, commands, preferences);
                auto* ui = model.ui();
                QSignalSpy hiddenChanged(
                    ui, &ssa::presentation::UiSettingsViewModel::detailsHiddenFieldsChanged);
                QSignalSpy compactHiddenChanged(
                    ui, &ssa::presentation::UiSettingsViewModel::detailsCompactHiddenFieldsChanged);
                QCOMPARE(ui->detailsCompactColumns(), 0);
                QVERIFY(ui->detailsHiddenFields().isEmpty());
                QVERIFY(ui->detailsCompactHiddenFields().isEmpty());

                // Unknown fields, the row id, columns other than 2 or 3 and changes that change
                // nothing save nothing.
                ui->setDetailsFieldShown("removed_field", false);
                ui->setDetailsFieldShown("id", false);
                ui->setDetailsFieldShown("situacao", true);
                ui->showAllDetailsFields();
                ui->setDetailsCompactColumns(4);
                ui->setDetailsCompactColumns(1);
                QCOMPARE(hiddenChanged.count(), 0);
                QCOMPARE(ui->detailsCompactColumns(), 0);
                QTest::qWait(400);
                QCOMPARE(preferences->saveCount(), 0);

                // Catalog order (numero_ssa first), not click order; the order of the fields
                // does not change.
                ui->setDetailsFieldShown("situacao", false);
                ui->setDetailsFieldShown("numero_ssa", false);
                ui->setDetailsCompactFieldShown("anomalia", false);
                ui->setDetailsCompactColumns(3);
                QCOMPARE(ui->detailsHiddenFields(), hidden);
                QCOMPARE(ui->detailsCompactHiddenFields(), compactHidden);
                QCOMPARE(hiddenChanged.count(), 2);
                QCOMPARE(compactHiddenChanged.count(), 1);
                QCOMPARE(ui->detailsCompactColumns(), 3);
                QCOMPARE(ui->detailsFieldOrder()->order(),
                         ssa::domain::ColumnCatalog::defaultDetailsFieldKeys());
                QTRY_COMPARE_WITH_TIMEOUT(preferences->snapshot().detailsCompactColumns, 3, 1000);
                QCOMPARE(preferences->snapshot().detailsHiddenFields, savedHidden);
                QCOMPARE(preferences->snapshot().detailsCompactHiddenFields, savedCompactHidden);
            }

            ssa::presentation::MainViewModel restored(service, commands, preferences);
            auto* ui = restored.ui();
            QCOMPARE(ui->property("detailsCompactColumns").toInt(), 3);
            QCOMPARE(ui->property("detailsHiddenFields").toStringList(), hidden);
            QCOMPARE(ui->property("detailsCompactHiddenFields").toStringList(), compactHidden);

            // The reset of a list shows its fields again and leaves the other list alone.
            ui->resetDetailsFieldOrder();
            QVERIFY(ui->detailsHiddenFields().isEmpty());
            QCOMPARE(ui->detailsCompactHiddenFields(), compactHidden);
            QTRY_VERIFY_WITH_TIMEOUT(preferences->snapshot().detailsHiddenFields.empty(), 1000);
            QCOMPARE(preferences->snapshot().detailsCompactHiddenFields, savedCompactHidden);
            ui->resetDetailsCompactFieldOrder();
            QVERIFY(ui->detailsCompactHiddenFields().isEmpty());
            QTRY_VERIFY_WITH_TIMEOUT(preferences->snapshot().detailsCompactHiddenFields.empty(),
                                     1000);
            QCOMPARE(preferences->snapshot().detailsCompactColumns, 3);
        }

        // Owner 2026-12-08 (questionnaire 11 and 15): the columns of the compact fields and the
        // hidden fields. Design choice 2026-12-08, not asked to the owner: they live in the
        // details section, so "Descartar" of Preferencias gives them back and "Aplicar" keeps
        // them.
        void options_edit_discard_gives_back_the_compact_columns_and_the_hidden_fields() {
            auto service =
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
            ssa::ports::UserPreferencesSnapshot initial;
            initial.detailsCompactColumns = 3;
            initial.detailsHiddenFields = {"situacao"};
            auto preferences = std::make_shared<OptionsFilePreferences>(initial);
            ssa::presentation::MainViewModel model(service, std::make_shared<FakeCommands>(),
                                                   preferences);
            auto* flow = qobject_cast<ssa::presentation::MainPreferenceFlowCoordinator*>(
                model.preferenceFlow());
            QVERIFY(flow != nullptr);
            auto* ui = model.ui();
            const QStringList hidden{"situacao"};
            const QStringList compactHidden{"anomalia"};
            QCOMPARE(ui->detailsCompactColumns(), 3);
            QCOMPARE(ui->detailsHiddenFields(), hidden);

            flow->beginOptionsEdit();
            ui->setDetailsCompactColumns(2);
            ui->showAllDetailsFields();
            ui->setDetailsCompactFieldShown("anomalia", false);
            flow->discardOptionsEdit();
            QCOMPARE(ui->detailsCompactColumns(), 3);
            QCOMPARE(ui->detailsHiddenFields(), hidden);
            QVERIFY(ui->detailsCompactHiddenFields().isEmpty());

            flow->beginOptionsEdit();
            ui->setDetailsCompactColumns(2);
            ui->setDetailsCompactFieldShown("anomalia", false);
            flow->applyOptionsEdit();
            flow->discardOptionsEdit();
            QCOMPARE(ui->detailsCompactColumns(), 2);
            QCOMPARE(ui->detailsCompactHiddenFields(), compactHidden);
            QCOMPARE(ui->detailsHiddenFields(), hidden);
            QTRY_COMPARE_WITH_TIMEOUT(preferences->snapshot().detailsCompactColumns, 2, 1000);
        }
    };

} // namespace

QTEST_GUILESS_MAIN(PresentationSmokeTest)

#include "PresentationSmokeTest.moc"
