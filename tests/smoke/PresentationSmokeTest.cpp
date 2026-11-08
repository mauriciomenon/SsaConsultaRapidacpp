#include "PresentationSmokeFakes.h"
#include "qt/FilesystemPath.h"

#include "application/ActivityAnalyticsService.h"
#include "application/SsaWorkflowService.h"
#include "domain/SsaTypes.h"
#include "ports/IActivityAnalyticsPort.h"
#include "presentation/AdvancedDerivationFilterViewModel.h"
#include "presentation/AdvancedTextFilterViewModel.h"
#include "presentation/AdvancedWeekFilterViewModel.h"
#include "presentation/DerivadasGraphModel.h"
#include "presentation/DetailsViewModel.h"
#include "presentation/ExportViewModel.h"
#include "presentation/FilterPanelAdvancedViewModel.h"
#include "presentation/FilterPanelViewModel.h"
#include "presentation/MainPreferenceFlowCoordinator.h"
#include "presentation/MainViewModel.h"
#include "presentation/PageQueryCoordinator.h"
#include "presentation/RecentLogModel.h"
#include "presentation/SsaColumnDisplayCatalog.h"
#include "presentation/SsaRecordValueFormatter.h"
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
#include <QThread>
#include <QThreadPool>
#include <QUrl>
#include <QVariantMap>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

namespace {

    using ssa::tests::presentation_smoke::CapturingDerivadasPort;
    using ssa::tests::presentation_smoke::CapturingImportPort;
    using ssa::tests::presentation_smoke::CapturingMaintenancePort;
    using ssa::tests::presentation_smoke::FakeCommands;
    using ssa::tests::presentation_smoke::FakePreferences;
    using ssa::tests::presentation_smoke::FakeRepository;
    using ssa::tests::presentation_smoke::FakeRepositoryConfig;

    class ThreadCapturingCommands final : public ssa::ports::IExternalCommandPort {
      public:
        ssa::ports::ExternalCommandResult execute(const ssa::ports::ExternalCommand&) override {
            const std::scoped_lock lock(mutex_);
            executedThread_ = QThread::currentThread();
            return {ssa::ports::ExternalCommandStatus::Succeeded, "ok"};
        }

        [[nodiscard]] QThread* executedThread() const {
            const std::scoped_lock lock(mutex_);
            return executedThread_;
        }

      private:
        mutable std::mutex mutex_;
        QThread* executedThread_{nullptr};
    };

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

    class PresentationSmokeTest final : public QObject {
        Q_OBJECT

      private slots:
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

        void status_view_model_query_complete_messages_avoid_count_duplication() {
            ssa::presentation::StatusViewModel status;
            // Single page result: generic completion message, no count in the
            // message (count is shown separately in the status pill).
            status.setQueryComplete(10, 10, 1, 1);
            QCOMPARE(status.message(), QString("Consulta concluida"));
            QVERIFY(!status.message().contains("SSAs"));

            // Multipage: show page info instead of the count.
            status.setQueryComplete(10, 250, 1, 25);
            QCOMPARE(status.message(), QString("Pagina 1 de 25"));

            // Empty result.
            status.setQueryComplete(0, 100, 1, 10);
            QCOMPARE(status.message(), QString("Nenhum resultado"));
        }

        void recent_log_model_keeps_only_30_complete_copyable_events() {
            ssa::presentation::RecentLogModel logs;
            logs.append("Error", "Workflow", "Repeated", "Full diagnostic");
            logs.append("Error", "Workflow", "Repeated", "Full diagnostic");
            QCOMPARE(logs.rowCount(), 1);

            for (int index = 0; index < 31; ++index) {
                logs.append("Info", "Import", QStringLiteral("Event %1").arg(index),
                            QStringLiteral("Detail %1").arg(index));
            }

            QCOMPARE(logs.rowCount(), 30);
            QVERIFY(logs.entryText(0).contains("Event 30"));
            QVERIFY(logs.entryText(0).contains("Detail 30"));
            QVERIFY(!logs.allText().contains("Event 0\n"));
            QVERIFY(logs.allText().contains("Event 29"));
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
                QString("Sit."));
            QCOMPARE(
                fields->data(fields->index(2, 0), ssa::presentation::DetailsFieldsModel::LabelRole)
                    .toString(),
                QString("Loc."));
            QCOMPARE(
                fields->data(fields->index(3, 0), ssa::presentation::DetailsFieldsModel::LabelRole)
                    .toString(),
                QString("Emis."));
            QCOMPARE(
                fields->data(fields->index(4, 0), ssa::presentation::DetailsFieldsModel::LabelRole)
                    .toString(),
                QString("Exec."));
            QCOMPARE(
                fields->data(fields->index(5, 0), ssa::presentation::DetailsFieldsModel::LabelRole)
                    .toString(),
                QString("Qtd Der."));
            QCOMPARE(
                fields->data(fields->index(5, 0), ssa::presentation::DetailsFieldsModel::KeyRole)
                    .toString(),
                QString("qtd_derivadas"));
            QCOMPARE(
                fields->data(fields->index(8, 0), ssa::presentation::DetailsFieldsModel::LabelRole)
                    .toString(),
                QString("Resp. Programacao"));
            QCOMPARE(
                fields->data(fields->index(9, 0), ssa::presentation::DetailsFieldsModel::LabelRole)
                    .toString(),
                QString("Resp. Execucao"));
            for (int row = 0; row < fields->rowCount(); ++row) {
                QVERIFY(fields
                            ->data(fields->index(row, 0),
                                   ssa::presentation::DetailsFieldsModel::LabelRole)
                            .toString() != QString("ID"));
            }
        }

        void details_relation_navigation_indices_and_flags() {
            // FakeRepository returns nullopt for recordBySsaNumber, so
            // the async relation load will not change the record; but the index/flags
            // logic must still respond. Use a DetailsViewModel with a service.
            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            ssa::presentation::DetailsViewModel details(service);

            // Build a record with an ancestor so relationCount >= 2.
            ssa::domain::SsaRecord record{
                {{"numero_ssa", "202500003"}, {"situacao", "APV"}, {"derivada_de", "202500001"}}};
            details.setRecord(record);

            QCOMPARE(details.relationCount(), 2);
            QCOMPARE(details.currentRelationIndex(), 1);
            QVERIFY(details.canSelectPreviousRelation());
            QVERIFY(!details.canSelectNextRelation());

            details.selectPreviousRelation();
            // FakeRepository returns nullopt so the record does not change,
            // but the navigation index advances.
            QCOMPARE(details.currentRelationIndex(), 0);
            QVERIFY(!details.canSelectPreviousRelation());
            QVERIFY(details.canSelectNextRelation());

            details.selectNextRelation();
            QCOMPARE(details.currentRelationIndex(), 1);
            QVERIFY(!details.canSelectNextRelation());

            // Out-of-range calls are no-ops.
            details.selectNextRelation();
            QCOMPARE(details.currentRelationIndex(), 1);
            details.selectPreviousRelation();
            details.selectPreviousRelation();
            QCOMPARE(details.currentRelationIndex(), 0);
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
            QCOMPARE(details.relationError(), QString("relation query failed"));
            QCOMPARE(details.selectedSsaNumber(), QString("error"));
            QCOMPARE(details.relationCount(), 1);
        }

        void search_apply_signal_reloads_table() {
            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<FakeCommands>();
            ssa::presentation::MainViewModel model(service, commands);

            model.browse()->search()->setText("bomba");
            model.browse()->search()->apply();

            QTRY_COMPARE_WITH_TIMEOUT(repository->requests().size(), std::size_t{1}, 1000);
            QCOMPARE(QString::fromStdString(repository->requests().back().searchText),
                     QString("bomba"));
        }

        void selection_flow_open_ssa_dispatches_external_command() {
            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<FakeCommands>();
            ssa::presentation::MainViewModel model(service, commands);

            QMetaObject::invokeMethod(model.selectionFlow(), "openSsa", Qt::QueuedConnection,
                                      Q_ARG(QString, QString("202500002")));
            QTRY_COMPARE_WITH_TIMEOUT(commands->commands().size(), std::size_t{1}, 1000);
            QCOMPARE(commands->commands().front().kind, ssa::ports::ExternalCommandKind::OpenSsa);
            QCOMPARE(commands->commands().front().parameters.at("ssa_number"),
                     std::string("202500002"));
        }

        void derivadas_graph_model_builds_target_ancestor_and_child_layout() {
            ssa::presentation::DerivadasGraphModel model;
            QCOMPARE(model.nodeWidth(), 118.0);
            QCOMPARE(model.nodeHeight(), 48.0);
            QVariantList relations;
            relations.push_back(
                QVariantMap{{"kind", "Atual"}, {"ssa", "202500002"}, {"status", "APV"}});
            relations.push_back(QVariantMap{{"kind", "Derivada de"}, {"ssa", "202500001"}});
            relations.push_back(
                QVariantMap{{"kind", "Relacionada"}, {"ssa", "202500003"}, {"status", "STE"}});

            QSignalSpy spy(&model, &ssa::presentation::DerivadasGraphModel::graphChanged);
            model.buildFromRelations(QStringLiteral("202500002"), relations);

            QCOMPARE(model.target(), QString("202500002"));
            QCOMPARE(model.rowCount(), 3);
            QCOMPARE(spy.size(), 1);
            QVERIFY(model.graphWidth() > 0);
            QVERIFY(model.graphHeight() > 0);

            // Ancestor first (depth 0), target second (depth 1), child third.
            QCOMPARE(model.nodeSsa(0), QString("202500001"));
            QCOMPARE(model.nodeIsTarget(0), false);
            QCOMPARE(model.nodeRole(0), QString("parent"));
            QCOMPARE(model.nodeSsa(1), QString("202500002"));
            QCOMPARE(model.nodeIsTarget(1), true);
            QCOMPARE(model.nodeRole(1), QString("current"));
            QCOMPARE(model.nodeStatus(1), QString("APV"));
            QCOMPARE(model.nodeSsa(2), QString("202500003"));
            QCOMPARE(model.nodeRole(2), QString("related"));
            QCOMPARE(model.nodeStatus(2), QString("STE"));

            const auto edges = model.edges();
            QCOMPARE(edges.size(), 2);
            // First edge: ancestor -> target (solid)
            QCOMPARE(edges.at(0).toMap().value("dashed"), false);
            // Second edge: target -> related (dashed)
            QCOMPARE(edges.at(1).toMap().value("dashed"), true);

            const auto svg = model.svg();
            QVERIFY(svg.contains(QStringLiteral("<svg")));
            QVERIFY(svg.contains(QStringLiteral("<path")));
            QVERIFY(svg.contains(QStringLiteral("202500002")));
            QVERIFY(svg.contains(QStringLiteral("APV")));
            QVERIFY(svg.contains(QStringLiteral("stroke-dasharray")));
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

        void next_page_reaches_final_page() {
            auto repository = std::make_shared<FakeRepository>(
                FakeRepositoryConfig{.totalRows = std::size_t{21}});
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<FakeCommands>();
            ssa::presentation::MainViewModel model(service, commands);
            const auto hasPage = [&repository](const std::size_t pageIndex) {
                const auto requests = repository->requests();
                return std::any_of(
                    requests.begin(), requests.end(),
                    [pageIndex](const auto& request) { return request.pageIndex == pageIndex; });
            };

            model.browse()->setPageSize(10);
            QTRY_COMPARE_WITH_TIMEOUT(model.browse()->pageCount(), 3, 1000);
            model.browse()->nextPage();
            QTRY_COMPARE_WITH_TIMEOUT(model.browse()->pageNumber(), 2, 1000);
            QTRY_VERIFY_WITH_TIMEOUT(hasPage(1), 3000);
            model.browse()->nextPage();
            QTRY_COMPARE_WITH_TIMEOUT(model.browse()->pageNumber(), 3, 1000);
            QTRY_VERIFY_WITH_TIMEOUT(hasPage(2), 3000);

            QCOMPARE(model.browse()->pageNumber(), 3);
            QCOMPARE(model.browse()->pageCount(), 3);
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

        void column_width_flow_persists_without_reloading_query() {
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
            QMetaObject::invokeMethod(model.columnFlow(), "setColumnWidthAndApply",
                                      qReturnArg(changed), Q_ARG(QString, "numero_ssa"),
                                      Q_ARG(int, 230));

            QCOMPARE(changed, true);
            QCOMPARE(repository->requests().size(), std::size_t{1});
            QCOMPARE(model.browse()->tableModel()->columnWidth(0), 230);
            QTRY_COMPARE_WITH_TIMEOUT(preferences->snapshot().columnWidths.at("numero_ssa"), 230,
                                      1000);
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

        void pyqt_theme_catalog_is_accepted() {
            const QStringList themes{
                "grayscale",
                "windows7",
                "classico",
                "gruvbox",
                "dark",
                "dracula",
                "solarized-dark",
                "solarized-light",
                "mint-light",
                "paper",
                "tokyo-night",
                "catppuccin",
                "nord",
                "ssa-dark",
                "ayu-light",
                "ayu-mirage",
                "flexoki-dark",
                "flexoki-light",
                "kanagawa",
                "kanagawa-dragon",
                "rose-pine",
                "rose-pine-moon",
                "rose-pine-dawn",
                "primer-dark",
                "primer-light",
                "oxocarbon-light",
                "grayscalepy",
                "windows7py",
                "classicopy",
                "gruvboxpy",
                "darkpy",
                "draculapy",
                "solarized-darkpy",
                "solarized-lightpy",
                "mint-lightpy",
                "paperpy",
                "tokyo-nightpy",
                "catppuccinpy",
                "nordpy",
            };

            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<FakeCommands>();
            auto preferences = std::make_shared<FakePreferences>();
            ssa::presentation::MainViewModel model(service, commands, preferences);

            for (const QString& theme : themes) {
                model.ui()->setTheme(theme);
                QCOMPARE(model.ui()->theme(), theme);
            }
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
                                      QString("Reescaneamento concluido"), 1000);
        }

        void import_external_files_uses_workflow_port_and_updates_status() {
            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<FakeCommands>();
            auto importPort = std::make_shared<CapturingImportPort>();
            auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(importPort);
            ssa::presentation::MainViewModel model(service, commands, nullptr, nullptr, workflows);

            QVariantList selectedFiles;
            selectedFiles.push_back(QUrl::fromLocalFile("/tmp/entrada.xlsx"));
            model.actions()->workflows()->importExternalFiles(selectedFiles);

            QTRY_COMPARE_WITH_TIMEOUT(importPort->importRequests().size(), std::size_t{1}, 1000);
            QCOMPARE(importPort->importRequests().back().files.size(), std::size_t{1});
            QTRY_COMPARE_WITH_TIMEOUT(model.browse()->status()->message(),
                                      QString("Importacao concluida"), 1000);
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
                                      QString("Importacao concluida com avisos: consolidacao "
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
                QString("Falha ao importar arquivos: apenas arquivos locais sao suportados"), 1000);
        }

        void derivadas_import_dispatches_local_files_and_updates_status() {
            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<FakeCommands>();
            auto derivadasPort = std::make_shared<CapturingDerivadasPort>();
            auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(
                std::make_shared<CapturingImportPort>(), nullptr, nullptr, derivadasPort);
            ssa::presentation::MainViewModel model(service, commands, nullptr, nullptr, workflows);
            QCOMPARE(model.actions()->workflows()->legacyDerivadasConverterAvailable(), true);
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
                                      QString("Importacao de derivadas concluida"), 1000);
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

        void invalid_density_is_ignored() {
            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<FakeCommands>();
            auto preferences = std::make_shared<FakePreferences>();
            ssa::presentation::MainViewModel model(service, commands, preferences);

            model.ui()->setDensity("wide");

            QCOMPARE(model.ui()->density(), QString("compact"));
            QCOMPARE(preferences->saveCount(), 0);
        }

        void command_view_model_uses_external_command_port() {
            auto commands = std::make_shared<FakeCommands>();
            ssa::presentation::CommandViewModel model(commands);

            model.openSsa("202500001");

            QTRY_COMPARE_WITH_TIMEOUT(commands->commands().size(), std::size_t{1}, 1000);
            const auto executed = commands->commands().front();
            QCOMPARE(executed.kind, ssa::ports::ExternalCommandKind::OpenSsa);
            QCOMPARE(QString::fromStdString(executed.parameters.at("ssa_number")),
                     QString("202500001"));
            QTRY_COMPARE_WITH_TIMEOUT(model.lastMessage(), QString("ok"), 1000);
            QCOMPARE(model.lastStatus(), QString("succeeded"));
            QCOMPARE(model.lastSucceeded(), true);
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

        void command_view_model_executes_port_on_owner_thread() {
            auto commands = std::make_shared<ThreadCapturingCommands>();
            ssa::presentation::CommandViewModel model(commands);

            model.openSamHome();

            QTRY_VERIFY_WITH_TIMEOUT(commands->executedThread() != nullptr, 1000);
            QCOMPARE(commands->executedThread(), model.thread());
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
    };

} // namespace

QTEST_GUILESS_MAIN(PresentationSmokeTest)

#include "PresentationSmokeTest.moc"
