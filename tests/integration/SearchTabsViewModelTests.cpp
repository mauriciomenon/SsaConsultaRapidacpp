// QtTest integration tests of the search tabs view model: latest-wins tabs, freeze, shutdown.
#include "../smoke/PresentationSmokeFakes.h"

#include "application/SsaWorkflowService.h"
#include "ports/OperationError.h"
#include "presentation/ColumnSettingsModel.h"
#include "presentation/DetailsFieldOrderModel.h"
#include "presentation/FilterPanelAdvancedViewModel.h"
#include "presentation/MainViewModel.h"
#include "presentation/SearchTabsViewModel.h"
#include "presentation/SsaColumnDisplayCatalog.h"
#include "presentation/SsaTableColumnManager.h"
#include "query/SsaQueryService.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QStringList>
#include <QTest>
#include <QThread>
#include <QThreadPool>
#include <QUrl>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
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

    // Details of any SSA, held until the gate opens; ignores cancellation like GatedBrowse.
    class GatedDetails final : public ssa::ports::ISsaBrowsePort {
      public:
        explicit GatedDetails(std::shared_ptr<QueryGate> gate)
            : query_(std::make_shared<FakeRepository>()), gate_(std::move(gate)) {}

        ssa::domain::SsaPageResult page(const ssa::domain::SsaPageRequest& request,
                                        std::stop_token token) const override {
            return query_.page(request, token);
        }
        std::size_t count(const ssa::domain::SsaPageRequest& request,
                          std::stop_token token) const override {
            return query_.count(request, token);
        }
        std::optional<ssa::domain::SsaRecord> details(const ssa::domain::SsaNumber& number,
                                                      std::stop_token) const override {
            std::unique_lock lock(gate_->mutex);
            gate_->started.push_back("details");
            gate_->ready.notify_all();
            gate_->ready.wait(lock, [this] { return gate_->released; });
            return ssa::domain::SsaRecord{{{"numero_ssa", number.value()}}};
        }
        std::vector<ssa::domain::SsaDerivadaEntry>
        derivadasDiretas(const ssa::domain::SsaNumber&, std::stop_token) const override {
            return {};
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
            ssa::ports::FrozenSearchSnapshot snapshot{
                std::move(browse), rows, 0, std::chrono::system_clock::now(), {}, {}, detailsPort};
            snapshot.exportPort = exportPort;
            if (files) {
                snapshot.files = files();
            }
            if (folderFails) {
                throw ssa::ports::OperationError("Falha ao preparar pesquisa em aba",
                                                 "test work root unavailable");
            }
            return snapshot;
        }
        // Stands for the snapshot file handle of the SQLite port.
        std::function<std::shared_ptr<const void>()> files;
        bool folderFails{false};
        mutable std::mutex mutex;
        mutable std::vector<ssa::domain::SsaPageRequest> requests;
        mutable std::vector<std::shared_ptr<FakeRepository>> repositories;
        std::chrono::milliseconds delay{0};
        std::size_t rows{1};
        std::shared_ptr<QueryGate> gate;
        std::shared_ptr<ssa::ports::ISsaBrowsePort> detailsPort;
        std::shared_ptr<ssa::ports::IExportPort> exportPort;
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

    // Rows a test changes after a capture; filters are ignored, as in FakeRepository.
    class EditableRepository final : public ssa::ports::ISsaRepository {
      public:
        explicit EditableRepository(std::vector<ssa::domain::SsaRecord> rows)
            : rows_(std::move(rows)) {}

        ssa::domain::SsaPageResult page(const ssa::domain::SsaPageRequest& request,
                                        std::stop_token = {}) const override {
            auto rows = currentRows();
            const auto total = rows.size();
            return {std::move(rows), total, request.pageIndex, request.pageSize};
        }
        std::size_t count(const ssa::domain::SsaPageRequest&, std::stop_token = {}) const override {
            return currentRows().size();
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
                                          ssa::ports::SsaRecordConsumer consume,
                                          std::stop_token = {}) const override {
            std::size_t rowCount = 0;
            for (const auto& row : currentRows()) {
                if (auto error = consume(row); error.has_value()) {
                    return {rowCount, *error};
                }
                ++rowCount;
            }
            return {rowCount, {}};
        }
        void setRows(std::vector<ssa::domain::SsaRecord> rows) {
            const std::scoped_lock lock(mutex_);
            rows_ = std::move(rows);
        }

      private:
        [[nodiscard]] std::vector<ssa::domain::SsaRecord> currentRows() const {
            const std::scoped_lock lock(mutex_);
            return rows_;
        }

        mutable std::mutex mutex_;
        std::vector<ssa::domain::SsaRecord> rows_;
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

    // Owner 2026-12-17 (P188): the best fit of the visible columns applies every width at once,
    // each within the column limits, and every "Aplicar" of the column window tells the table.
    void column_flow_applies_many_widths_at_once_and_signals_every_apply() {
        Fixture fixture;
        fixture.live.load();
        QTRY_VERIFY(fixture.tabs.canFreeze());
        auto* flow = static_cast<ssa::presentation::MainColumnFlowCoordinator*>(
            fixture.tabs.activeColumnFlow());
        QVariantMap widths;
        widths.insert(QStringLiteral("numero_ssa"), 10);
        widths.insert(QStringLiteral("not_a_column"), 300);
        QVERIFY(flow->setColumnWidthsAndApply(widths));
        QCOMPARE(fixture.live.columnWidths().at("numero_ssa"), 80);
        QVERIFY(!fixture.live.columnWidths().contains("not_a_column"));
        QVERIFY(!flow->setColumnWidthsAndApply(widths));
        widths.insert(QStringLiteral("numero_ssa"), 100000);
        QVERIFY(flow->setColumnWidthsAndApply(widths));
        QCOMPARE(fixture.live.columnWidths().at("numero_ssa"), 2400);

        QSignalSpy applies(flow,
                           &ssa::presentation::MainColumnFlowCoordinator::columnSettingsApplied);
        flow->applyColumnSettings();
        flow->applyColumnSettings();
        QCOMPARE(applies.count(), 2);
    }

    // Owner 2026-12-17 (P188): the best fit measures the texts the page shows in one column.
    void table_model_gives_the_shown_texts_of_one_column() {
        Fixture fixture;
        // The table has rows only with columns to show.
        fixture.live.applyColumnSettings({"numero_ssa", "situacao"}, {});
        fixture.live.load();
        auto* table = fixture.live.tableModel();
        QTRY_VERIFY(table->rowCount() > 0);
        const auto texts = table->columnTexts(0);
        QCOMPARE(texts.size(), table->rowCount());
        QCOMPARE(texts.front(), table->rowText(0).split(QLatin1Char('\t')).front());
        QCOMPARE(table->columnTexts(-1), QStringList{});
        QCOMPARE(table->columnTexts(table->columnCount()), QStringList{});
    }

    // Owner 2026-11-25 (P74): closing used to always jump back to the live tab.
    void closing_a_tab_keeps_the_active_one_or_moves_to_its_left_neighbor() {
        Fixture fixture;
        fixture.live.load();
        QTRY_VERIFY(fixture.tabs.canFreeze());
        for (int count = 2; count <= 4; ++count) {
            fixture.tabs.select(0);
            fixture.tabs.freeze();
            QTRY_COMPARE(fixture.tabs.entries().size(), count);
        }
        fixture.tabs.select(2);
        auto* second = fixture.tabs.activeBrowse();
        QVERIFY(second != &fixture.live);

        // Another tab to the right closes: the active one stays.
        fixture.tabs.close(3);
        QCOMPARE(fixture.tabs.activeIndex(), 2);
        QCOMPARE(fixture.tabs.activeBrowse(), second);

        // A tab to the left closes: the active one stays, one position to the left.
        fixture.tabs.close(1);
        QCOMPARE(fixture.tabs.activeIndex(), 1);
        QCOMPARE(fixture.tabs.activeBrowse(), second);

        // The active tab closes: its left neighbor, here the live tab, becomes active.
        fixture.tabs.close(1);
        QCOMPARE(fixture.tabs.activeIndex(), 0);
        QCOMPARE(fixture.tabs.activeBrowse(), &fixture.live);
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

    void detached_details_keep_loading_and_stay_tracked_after_their_tab_closes() {
        auto gate = std::make_shared<QueryGate>();
        const auto releaseQueries = qScopeGuard([gate] { gate->release(); });
        Fixture fixture;
        fixture.snapshots->detailsPort = std::make_shared<GatedDetails>(gate);
        fixture.live.load();
        QTRY_VERIFY(fixture.tabs.canFreeze());
        fixture.tabs.freeze();
        QTRY_COMPARE(fixture.tabs.entries().size(), 2);
        QObject window;
        auto* detached = fixture.tabs.activeBrowse()->createDetailsWindowModel(
            QStringLiteral("202600001"), &window);
        QTRY_VERIFY(gate->hasStarted("details"));

        fixture.tabs.close(1);

        // P73(e): the live tab now owns the window's load instead of cancelling it.
        QVERIFY(fixture.live.backgroundWorkRunning());
        gate->release();
        QTRY_COMPARE(detached->selectedSsaNumber(), QStringLiteral("202600001"));
        QTRY_VERIFY(!fixture.live.backgroundWorkRunning());
    }

    void saved_columns_without_the_ssa_number_still_show_it_first() {
        ssa::presentation::ColumnSettingsModel columns;
        columns.applyPreferences({"situacao", "descricao_ssa"}, {});
        const auto keys = columns.visibleKeys();
        QVERIFY(keys.size() == 3);
        QCOMPARE(QString::fromStdString(keys.front()), QStringLiteral("numero_ssa"));
        QCOMPARE(QString::fromStdString(keys.at(1)), QStringLiteral("situacao"));
    }

    // Owner 2026-12-15 (P174): the screen labels carry accents again; the column search finds
    // a label typed without them and with them.
    void column_search_ignores_accents() {
        ssa::presentation::ColumnSettingsModel columns;
        const auto labelsFound = [&columns](const QString& typed) {
            columns.setFilterText(typed);
            QStringList labels;
            for (int row = 0; row < columns.rowCount(); ++row) {
                labels << columns
                              .data(columns.index(row),
                                    ssa::presentation::ColumnSettingsModel::LabelRole)
                              .toString();
            }
            return labels;
        };
        const auto plain = labelsFound(QStringLiteral("descricao ssa"));
        QCOMPARE(plain.size(), 1);
        QCOMPARE(labelsFound(QString::fromUtf8("DESCRI\xC3\x87\xC3\x83O SSA")), plain);
    }

    // Owner 2026-12-16 (P179 (7)): the column and details field lists of Preferencias show the
    // name used on screen and the whole name, never the database column name.
    void column_and_details_field_lists_give_the_whole_name() {
        using ssa::presentation::ColumnSettingsModel;
        using ssa::presentation::DetailsFieldOrderModel;
        const auto roleOf = [](const QAbstractItemModel& model, const int keyRole,
                               const QString& key, const int role) {
            for (int row = 0; row < model.rowCount(); ++row) {
                const auto index = model.index(row, 0);
                if (model.data(index, keyRole).toString() == key) {
                    return model.data(index, role).toString();
                }
            }
            return QStringLiteral("<no row %1>").arg(key);
        };
        const ColumnSettingsModel columns;
        const auto column = [&](const QString& key, const int role) {
            return roleOf(columns, ColumnSettingsModel::KeyRole, key, role);
        };
        QCOMPARE(column(QStringLiteral("situacao"), ColumnSettingsModel::LabelRole),
                 QStringLiteral("Sit."));
        QCOMPARE(column(QStringLiteral("situacao"), ColumnSettingsModel::WholeLabelRole),
                 QString::fromUtf8("Situa\xC3\xA7\xC3\xA3o"));
        // No whole name of its own: the label; a trailing colon is dropped.
        QCOMPARE(column(QStringLiteral("solicitante"), ColumnSettingsModel::WholeLabelRole),
                 QStringLiteral("Solicitante"));
        QCOMPARE(column(QStringLiteral("derivada_de"), ColumnSettingsModel::WholeLabelRole),
                 QStringLiteral("Derivada da SSA"));

        const DetailsFieldOrderModel fields;
        const auto field = [&](const QString& key, const int role) {
            return roleOf(fields, DetailsFieldOrderModel::KeyRole, key, role);
        };
        QCOMPARE(field(QStringLiteral("servico_origem"), DetailsFieldOrderModel::LabelRole),
                 QString::fromUtf8("Servi\xC3\xA7o"));
        QCOMPARE(field(QStringLiteral("servico_origem"), DetailsFieldOrderModel::WholeLabelRole),
                 QString::fromUtf8("Servi\xC3\xA7o Origem"));
        QCOMPARE(columns.roleNames().value(ColumnSettingsModel::WholeLabelRole),
                 QByteArray("columnWholeLabel"));
        QCOMPARE(fields.roleNames().value(DetailsFieldOrderModel::WholeLabelRole),
                 QByteArray("fieldWholeLabel"));
    }

    // Rule 40 (owner 2026-12-03, P157 (13)): the table widens a column at its default width with
    // the font size option, so the width list of Preferencias and the table headers carry it.
    void column_settings_and_table_headers_give_the_default_width() {
        using ssa::presentation::ColumnSettingsModel;
        const ssa::presentation::SsaColumnDisplayCatalog catalog;
        const ColumnSettingsModel columns;
        QCOMPARE(columns.roleNames().value(ColumnSettingsModel::DefaultWidthRole),
                 QByteArray("columnDefaultWidth"));
        QVERIFY(columns.rowCount() > 0);
        for (int row = 0; row < columns.rowCount(); ++row) {
            const auto index = columns.index(row, 0);
            const auto key = columns.data(index, ColumnSettingsModel::KeyRole).toString();
            QCOMPARE(columns.data(index, ColumnSettingsModel::DefaultWidthRole).toInt(),
                     catalog.resolve(key.toStdString()).defaultWidth);
        }

        // A saved width does not change the default width the table headers carry.
        const std::vector<std::string> keys{"numero_ssa", "situacao", "descricao_ssa"};
        ssa::presentation::SsaTableColumnManager tableColumns;
        tableColumns.replace(keys, catalog.resolveAll(keys));
        tableColumns.setWidthOverrides({{"situacao", 77}});
        const auto headers = tableColumns.tableColumns();
        QCOMPARE(headers.size(), static_cast<qsizetype>(keys.size()));
        for (std::size_t index = 0; index < keys.size(); ++index) {
            const auto header = headers[static_cast<qsizetype>(index)].toMap();
            QCOMPARE(header.value(QStringLiteral("key")).toString(),
                     QString::fromStdString(keys[index]));
            QCOMPARE(header.value(QStringLiteral("defaultWidth")).toInt(),
                     catalog.resolve(keys[index]).defaultWidth);
        }
    }

    // Owner 2026-12-04 (P148 o7): the snapshot file of a closed tab is dropped on a worker, and
    // releasing() holds the close drain until then.
    void closing_a_tab_drops_its_snapshot_file_on_a_worker() {
        struct Dropped final {
            std::atomic<QThread*> thread{nullptr};
        };
        const auto dropped = std::make_shared<Dropped>();
        Fixture fixture;
        fixture.snapshots->files = [dropped] {
            return std::shared_ptr<const void>(new int{0}, [dropped](const int* value) {
                dropped->thread = QThread::currentThread();
                delete value;
            });
        };
        fixture.live.load();
        QTRY_VERIFY(fixture.tabs.canFreeze());
        fixture.tabs.freeze();
        QTRY_COMPARE(fixture.tabs.entries().size(), 2);
        QVERIFY(!fixture.tabs.releasing());

        fixture.tabs.close(1);

        QVERIFY(fixture.tabs.releasing());
        QTRY_VERIFY(dropped->thread.load() != nullptr);
        QVERIFY(dropped->thread.load() != QThread::currentThread());
        QTRY_VERIFY(!fixture.tabs.releasing());
    }

    // Review of lot 3 (2026-12-04): a capture that fails with an OperationError (work folder that
    // cannot be made) shows its own text, not the copy failure.
    void a_failed_capture_shows_the_port_text() {
        Fixture fixture;
        fixture.snapshots->folderFails = true;
        fixture.live.load();
        QTRY_VERIFY(fixture.tabs.canFreeze());
        QTest::ignoreMessage(QtWarningMsg,
                             QRegularExpression(QStringLiteral(
                                 "Frozen search capture failed:.*test work root unavailable")));

        fixture.tabs.freeze();

        QTRY_VERIFY(!fixture.tabs.capturing());
        QCOMPARE(fixture.live.status()->error(),
                 QStringLiteral("Falha ao preparar pesquisa em aba"));
        QCOMPARE(fixture.tabs.entries().size(), 1);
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

    // Owner 2026-12-03: "Exportar resultados" and "Exportar lista" export the tab in front.
    void export_uses_the_request_of_the_tab_in_front() {
        auto service =
            std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
        auto exportPort = std::make_shared<CapturingExportPort>();
        auto tabExport = std::make_shared<CapturingExportPort>();
        auto workflows =
            std::make_shared<ssa::application::SsaWorkflowService>(nullptr, exportPort);
        auto snapshots = std::make_shared<CapturingSnapshot>();
        snapshots->exportPort = tabExport;
        ssa::presentation::MainViewModel model(service, std::make_shared<FakeCommands>(), nullptr,
                                               nullptr, workflows, nullptr, nullptr, nullptr,
                                               nullptr, nullptr, nullptr, {}, true, snapshots);
        ssa::ports::UserPreferencesSnapshot applied;
        applied.filters.quickSector.clear();
        applied.filters.columnFilters = {{"situacao", "=APV"}};
        applied.visibleColumns = {"numero_ssa", "situacao", "descricao_ssa"};
        applied.sortColumnKey = "situacao";
        applied.sortAscending = true;
        model.browse()->applyPreferences(applied);
        model.browse()->load();
        QTRY_VERIFY(model.tabs()->canFreeze());
        QTRY_VERIFY(!model.browse()->backgroundWorkRunning());
        auto* exports = model.actions()->exports();
        auto live = model.browse()->displayedRequest();
        live.pageIndex = 0;

        // (a) Live tab in front: the live displayed request, as before.
        exports->exportFilteredList(QUrl::fromLocalFile(QStringLiteral("/tmp/ssa-export-a.csv")));
        QVERIFY(exports->running());
        QTRY_VERIFY(!exports->running());
        QCOMPARE(exportPort->request().query, live);

        // (b) A search tab with its own filters, sort and columns: the request of that tab.
        model.tabs()->freeze();
        QTRY_VERIFY(model.tabs()->frozenActive());
        auto* frozen = model.tabs()->activeBrowse();
        QTRY_VERIFY(frozen->publishedState().has_value());
        frozen->filters()->setColumnFilters({{"situacao", "=STE"}});
        frozen->apply();
        QTRY_VERIFY(frozen->displayedRequest().columnFilters != live.columnFilters);
        QTRY_VERIFY(!frozen->backgroundWorkRunning());
        frozen->sortByColumn(0);
        QTRY_VERIFY(frozen->displayedRequest().sort != live.sort);
        QTRY_VERIFY(!frozen->backgroundWorkRunning());
        auto* flow = static_cast<ssa::presentation::MainColumnFlowCoordinator*>(
            model.tabs()->activeColumnFlow());
        QVERIFY(flow->setColumnVisibleAndApply(QStringLiteral("descricao_ssa"), false));
        QTRY_VERIFY(frozen->displayedRequest().visibleColumns != live.visibleColumns);
        QTRY_VERIFY(!frozen->backgroundWorkRunning());
        auto tab = frozen->displayedRequest();
        tab.pageIndex = 0;
        exports->exportFilteredList(QUrl::fromLocalFile(QStringLiteral("/tmp/ssa-export-b.csv")));
        QVERIFY(exports->running());
        QTRY_VERIFY(!exports->running());
        QCOMPARE(tabExport->request().query, tab);
        QVERIFY(tabExport->request().query != live);

        // (c) Back on the live tab: the live port and the live request again.
        model.tabs()->select(0);
        exports->exportFilteredList(QUrl::fromLocalFile(QStringLiteral("/tmp/ssa-export-c.csv")));
        QVERIFY(exports->running());
        QTRY_VERIFY(!exports->running());
        QCOMPARE(exportPort->request().outputPath.filename().string(),
                 std::string{"ssa-export-c.csv"});
        QCOMPARE(exportPort->request().query, live);
    }

    // Owner 2026-12-03: a search tab exports the rows of its snapshot, never the live database.
    void tab_export_writes_the_snapshot_not_the_live_database() {
        const auto record = [](const char* number, const char* situacao, const char* descricao) {
            return ssa::domain::SsaRecord{
                {{"numero_ssa", number}, {"situacao", situacao}, {"descricao_ssa", descricao}}};
        };
        auto live = std::make_shared<EditableRepository>(
            std::vector{record("202600001", "APV", "antes"), record("202600002", "STE", "antes")});
        // What the real capture copies for the "=APV" search; the export port of the tab reads it.
        auto buffer =
            std::make_shared<EditableRepository>(std::vector{record("202600001", "APV", "antes")});
        auto liveExport = std::make_shared<CapturingExportPort>(live);
        auto tabExport = std::make_shared<CapturingExportPort>(buffer);
        auto snapshots = std::make_shared<CapturingSnapshot>();
        snapshots->exportPort = tabExport;
        ssa::presentation::MainViewModel model(
            std::make_shared<ssa::query::SsaQueryService>(live), std::make_shared<FakeCommands>(),
            nullptr, nullptr,
            std::make_shared<ssa::application::SsaWorkflowService>(nullptr, liveExport), nullptr,
            nullptr, nullptr, nullptr, nullptr, nullptr, {}, true, snapshots);
        model.browse()->filters()->setColumnFilters({{"situacao", "=APV"}});
        model.browse()->apply();
        QTRY_VERIFY(model.tabs()->canFreeze());
        QTRY_VERIFY(!model.browse()->backgroundWorkRunning());
        model.tabs()->freeze();
        QTRY_VERIFY(model.tabs()->frozenActive());
        auto* frozen = model.tabs()->activeBrowse();
        QTRY_VERIFY(frozen->publishedState().has_value());
        // After the capture another writer changes a row and imports a new one.
        live->setRows({record("202600001", "APV", "depois"), record("202600002", "STE", "antes"),
                       record("202600003", "APV", "nova")});
        auto* exports = model.actions()->exports();
        const std::vector<std::string> captured{"202600001 antes"};

        // (a) The tab writes the captured value; the live tab writes the changed and new rows.
        exports->exportFilteredList(QUrl::fromLocalFile(QStringLiteral("/tmp/ssa-export-tab.csv")));
        QVERIFY(exports->running());
        QTRY_VERIFY(!exports->running());
        QCOMPARE(tabExport->rows(), captured);
        QVERIFY(!tabExport->request().query.columnFilters.empty());
        model.tabs()->select(0);
        exports->exportFilteredList(
            QUrl::fromLocalFile(QStringLiteral("/tmp/ssa-export-live.csv")));
        QVERIFY(exports->running());
        QTRY_VERIFY(!exports->running());
        QCOMPARE(liveExport->rows(), (std::vector<std::string>{
                                         "202600001 depois", "202600002 antes", "202600003 nova"}));

        // (b) A filter removed on the tab still writes only the rows of the snapshot.
        model.tabs()->select(1);
        frozen->filters()->setColumnFilters({});
        frozen->apply();
        QTRY_VERIFY(frozen->displayedRequest().columnFilters.empty());
        QTRY_VERIFY(!frozen->backgroundWorkRunning());
        exports->exportFilteredList(QUrl::fromLocalFile(QStringLiteral("/tmp/ssa-export-tab.csv")));
        QVERIFY(exports->running());
        QTRY_VERIFY(!exports->running());
        QVERIFY(tabExport->request().query.columnFilters.empty());
        QCOMPARE(tabExport->rows(), captured);
    }

    // Owner 2026-12-03: a tab export shows "exportando" and its result on the tab it was asked on.
    void tab_export_reports_on_the_tab_status() {
        QStringList liveMessages;
        QStringList tabMessages;
        auto snapshots = std::make_shared<CapturingSnapshot>();
        snapshots->exportPort = std::make_shared<CapturingExportPort>();
        ssa::presentation::MainViewModel model(
            std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>()),
            std::make_shared<FakeCommands>(), nullptr, nullptr,
            std::make_shared<ssa::application::SsaWorkflowService>(
                nullptr, std::make_shared<CapturingExportPort>()),
            nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, {}, true, snapshots);
        model.browse()->load();
        QTRY_VERIFY(model.tabs()->canFreeze());
        model.tabs()->freeze();
        QTRY_VERIFY(model.tabs()->frozenActive());
        auto* frozen = model.tabs()->activeBrowse();
        QTRY_VERIFY(frozen->publishedState().has_value());
        QTRY_VERIFY(!frozen->backgroundWorkRunning());
        auto* liveStatus = model.browse()->status();
        auto* tabStatus = frozen->status();
        connect(liveStatus, &ssa::presentation::StatusViewModel::changed, this,
                [&liveMessages, liveStatus] { liveMessages << liveStatus->message(); });
        connect(tabStatus, &ssa::presentation::StatusViewModel::changed, this,
                [&tabMessages, tabStatus] { tabMessages << tabStatus->message(); });

        auto* exports = model.actions()->exports();
        exports->exportFilteredList(QUrl::fromLocalFile(QStringLiteral("/tmp/ssa-export-tab.csv")));
        QVERIFY(exports->running());
        QTRY_VERIFY(!exports->running());

        QVERIFY(tabMessages.contains(QStringLiteral("Exportando dados...")));
        QCOMPARE(tabStatus->message(), QStringLiteral("Exporta\u00E7\u00E3o conclu\u00EDda"));
        QVERIFY(!liveMessages.contains(QStringLiteral("Exportando dados...")));
        QVERIFY(!liveMessages.contains(QStringLiteral("Exporta\u00E7\u00E3o conclu\u00EDda")));
    }

    // P147 (e): a failed export of a search tab enters the log history, as one of the live
    // search does.
    void tab_export_failure_enters_the_log_history() {
        // No export port in the snapshot: the export of the tab fails as not implemented.
        auto snapshots = std::make_shared<CapturingSnapshot>();
        ssa::presentation::MainViewModel model(
            std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>()),
            std::make_shared<FakeCommands>(), nullptr, nullptr,
            std::make_shared<ssa::application::SsaWorkflowService>(
                nullptr, std::make_shared<CapturingExportPort>()),
            nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, {}, true, snapshots);
        model.browse()->load();
        QTRY_VERIFY(model.tabs()->canFreeze());
        model.tabs()->freeze();
        QTRY_VERIFY(model.tabs()->frozenActive());
        auto* frozen = model.tabs()->activeBrowse();
        QTRY_VERIFY(frozen->publishedState().has_value());
        QTRY_VERIFY(!frozen->backgroundWorkRunning());
        auto* logs = model.logs();
        const int before = logs->rowCount();

        auto* exports = model.actions()->exports();
        exports->exportFilteredList(QUrl::fromLocalFile(QStringLiteral("/tmp/ssa-export-tab.csv")));
        QTRY_VERIFY(!exports->running());
        QVERIFY(!exports->lastSucceeded());
        QCOMPARE(frozen->status()->error(), exports->lastMessage());
        QCOMPARE(logs->rowCount(), before + 1);
        QVERIFY2(logs->entryText(0).contains(exports->lastMessage()),
                 qPrintable(logs->entryText(0)));
    }
};

QTEST_GUILESS_MAIN(SearchTabsViewModelTests)
#include "SearchTabsViewModelTests.moc"
