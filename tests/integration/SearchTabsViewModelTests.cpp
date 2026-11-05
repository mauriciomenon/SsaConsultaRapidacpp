#include "../smoke/PresentationSmokeFakes.h"

#include "application/SsaWorkflowService.h"
#include "presentation/FilterPanelAdvancedViewModel.h"
#include "presentation/MainViewModel.h"
#include "presentation/SearchTabsViewModel.h"
#include "query/SsaQueryService.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTest>
#include <QThreadPool>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <semaphore>
#include <thread>

namespace {
    using namespace ssa::tests::presentation_smoke;

    struct QueryGate final {
        std::mutex mutex;
        std::condition_variable ready;
        std::vector<std::string> started;
        bool released{false};

        void release() {
            const std::scoped_lock lock(mutex);
            released = true;
            ready.notify_all();
        }
        bool hasStarted(const std::string& text) {
            const std::scoped_lock lock(mutex);
            return std::ranges::find(started, text) != started.end();
        }
    };

    class GatedBrowse final : public ssa::ports::ISsaBrowsePort {
      public:
        GatedBrowse(std::shared_ptr<ssa::ports::ISsaRepository> repository,
                    std::shared_ptr<QueryGate> gate)
            : query_(std::move(repository)), gate_(std::move(gate)) {}

        ssa::domain::SsaPageResult page(const ssa::domain::SsaPageRequest& request,
                                        std::stop_token token) const override {
            if (!request.searchText.empty()) {
                std::unique_lock lock(gate_->mutex);
                gate_->started.push_back(request.searchText);
                gate_->ready.notify_all();
                // Ignore cancellation until released to prove a newer request starts immediately.
                gate_->ready.wait(lock, [this] { return gate_->released; });
            }
            return query_.page(request, token);
        }
        std::size_t count(const ssa::domain::SsaPageRequest& request,
                          std::stop_token token) const override {
            return query_.count(request, token);
        }
        std::optional<ssa::domain::SsaRecord> details(const ssa::domain::SsaNumber& number,
                                                      std::stop_token token) const override {
            return query_.details(number, token);
        }
        std::vector<ssa::domain::SsaDerivadaEntry>
        derivadasDiretas(const ssa::domain::SsaNumber& number,
                         std::stop_token token) const override {
            return query_.derivadasDiretas(number, token);
        }
        std::vector<std::string> distinctValues(const ssa::domain::DistinctValuesRequest& request,
                                                std::stop_token token) const override {
            return query_.distinctValues(request, token);
        }
        std::size_t maxValueLength(std::string_view column, std::stop_token token) const override {
            return query_.maxValueLength(column, token);
        }
        ssa::ports::SsaReadResult readAll(const ssa::domain::SsaPageRequest& request,
                                          ssa::ports::SsaRecordConsumer consume,
                                          std::stop_token token) const override {
            return query_.readAll(request, std::move(consume), token);
        }

      private:
        ssa::query::SsaQueryService query_;
        std::shared_ptr<QueryGate> gate_;
    };

    class CapturingSnapshot final : public ssa::ports::IFrozenSearchPort {
      public:
        ssa::ports::FrozenSearchSnapshot capture(const ssa::domain::SsaPageRequest& request,
                                                 std::stop_token = {}) const override {
            const std::scoped_lock lock(mutex);
            requests.push_back(request);
            auto repository =
                std::make_shared<FakeRepository>(FakeRepositoryConfig{delay, rows, rows});
            repositories.push_back(repository);
            std::shared_ptr<ssa::ports::ISsaBrowsePort> browse =
                gate ? std::static_pointer_cast<ssa::ports::ISsaBrowsePort>(
                           std::make_shared<GatedBrowse>(repository, gate))
                     : std::make_shared<ssa::query::SsaQueryService>(repository);
            lastBrowse = browse;
            return {std::move(browse),
                    reportedRows.value_or(rows),
                    0,
                    std::chrono::system_clock::now(),
                    {},
                    {},
                    detailsPort};
        }
        // Buffer size the tab sees, without materializing that many fake rows.
        std::optional<std::size_t> reportedRows;
        mutable std::mutex mutex;
        mutable std::vector<ssa::domain::SsaPageRequest> requests;
        mutable std::vector<std::shared_ptr<FakeRepository>> repositories;
        std::chrono::milliseconds delay{0};
        std::size_t rows{1};
        std::shared_ptr<QueryGate> gate;
        std::shared_ptr<ssa::ports::ISsaBrowsePort> detailsPort;
        mutable std::weak_ptr<ssa::ports::ISsaBrowsePort> lastBrowse;
    };

    // Capture whose worker is held until released.
    class HeldCapture final : public ssa::ports::IFrozenSearchPort {
      public:
        ssa::ports::FrozenSearchSnapshot capture(const ssa::domain::SsaPageRequest& request,
                                                 std::stop_token token) const override {
            {
                std::unique_lock lock(gate->mutex);
                gate->started.push_back("capture");
                gate->ready.notify_all();
                gate->ready.wait(lock, [this] { return gate->released; });
            }
            return inner.capture(request, token);
        }
        std::shared_ptr<QueryGate> gate = std::make_shared<QueryGate>();
        CapturingSnapshot inner;
    };

    class CountingSam final : public ssa::ports::ISamRefreshPort {
      public:
        ssa::ports::SamFetchResult fetch(const ssa::ports::SamRefreshRequest&,
                                         std::stop_token = {}) override {
            ++calls;
            return {};
        }
        bool discardArtifacts() override {
            return true;
        }
        std::atomic_int calls{0};
    };

    struct Fixture final {
        std::shared_ptr<FakeRepository> repository = std::make_shared<FakeRepository>();
        std::shared_ptr<ssa::query::SsaQueryService> service =
            std::make_shared<ssa::query::SsaQueryService>(repository);
        std::shared_ptr<CapturingSnapshot> snapshots = std::make_shared<CapturingSnapshot>();
        ssa::presentation::BrowseViewModel live{service};
        ssa::presentation::ColumnSettingsModel columns;
        ssa::presentation::MainColumnFlowCoordinator columnFlow{live, columns, {}, {}};
        ssa::presentation::SearchTabsViewModel tabs{live, columns, columnFlow, snapshots};
    };
} // namespace

class SearchTabsViewModelTests final : public QObject {
    Q_OBJECT

  private slots:
    void application_shutdown_waits_for_an_orphaned_query() {
        auto gate = std::make_shared<QueryGate>();
        const auto releaseQueries = qScopeGuard([gate] { gate->release(); });
        std::binary_semaphore shutdownStarted{0};
        std::binary_semaphore observerReached{0};
        std::binary_semaphore helperReady{0};
        QObject observer;
        connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, &observer,
                [&] { shutdownStarted.release(); });
        auto port = std::make_shared<GatedBrowse>(std::make_shared<FakeRepository>(), gate);
        const std::weak_ptr<ssa::ports::ISsaBrowsePort> workerPort = port;
        auto browse = std::make_unique<ssa::presentation::BrowseViewModel>(port);
        port.reset();
        browse->search()->setText("orphaned");
        browse->load();
        QTRY_VERIFY(gate->hasStarted("orphaned"));
        browse.reset();
        QVERIFY(!workerPort.expired());
        bool workerAliveAtShutdownEnd = true;
        connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, &observer, [&] {
            workerAliveAtShutdownEnd = !workerPort.expired();
            observerReached.release();
        });
        std::atomic_bool receivedShutdown{false};
        std::jthread releaseWorker([&] {
            helperReady.release();
            if (shutdownStarted.try_acquire_for(std::chrono::seconds{2})) {
                receivedShutdown = true;
                // A waiting shutdown cannot reach its final observer until this worker exits.
                static_cast<void>(observerReached.try_acquire_for(std::chrono::seconds{1}));
            }
            gate->release();
        });
        helperReady.acquire();
        const bool invoked = QMetaObject::invokeMethod(QCoreApplication::instance(), "aboutToQuit",
                                                       Qt::DirectConnection);
        releaseWorker.join();
        QVERIFY(invoked);
        QVERIFY(receivedShutdown);
        QVERIFY(!workerAliveAtShutdownEnd);
    }

    void latest_request_starts_with_two_global_workers() {
        auto* pool = QThreadPool::globalInstance();
        pool->waitForDone();
        const auto originalLimit = pool->maxThreadCount();
        const auto restorePool = qScopeGuard([pool, originalLimit] {
            pool->waitForDone();
            pool->setMaxThreadCount(originalLimit);
        });
        pool->setMaxThreadCount(2);
        tabs_run_independently_and_latest_request_wins();
    }

    void freeze_requires_a_successfully_published_result() {
        Fixture fixture;
        QVERIFY(!fixture.tabs.canFreeze());
        fixture.tabs.freeze();
        QCOMPARE(fixture.tabs.entries().size(), 1);
        fixture.repository->failNextPage();
        fixture.live.load();
        QTRY_VERIFY(!fixture.live.status()->error().isEmpty());
        QVERIFY(!fixture.tabs.canFreeze());
    }

    void freeze_captures_published_state_not_drafts() {
        Fixture fixture;
        ssa::ports::UserPreferencesSnapshot applied;
        applied.filters.quickSector.clear();
        applied.filters.searchText = "published";
        applied.filters.columnFilters = {{"situacao", "=APV"}};
        applied.visibleColumns = {"numero_ssa", "situacao"};
        applied.sortColumnKey = "situacao";
        applied.sortAscending = true;
        fixture.live.applyPreferences(applied);
        fixture.live.load();
        QTRY_VERIFY(fixture.tabs.canFreeze());
        const auto published = fixture.live.displayedRequest();
        fixture.live.search()->setText("draft");
        fixture.live.filters()->setColumnFilters({{"situacao", "=STE"}});
        fixture.tabs.freeze();
        QTRY_COMPARE(fixture.tabs.entries().size(), 2);
        auto* frozen = fixture.tabs.activeBrowse();
        QTRY_VERIFY(frozen->publishedState().has_value());
        QCOMPARE(frozen->displayedRequest(), published);
        QCOMPARE(frozen->search()->text(), QStringLiteral("published"));
        QCOMPARE(frozen->filters()->columnFilters(), applied.filters.columnFilters);
        QCOMPARE(frozen->visibleColumns(), applied.visibleColumns);
        QCOMPARE(frozen->sortColumnKey(), QStringLiteral("situacao"));
        QVERIFY(frozen->sortAscending());
        QCOMPARE(fixture.live.search()->text(), QStringLiteral("draft"));
        const std::scoped_lock lock(fixture.snapshots->mutex);
        QCOMPARE(fixture.snapshots->requests.front(), published);
    }

    void large_buffer_warns_next_to_the_page_status() {
        for (const auto rows : {ssa::presentation::kLargeFrozenSearchRowCount - 1,
                                ssa::presentation::kLargeFrozenSearchRowCount}) {
            Fixture fixture;
            fixture.snapshots->reportedRows = rows;
            fixture.live.load();
            QTRY_VERIFY(fixture.tabs.canFreeze());
            fixture.tabs.freeze();
            QTRY_VERIFY(fixture.tabs.frozenActive());
            auto* status = fixture.tabs.activeBrowse()->status();
            QTRY_VERIFY(!status->loading() && !status->message().isEmpty());
            const bool large = rows >= ssa::presentation::kLargeFrozenSearchRowCount;
            QTRY_COMPARE(status->message().endsWith(ssa::presentation::kLargeFrozenSearchWarning),
                         large);
            QVERIFY2(status->message().startsWith(QStringLiteral("Consulta concluida")) ||
                         status->message().startsWith(QStringLiteral("Pagina ")),
                     qPrintable(status->message()));
        }
    }

    void empty_published_result_still_freezes() {
        auto repository = std::make_shared<FakeRepository>(FakeRepositoryConfig{{}, 0, 0});
        auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
        auto snapshots = std::make_shared<CapturingSnapshot>();
        snapshots->rows = 0;
        ssa::presentation::BrowseViewModel live(service);
        ssa::presentation::ColumnSettingsModel columns;
        ssa::presentation::MainColumnFlowCoordinator flow(live, columns, {}, {});
        ssa::presentation::SearchTabsViewModel tabs(live, columns, flow, snapshots);
        live.load();
        QTRY_VERIFY(tabs.canFreeze());
        tabs.freeze();
        QTRY_VERIFY(tabs.frozenActive());
        QTRY_VERIFY(tabs.activeBrowse()->publishedState().has_value());
        QCOMPARE(tabs.activeBrowse()->totalRows(), 0);
        QCOMPARE(tabs.activeBrowse()->tableModel()->rowCount(), 0);
    }

    void rejected_duplicate_request_preserves_the_accepted_state() {
        auto gate = std::make_shared<QueryGate>();
        const auto releaseQueries = qScopeGuard([gate] { gate->release(); });
        auto port = std::make_shared<GatedBrowse>(std::make_shared<FakeRepository>(), gate);
        ssa::presentation::BrowseViewModel browse(port);
        auto* advanced = qobject_cast<ssa::presentation::FilterPanelAdvancedViewModel*>(
            browse.filters()->advanced());
        auto* week =
            qobject_cast<ssa::presentation::AdvancedWeekFilterViewModel*>(advanced->week());
        week->setWeekFilter("1");
        browse.search()->setText("held");
        browse.load();
        QTRY_VERIFY(gate->hasStarted("held"));
        week->setWeekFilter("01");
        browse.load();
        gate->release();
        QTRY_VERIFY(browse.publishedState().has_value());
        QCOMPARE(browse.publishedState()->filters.advancedWeek, std::string{"1"});
        QCOMPARE(week->weekFilter(), QStringLiteral("01"));
    }

    void tabs_run_independently_and_latest_request_wins() {
        Fixture fixture;
        auto gate = std::make_shared<QueryGate>();
        fixture.snapshots->gate = gate;
        const auto releaseQueries = qScopeGuard([gate] { gate->release(); });
        fixture.live.load();
        QTRY_VERIFY(fixture.tabs.canFreeze());
        fixture.tabs.freeze();
        QTRY_COMPARE(fixture.tabs.entries().size(), 2);
        auto* first = fixture.tabs.activeBrowse();
        QTRY_VERIFY(first->publishedState().has_value());
        fixture.tabs.select(0);
        fixture.tabs.freeze();
        QTRY_COMPARE(fixture.tabs.entries().size(), 3);
        auto* second = fixture.tabs.activeBrowse();
        QTRY_VERIFY(second->publishedState().has_value());
        QSignalSpy entriesSpy(&fixture.tabs,
                              &ssa::presentation::SearchTabsViewModel::entriesChanged);
        QSignalSpy publishedPages(first, &ssa::presentation::BrowseViewModel::pageChanged);
        first->search()->setText("first-old");
        first->apply();
        QTRY_VERIFY(gate->hasStarted("first-old"));
        second->search()->setText("second");
        second->apply();
        QTRY_VERIFY(gate->hasStarted("second"));
        first->search()->setText("first-new");
        first->apply();
        QTRY_VERIFY(gate->hasStarted("first-new"));
        QVERIFY(first->status()->loading());
        QVERIFY(second->status()->loading());
        gate->release();
        QTRY_COMPARE(first->displayedRequest().searchText, std::string{"first-new"});
        QTRY_COMPARE(second->displayedRequest().searchText, std::string{"second"});
        QTRY_VERIFY(!first->backgroundWorkRunning());
        QCOMPARE(publishedPages.count(), 1);
        QCOMPARE(first->displayedRequest().searchText, std::string{"first-new"});
        QCOMPARE(fixture.live.displayedRequest().searchText, std::string{});
        QCOMPARE(second->search()->text(), QStringLiteral("second"));
        auto* firstFlow = static_cast<ssa::presentation::MainColumnFlowCoordinator*>(
            fixture.tabs.activeColumnFlow());
        QVERIFY(firstFlow->setColumnWidthAndApply("numero_ssa", 180));
        QVERIFY(first->columnWidths() != second->columnWidths());
        fixture.tabs.select(1);
        QCOMPARE(fixture.tabs.activeBrowse(), first);
        QCOMPARE(entriesSpy.count(), 0);
        fixture.tabs.close(1);
        QCOMPARE(entriesSpy.count(), 1);
        QCOMPARE(fixture.tabs.activeBrowse(), &fixture.live);
        QCOMPARE(fixture.tabs.activeIndex(), 0);
        QCOMPARE(fixture.tabs.entries().size(), 2);
    }

    void frozen_edits_never_call_workflows_or_preferences() {
        auto repository = std::make_shared<FakeRepository>();
        auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
        auto commands = std::make_shared<FakeCommands>();
        auto preferences = std::make_shared<FakePreferences>();
        auto imports = std::make_shared<CapturingImportPort>();
        auto maintenance = std::make_shared<CapturingMaintenancePort>();
        auto sam = std::make_shared<CountingSam>();
        auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(
            imports, nullptr, maintenance, nullptr, sam);
        auto snapshots = std::make_shared<CapturingSnapshot>();
        ssa::presentation::MainViewModel model(service, commands, preferences, nullptr, workflows,
                                               nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
                                               {}, true, snapshots);
        model.browse()->load();
        QTRY_VERIFY(model.tabs()->canFreeze());
        model.tabs()->freeze();
        QTRY_VERIFY(model.tabs()->frozenActive());
        auto* frozen = model.tabs()->activeBrowse();
        frozen->search()->setText("local only");
        frozen->apply();
        frozen->sortByColumn(0);
        frozen->setPageSize(20);
        auto* flow = static_cast<ssa::presentation::MainColumnFlowCoordinator*>(
            model.tabs()->activeColumnFlow());
        QVERIFY(flow->setColumnWidthAndApply("numero_ssa", 180));
        QTRY_VERIFY(!frozen->backgroundWorkRunning());
        // Observe beyond the real 500 ms preference debounce.
        QTest::qWait(600);
        QCOMPARE(preferences->saveCount(), 0);
        QVERIFY(imports->importRequests().empty());
        QCOMPARE(maintenance->vacuumAnalyzeCalls(), 0U);
        QCOMPARE(sam->calls.load(), 0);
        QVERIFY(commands->commands().empty());
    }

    void database_switch_and_setup_discard_tabs() {
        auto service =
            std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
        auto snapshots = std::make_shared<CapturingSnapshot>();
        ssa::presentation::MainViewModel model(service, std::make_shared<FakeCommands>(), nullptr,
                                               nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
                                               nullptr, nullptr, {}, true, snapshots);
        model.browse()->load();
        QTRY_VERIFY(model.tabs()->canFreeze());
        model.tabs()->freeze();
        QTRY_VERIFY(model.tabs()->frozenActive());
        emit model.databaseSwitch()->replacementStarted();
        QCOMPARE(model.tabs()->entries().size(), 1);
        QCOMPARE(model.tabs()->activeBrowse(), model.browse());
        model.tabs()->freeze();
        QTRY_VERIFY(model.tabs()->frozenActive());
        emit model.dataSetup()->replacementStarted();
        QCOMPARE(model.tabs()->entries().size(), 1);
        QCOMPARE(model.tabs()->activeIndex(), 0);
    }

    void close_all_returns_while_a_capture_is_still_running() {
        // P49: shutdown must not freeze the GUI waiting for a slow capture.
        auto held = std::make_shared<HeldCapture>();
        auto service =
            std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
        ssa::presentation::BrowseViewModel live{service};
        ssa::presentation::ColumnSettingsModel columns;
        ssa::presentation::MainColumnFlowCoordinator columnFlow{live, columns, {}, {}};
        ssa::presentation::SearchTabsViewModel tabs{live, columns, columnFlow, held};
        // Declared after tabs, so a failed check releases the worker before tabs waits for it.
        const auto releaseCapture = qScopeGuard([held] { held->gate->release(); });
        live.load();
        QTRY_VERIFY(tabs.canFreeze());
        tabs.freeze();
        QTRY_VERIFY(held->gate->hasStarted("capture"));

        QElapsedTimer elapsed;
        elapsed.start();
        tabs.closeAll();
        QVERIFY(elapsed.elapsed() < 100);
        QVERIFY(tabs.capturing());

        held->gate->release();
        QTRY_VERIFY(!tabs.capturing());
        QCOMPARE(tabs.entries().size(), 1);
        QCOMPARE(tabs.activeIndex(), 0);
    }

    void more_than_three_frozen_tabs_are_supported() {
        Fixture fixture;
        fixture.live.load();
        QTRY_VERIFY(fixture.tabs.canFreeze());
        for (int count = 1; count <= 5; ++count) {
            fixture.tabs.select(0);
            fixture.tabs.freeze();
            QTRY_COMPARE(fixture.tabs.entries().size(), count + 1);
            QCOMPARE(fixture.tabs.entries().back().toMap().value("title").toString(),
                     QStringLiteral("Pesquisa %1").arg(count));
        }
        fixture.tabs.clear();
        QCOMPARE(fixture.tabs.entries().size(), 1);
    }

    void cancel_on_frozen_tab_does_not_cancel_live_search() {
        auto gate = std::make_shared<QueryGate>();
        const auto releaseQueries = qScopeGuard([gate] { gate->release(); });
        auto service = std::make_shared<GatedBrowse>(std::make_shared<FakeRepository>(), gate);
        auto snapshots = std::make_shared<CapturingSnapshot>();
        snapshots->gate = gate;
        ssa::presentation::MainViewModel model(service, std::make_shared<FakeCommands>(), nullptr,
                                               nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
                                               nullptr, nullptr, {}, true, snapshots);
        model.browse()->load();
        QTRY_VERIFY(model.tabs()->canFreeze());
        model.tabs()->freeze();
        QTRY_VERIFY(model.tabs()->frozenActive());
        auto* frozen = model.tabs()->activeBrowse();
        QTRY_VERIFY(frozen->publishedState().has_value());
        model.browse()->search()->setText("live-blocked");
        model.browse()->apply();
        frozen->search()->setText("frozen-blocked");
        frozen->apply();
        QTRY_VERIFY(gate->hasStarted("live-blocked"));
        QTRY_VERIFY(gate->hasStarted("frozen-blocked"));
        QVERIFY(model.canCancelActivity());
        model.requestCancelAll();
        QVERIFY(model.cancelingActivity());
        gate->release();
        QTRY_VERIFY(!frozen->status()->loading());
        QTRY_COMPARE(model.browse()->displayedRequest().searchText, std::string{"live-blocked"});
        QCOMPARE(frozen->displayedRequest().searchText, std::string{});
    }

    void detached_details_survive_close_without_retaining_the_frozen_buffer() {
        Fixture fixture;
        fixture.snapshots->detailsPort =
            std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
        const std::weak_ptr<ssa::ports::ISsaBrowsePort> liveDetails =
            fixture.snapshots->detailsPort;
        fixture.live.load();
        QTRY_VERIFY(fixture.tabs.canFreeze());
        fixture.tabs.freeze();
        QTRY_VERIFY(fixture.tabs.frozenActive());
        QTRY_VERIFY(!fixture.tabs.activeBrowse()->backgroundWorkRunning());
        QObject detailsOwner;
        auto* details = fixture.tabs.activeBrowse()->createDetailsWindowModel({}, &detailsOwner);
        std::weak_ptr<ssa::ports::ISsaBrowsePort> frozenBuffer;
        {
            const std::scoped_lock lock(fixture.snapshots->mutex);
            frozenBuffer = fixture.snapshots->lastBrowse;
            fixture.snapshots->detailsPort.reset();
        }
        fixture.tabs.close(1);
        QTRY_VERIFY(frozenBuffer.expired());
        QVERIFY(!liveDetails.expired());
        details->requestLoadBySsaNumber("202500001");
        QTRY_VERIFY(!details->hasActiveOperations());
        delete details;
        QTRY_VERIFY(liveDetails.expired());
    }
};

QTEST_GUILESS_MAIN(SearchTabsViewModelTests)
#include "SearchTabsViewModelTests.moc"
