// QtTest smoke tests of the filter panel view models: distinct values, macro, weeks, sectors.
#include "AdvancedTextFilterTestSupport.h"

#include "domain/ColumnCatalog.h"
#include "domain/SsaTypes.h"
#include "infra/sqlite/SqliteConnection.h"
#include "infra/sqlite/SqliteSsaImportWriter.h"
#include "infra/sqlite/SqliteSsaRepository.h"
#include "ports/IExecutadasReportPort.h"
#include "presentation/AdvancedDerivationFilterViewModel.h"
#include "presentation/AdvancedMacroFilterViewModel.h"
#include "presentation/AdvancedTextFilterViewModel.h"
#include "presentation/AdvancedWeekFilterViewModel.h"
#include "presentation/FilterPanelAdvancedViewModel.h"
#include "presentation/FilterPanelColumnValueOptions.h"
#include "presentation/FilterPanelDistinctValueFetcher.h"
#include "presentation/FilterPanelDistinctValueRequestBuilder.h"
#include "presentation/FilterPanelSectorViewModel.h"
#include "presentation/FilterPanelState.h"
#include "presentation/FilterPanelViewModel.h"
#include "presentation/SsaColumnDisplayCatalog.h"
#include "qt/FilesystemPath.h"
#include "query/SsaQueryService.h"

#include <QObject>
#include <QtTest>

#include <QDate>
#include <QScopeGuard>
#include <QTemporaryDir>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <climits>
#include <condition_variable>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <ranges>
#include <set>
#include <string>
#include <system_error>
#include <thread>
#include <tuple>
#include <vector>

namespace {

    [[nodiscard]] std::string currentYearWeek() {
        int isoYear = 0;
        const int isoWeek = QDate::currentDate().weekNumber(&isoYear);
        return QString("%1%2").arg(isoYear).arg(isoWeek, 2, 10, QChar('0')).toStdString();
    }

    [[nodiscard]] ssa::domain::SsaRecord reportRecord(const std::string& ssaNumber,
                                                      const std::string& sector,
                                                      const std::string& week,
                                                      const std::string& responsible) {
        return ssa::domain::SsaRecord{std::map<std::string, std::string>{
            {"numero_ssa", ssaNumber},
            {"setor_executor", sector},
            {"semana_executada", week},
            {"responsavel_execucao", responsible},
        }};
    }

    class FilterPanelRepository final : public ssa::ports::ISsaRepository,
                                        public ssa::ports::IExecutadasReportPort {
      public:
        explicit FilterPanelRepository(std::chrono::milliseconds distinctDelay = {})
            : distinctDelay_(distinctDelay) {}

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

        std::vector<std::string>
        distinctValues(const ssa::domain::DistinctValuesRequest& request,
                       const std::stop_token stopToken = {}) const override {
            if (distinctDelay_.count() > 0) {
                std::this_thread::sleep_for(distinctDelay_);
            }
            std::string statusFilter;
            if (const auto rawStatus = request.columnFilters.find("situacao");
                rawStatus != request.columnFilters.end()) {
                statusFilter = rawStatus->second;
                if (!statusFilter.empty() && statusFilter.front() == '=') {
                    statusFilter.erase(0, 1);
                }
            } else if (const auto status = request.filter.columnTerms.find("situacao");
                       status != request.filter.columnTerms.end() && !status->second.empty()) {
                statusFilter = status->second.front().text;
            }
            {
                std::unique_lock lock(mutex_);
                distinctRequests_.push_back(request);
                if (blockStateC_ && statusFilter == "SCA" &&
                    request.columnKey == "setor_executor") {
                    stateCRequestBlocked_ = true;
                    stateCCondition_.notify_all();
                    stateCCondition_.wait(lock, stopToken, [this] { return releaseStateC_; });
                    stateCStopObserved_ = stopToken.stop_requested();
                    stateCRequestCompleted_ = true;
                }
            }
            if (request.columnKey == "setor_executor") {
                if (statusFilter == "SCA") {
                    return {"STATE_C_ONLY"};
                }
                if (statusFilter == "STE") {
                    return {"STATE_B_ONLY"};
                }
                return {"MEG2", "MAM2", "OUO7"};
            }
            if (request.columnKey == "responsavel_execucao") {
                return {"ANA", "BRUNO"};
            }
            if (request.columnKey == "num_reprogramacoes") {
                return {"0", "1", "3"};
            }
            return {};
        }

        [[nodiscard]] std::size_t maxValueLength(std::string_view,
                                                 std::stop_token = {}) const override {
            return 0;
        }

        ssa::ports::SsaReadResult readAll(const ssa::domain::SsaPageRequest& request,
                                          ssa::ports::SsaRecordConsumer consume,
                                          std::stop_token = {}) const override {
            {
                const std::scoped_lock lock(mutex_);
                pageRequests_.push_back(request);
            }
            const auto week = currentYearWeek();
            const std::vector<ssa::domain::SsaRecord> rows{
                reportRecord("202600001", "MEG2", week, "ANA"),
                reportRecord("202600001", "MEG2", week, "ANA"),
                reportRecord("202600002", "MEG2", week, "ANA"),
                reportRecord("202600003", "MAM2", week, "BRUNO"),
                reportRecord("202500001", "MAM2", "202501", "BRUNO"),
            };
            // Simulate the SQL semana_executada BETWEEN filter that a real
            // repository applies from advancedFilters.executionWeekStart/End.
            const auto weekStart = request.advancedFilters.executionWeekStart.value_or(0);
            const auto weekEnd = request.advancedFilters.executionWeekEnd.value_or(INT_MAX);
            std::size_t rowCount = 0;
            for (const auto& row : rows) {
                const auto rowWeek = row.valueOf("semana_executada");
                int value = 0;
                const auto parsed =
                    std::from_chars(rowWeek.data(), rowWeek.data() + rowWeek.size(), value);
                if (parsed.ec != std::errc{} || value < weekStart || value > weekEnd) {
                    continue;
                }
                if (auto error = consume(row); error.has_value()) {
                    return {rowCount, *error};
                }
                ++rowCount;
            }
            return {rowCount, {}};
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

        void blockStateCRequest() {
            const std::scoped_lock lock(mutex_);
            blockStateC_ = true;
            releaseStateC_ = false;
            stateCRequestBlocked_ = false;
            stateCRequestCompleted_ = false;
            stateCStopObserved_ = false;
        }

        void releaseStateCRequest() {
            const std::scoped_lock lock(mutex_);
            releaseStateC_ = true;
            stateCCondition_.notify_all();
        }

        [[nodiscard]] bool stateCRequestBlocked() const {
            const std::scoped_lock lock(mutex_);
            return stateCRequestBlocked_;
        }

        [[nodiscard]] bool stateCRequestCompleted() const {
            const std::scoped_lock lock(mutex_);
            return stateCRequestCompleted_;
        }

        [[nodiscard]] bool stateCStopObserved() const {
            const std::scoped_lock lock(mutex_);
            return stateCStopObserved_;
        }

      private:
        std::chrono::milliseconds distinctDelay_;
        mutable std::mutex mutex_;
        mutable std::condition_variable_any stateCCondition_;
        mutable std::vector<ssa::domain::DistinctValuesRequest> distinctRequests_;
        mutable std::vector<ssa::domain::SsaPageRequest> pageRequests_;
        bool blockStateC_{false};
        mutable bool releaseStateC_{false};
        mutable bool stateCRequestBlocked_{false};
        mutable bool stateCRequestCompleted_{false};
        mutable bool stateCStopObserved_{false};
    };

    class FilterPanelSmokeTest final : public QObject {
        Q_OBJECT

      private slots:
        void undo_state_replacement_drops_blocked_distinct_result() {
            auto repository = std::make_shared<FilterPanelRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            ssa::presentation::FilterPanelViewModel filters(service);
            auto* sector =
                qobject_cast<ssa::presentation::FilterPanelSectorViewModel*>(filters.sector());
            QVERIFY(sector != nullptr);
            repository->blockStateCRequest();
            auto releaseBlockedRequest =
                qScopeGuard([repository] { repository->releaseStateCRequest(); });

            ssa::ports::UserPreferencesSnapshot stateC;
            stateC.filters.columnFilters = {{"situacao", "=SCA"}};
            filters.applyPreferences(stateC);
            filters.refreshColumnValueOptionsFor("setor_executor");
            QTRY_VERIFY_WITH_TIMEOUT(repository->stateCRequestBlocked(), 1000);
            QSignalSpy resetSpy(&filters,
                                &ssa::presentation::FilterPanelViewModel::columnValueOptionsReset);

            auto stateB = stateC;
            stateB.filters.columnFilters = {{"situacao", "=STE"}};
            bool staleRequestVisibleDuringReplacement = false;
            connect(sector, &ssa::presentation::FilterPanelSectorViewModel::changed, &filters,
                    [&filters, &staleRequestVisibleDuringReplacement] {
                        const auto columnFilters = filters.columnFilters();
                        if (const auto status = columnFilters.find("situacao");
                            status != columnFilters.end() && status->second == "=STE") {
                            staleRequestVisibleDuringReplacement =
                                staleRequestVisibleDuringReplacement ||
                                filters.columnValueOptionsLoadingFor("setor_executor");
                        }
                    });
            filters.applyPreferences(stateB);
            QVERIFY(!staleRequestVisibleDuringReplacement);
            QTRY_VERIFY_WITH_TIMEOUT(repository->stateCStopObserved(), 1000);
            QTRY_VERIFY_WITH_TIMEOUT(repository->stateCRequestCompleted(), 1000);
            QCOMPARE(resetSpy.count(), 1);
            QTest::qWait(50);

            QCOMPARE(filters.columnValueOptionsFor("setor_executor"), QStringList{});
            filters.refreshColumnValueOptionsFor("setor_executor");
            QTRY_COMPARE_WITH_TIMEOUT(filters.columnValueOptionsLoadingFor("setor_executor"), false,
                                      1000);
            QCOMPARE(filters.columnValueOptionsFor("setor_executor"), QStringList{"STATE_B_ONLY"});
        }

        void canceled_distinct_request_clears_its_column_loading() {
            auto repository = std::make_shared<FilterPanelRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            ssa::presentation::FilterPanelViewModel filters(service);
            filters.setColumnFilters({{"situacao", "=SCA"}});
            repository->blockStateCRequest();
            auto releaseBlockedRequest =
                qScopeGuard([repository] { repository->releaseStateCRequest(); });

            filters.refreshColumnValueOptionsFor("setor_executor");
            QTRY_VERIFY_WITH_TIMEOUT(repository->stateCRequestBlocked(), 1000);
            filters.refreshColumnValueOptionsFor("responsavel_execucao");

            QTRY_VERIFY_WITH_TIMEOUT(repository->stateCStopObserved(), 1000);
            QTRY_COMPARE_WITH_TIMEOUT(filters.columnValueOptionsLoadingFor("responsavel_execucao"),
                                      false, 1000);
            QCOMPARE(filters.columnValueOptionsFor("responsavel_execucao"),
                     (QStringList{"ANA", "BRUNO"}));
            QCOMPARE(filters.columnValueOptionsLoadingFor("setor_executor"), false);
        }

        void advanced_text_filter_state_syncs_for_all_text_filter_rows() {
            auto repository = std::make_shared<FilterPanelRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            ssa::presentation::FilterPanelViewModel filters(service);
            auto* advanced =
                qobject_cast<ssa::presentation::FilterPanelAdvancedViewModel*>(filters.advanced());
            QVERIFY(advanced != nullptr);
            auto* text =
                qobject_cast<ssa::presentation::AdvancedTextFilterViewModel*>(advanced->text());
            auto* columns =
                qobject_cast<ssa::presentation::ColumnFilterViewModel*>(filters.columns());
            QVERIFY(text != nullptr);
            QVERIFY(columns != nullptr);

            for (const auto& key : ssa::tests::advancedTextFilterKeys(*text)) {
                QVERIFY2(!key.isEmpty(), "advanced text row key must not be empty");

                filters.setColumnFilters({{key.toStdString(), "OLD"}});
                text->replaceWithOperatorValueLists(key, {"IN"}, {"OUT"});

                QVERIFY2(!filters.columnFilters().contains(key.toStdString()),
                         qPrintable(QString("column filter was not removed for %1").arg(key)));
                QCOMPARE(text->textFilter(key), QString("=IN,!=OUT"));
                QCOMPARE(text->operatorModeFor(key), QString("mixed"));
                QCOMPARE(ssa::tests::advancedTextFilterCardState(*text, key)
                             .value("textFilter")
                             .toString(),
                         QString("=IN,!=OUT"));

                QVERIFY2(columns->applyFilterFor(key, "NEW"),
                         qPrintable(QString("column filter apply failed for %1").arg(key)));
                QCOMPARE(text->textFilter(key), QString(""));
                QVERIFY2(filters.columnFilters().contains(key.toStdString()),
                         qPrintable(QString("column filter was not applied for %1").arg(key)));
            }
        }

        void baixar_macro_matches_python_parent_rule_on_sqlite_fixture() {
            QTemporaryDir temporary;
            QVERIFY(temporary.isValid());
            const auto path = ssa::qt::toFileSystemPath(temporary.path()) / "macro.db";
            ssa::infra::sqlite::SqliteSsaImportWriter::createEmpty(
                path, ssa::domain::ColumnCatalog::schemaColumns());
            {
                ssa::infra::sqlite::SqliteConnection database(
                    path, ssa::infra::sqlite::SqliteOpenMode::ReadWrite);
                ssa::infra::sqlite::executeSqlScript(database.handle(), R"SQL(
                    INSERT INTO ssa_table
                        (numero_ssa, situacao, derivada_de, setor_executor, localizacao_codigo)
                    VALUES
                        ('202690001', 'SAD', '', 'IEE3', 'LOC-A'),
                        ('202690002', 'APV', '', 'IEE3', 'LOC-A'),
                        ('202690003', 'APV', '', 'IEE3', 'LOC-A'),
                        ('202690004', 'APV', '', 'IEE3', 'LOC-A'),
                        ('202690005', 'SCC', '', 'IEE3', 'LOC-A'),
                        ('202690006', 'APV', '', 'IEE1', 'LOC-A'),
                        ('202690007', 'APV', '', 'IEE3', 'LOC-A'),
                        ('202690008', 'APV', '', 'IEE3', 'LOC-A'),
                        ('202690009', 'SEE', '', 'IEE3', 'LOC-A'),
                        ('202690010', 'APV', '', 'IEE3', 'LOC-B'),
                        ('202690101', 'STE', '202690001', 'OUT0', ''),
                        ('202690102', 'scc', '202690001', 'OUT0', ''),
                        ('202690103', 'SES', '202690002', 'OUT0', ''),
                        ('202690104', 'SCA', '202690002', 'OUT0', ''),
                        ('202690105', 'SEE', '202690003', 'OUT0', ''),
                        ('202690106', 'STE', '202690003', 'OUT0', ''),
                        ('202690107', 'STE', '202690005', 'OUT0', ''),
                        ('202690108', 'STE', '202690006', 'OUT0', ''),
                        ('202690109', 'UNKNOWN', '202690007', 'OUT0', ''),
                        ('202690110', NULL, '202690008', 'OUT0', ''),
                        ('202690111', 'SAD', '202690009', 'OUT0', ''),
                        ('202690112', 'STE', '202690010', 'OUT0', '');
                )SQL");
            }
            auto repository =
                std::make_shared<ssa::infra::sqlite::SqliteSsaRepository>(path, false);
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            ssa::presentation::FilterPanelViewModel filters(service);
            filters.setExcludeScaSesSte(false);
            filters.setColumnFilters({{"localizacao_codigo", "=LOC-A"}});
            auto* advanced =
                qobject_cast<ssa::presentation::FilterPanelAdvancedViewModel*>(filters.advanced());
            QVERIFY(advanced != nullptr);
            auto* text =
                qobject_cast<ssa::presentation::AdvancedTextFilterViewModel*>(advanced->text());
            auto* derivation = qobject_cast<ssa::presentation::AdvancedDerivationFilterViewModel*>(
                advanced->derivation());
            auto* macro =
                qobject_cast<ssa::presentation::AdvancedMacroFilterViewModel*>(advanced->macro());
            QVERIFY(text != nullptr);
            QVERIFY(derivation != nullptr);
            QVERIFY(macro != nullptr);
            text->setTextFilter("setor_executor", "=IEE3");
            text->setTextFilter("situacao", "=STE");
            derivation->setDerivationMode("derived");

            macro->setSelectedMacro("ssas_para_baixar");

            ssa::domain::SsaPageRequest request;
            request.columnFilters = filters.columnFilters();
            request.advancedFilters = filters.advancedFilters();
            request.excludeScaSesSte = filters.excludeScaSesSte();
            request.pageSize = 50;
            request.sort = {.columnKey = "numero_ssa", .ascending = true, .statusLast = false};
            const auto result = repository->page(request);
            QStringList numbers;
            for (const auto& record : result.rows) {
                numbers.push_back(QString::fromUtf8(record.valueOf("numero_ssa")));
            }
            // Python filter_domain_rules.py:410 and gui_filters_advanced_logic.py:523:
            // Open parents with all direct children closed, including children outside the sector.
            QCOMPARE(numbers, QStringList({"202690001", "202690002"}));
            QCOMPARE(request.advancedFilters.derivationMode,
                     ssa::domain::DerivationFilterMode::ClosedDerived);
            QCOMPARE(request.advancedFilters.textFilters.at("setor_executor"),
                     std::string("=IEE3"));
            QCOMPARE(request.columnFilters.at("localizacao_codigo"), std::string("=LOC-A"));
            QCOMPARE(text->textFilter("situacao"), QString("!=SCA,!=SCC,!=SES,!=STE"));
            QCOMPARE(derivation->derivationMode(), QString("closed"));
        }

        void baixar_macro_follows_the_filters_and_its_clear_button_removes_the_preset() {
            auto repository = std::make_shared<FilterPanelRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            ssa::presentation::FilterPanelViewModel filters(service);
            auto* advanced =
                qobject_cast<ssa::presentation::FilterPanelAdvancedViewModel*>(filters.advanced());
            QVERIFY(advanced != nullptr);
            auto* text =
                qobject_cast<ssa::presentation::AdvancedTextFilterViewModel*>(advanced->text());
            auto* derivation = qobject_cast<ssa::presentation::AdvancedDerivationFilterViewModel*>(
                advanced->derivation());
            auto* macro =
                qobject_cast<ssa::presentation::AdvancedMacroFilterViewModel*>(advanced->macro());
            QVERIFY(text != nullptr);
            QVERIFY(derivation != nullptr);
            QVERIFY(macro != nullptr);
            const QString baixar = QStringLiteral("ssas_para_baixar");

            macro->setSelectedMacro(baixar);
            QCOMPARE(macro->selectedMacro(), baixar);
            // M4: clearing every filter clears the macro too.
            filters.resetFilters();
            QCOMPARE(macro->selectedMacro(), QString());

            // Preferences (or a saved filter) carrying the Baixar filters select it again.
            ssa::ports::UserPreferencesSnapshot snapshot;
            snapshot.filters.advancedTextFilters = {{"situacao", "!SCA,!SCC,!SES,!STE"}};
            snapshot.filters.derivationMode = "closed";
            filters.applyPreferences(snapshot);
            QCOMPARE(macro->selectedMacro(), baixar);

            // M5: the macro "x" removes what Baixar wrote and keeps the other filters.
            text->setTextFilter("setor_executor", "=IEE3");
            macro->setSelectedMacro(QString());
            QCOMPARE(macro->selectedMacro(), QString());
            QCOMPARE(text->textFilter("situacao"), QString());
            QCOMPARE(derivation->derivationMode(), QStringLiteral("all"));
            QCOMPARE(text->textFilter("setor_executor"), QStringLiteral("=IEE3"));
            QVERIFY(!filters.advancedFilters().textFilters.contains("situacao"));
        }

        // Owner 2026-12-17 (P195, "1. b"): "Precisa de acao" fills the "Acao pendente" card with
        // every category; it stays selected while the card holds them all, and its "x" removes
        // only that card's filter.
        void pending_action_macro_fills_its_card_and_its_clear_button_removes_it() {
            auto repository = std::make_shared<FilterPanelRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            ssa::presentation::FilterPanelViewModel filters(service);
            auto* advanced =
                qobject_cast<ssa::presentation::FilterPanelAdvancedViewModel*>(filters.advanced());
            QVERIFY(advanced != nullptr);
            auto* text =
                qobject_cast<ssa::presentation::AdvancedTextFilterViewModel*>(advanced->text());
            auto* macro =
                qobject_cast<ssa::presentation::AdvancedMacroFilterViewModel*>(advanced->macro());
            QVERIFY(text != nullptr && macro != nullptr);
            const QString pendingAction = QStringLiteral("precisa_de_acao");
            const bool offered = std::ranges::any_of(macro->options(), [&](const QVariant& option) {
                return option.toMap().value("value").toString() == pendingAction &&
                       option.toMap().value("label").toString() ==
                           QStringLiteral("Precisa de a\u00E7\u00E3o");
            });
            QVERIFY(offered);

            text->setTextFilter("setor_executor", "=IEE3");
            macro->setSelectedMacro(pendingAction);
            QCOMPARE(macro->selectedMacro(), pendingAction);
            const auto written = text->textFilter("acao_pendente");
            QVERIFY(written.startsWith(QStringLiteral("=Aprova\u00E7\u00E3o da emiss\u00E3o,")));
            QCOMPARE(written.count(QLatin1Char('=')), 9);
            QVERIFY(written.contains(QStringLiteral("=Execu\u00E7\u00E3o atrasada")));

            // Taking one category out of the card is no longer the macro (read back from the
            // filters, as Baixar is).
            text->setTextFilter("acao_pendente", QStringLiteral("=Planejamento"));
            advanced->refreshFromState();
            QCOMPARE(macro->selectedMacro(), QString());
            macro->setSelectedMacro(pendingAction);
            QCOMPARE(text->textFilter("acao_pendente"), written);

            macro->setSelectedMacro(QString());
            QCOMPARE(text->textFilter("acao_pendente"), QString());
            QCOMPARE(text->textFilter("setor_executor"), QStringLiteral("=IEE3"));
        }

        void baixar_macro_dec02_data() {
            QTest::addColumn<QString>("fixtureRows");
            QTest::addColumn<QString>("quickSector");
            QTest::addColumn<QStringList>("expected");

            QTest::newRow("mother_without_children")
                << QString("('202691001','APV','','IEE3')") << QString() << QStringList();
            for (const auto& openStatus : {QString("SAD"), QString("APV")}) {
                QTest::newRow(qPrintable("mother_with_open_" + openStatus + "_child"))
                    << QString("('202691001','APV','','IEE3'),"
                               "('202691101','STE','202691001','IEE3'),"
                               "('202691102','%1','202691001','IEE3')")
                           .arg(openStatus)
                    << QString() << QStringList();
            }
            const QString closedChildren = ",('202691101','STE','202691001','IEE3'),"
                                           "('202691102','SES','202691001','IEE3'),"
                                           "('202691103','SCA','202691001','IEE3'),"
                                           "('202691104','SCC','202691001','IEE3')";
            QTest::newRow("sad_mother_with_four_closed_children")
                << QString("('202691001','SAD','','IEE3')") + closedChildren << QString()
                << QStringList({"202691001"});
            QTest::newRow("ste_mother_with_four_closed_children")
                << QString("('202691001','STE','','IEE3')") + closedChildren << QString()
                << QStringList();
            QTest::newRow("quick_sector_counts_open_child_in_mel4")
                << QString("('202691001','SAD','','IEE3'),"
                           "('202691101','STE','202691001','IEE3'),"
                           "('202691102','SAD','202691001','MEL4')")
                << QString("IEE3") << QStringList();
            const QString twoSectors = "('202691001','SAD','','IEE3'),"
                                       "('202691002','APV','','MEL4'),"
                                       "('202691101','STE','202691001','MEL4'),"
                                       "('202691102','SES','202691002','IEE3')";
            QTest::newRow("quick_sector_returns_only_iee3_mothers")
                << twoSectors << QString("IEE3") << QStringList({"202691001"});
            QTest::newRow("without_quick_sector_both_mothers_are_eligible")
                << twoSectors << QString() << QStringList({"202691001", "202691002"});
        }

        void baixar_macro_dec02() {
            QFETCH(QString, fixtureRows);
            QFETCH(QString, quickSector);
            QFETCH(QStringList, expected);
            QTemporaryDir temporary;
            QVERIFY(temporary.isValid());
            const auto path = ssa::qt::toFileSystemPath(temporary.path()) / "dec02.db";
            ssa::infra::sqlite::SqliteSsaImportWriter::createEmpty(
                path, ssa::domain::ColumnCatalog::schemaColumns());
            {
                ssa::infra::sqlite::SqliteConnection database(
                    path, ssa::infra::sqlite::SqliteOpenMode::ReadWrite);
                ssa::infra::sqlite::executeSqlScript(
                    database.handle(), "INSERT INTO ssa_table "
                                       "(numero_ssa,situacao,derivada_de,setor_executor) VALUES " +
                                           fixtureRows.toStdString() + ";");
            }
            auto repository =
                std::make_shared<ssa::infra::sqlite::SqliteSsaRepository>(path, false);
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            ssa::presentation::FilterPanelViewModel filters(service);
            filters.setExcludeScaSesSte(false);
            filters.setQuickSector(quickSector);
            auto* advanced =
                qobject_cast<ssa::presentation::FilterPanelAdvancedViewModel*>(filters.advanced());
            QVERIFY(advanced != nullptr);
            auto* macro =
                qobject_cast<ssa::presentation::AdvancedMacroFilterViewModel*>(advanced->macro());
            QVERIFY(macro != nullptr);
            macro->setSelectedMacro("ssas_para_baixar");

            ssa::domain::SsaPageRequest request;
            request.columnFilters = filters.columnFilters();
            request.advancedFilters = filters.advancedFilters();
            request.excludeScaSesSte = filters.excludeScaSesSte();
            request.pageSize = 50;
            request.sort = {.columnKey = "numero_ssa", .ascending = true, .statusLast = false};
            if (!quickSector.isEmpty()) {
                QCOMPARE(request.advancedFilters.textFilters.at("setor_executor"),
                         std::string("=IEE3"));
            }
            QStringList numbers;
            for (const auto& record : repository->page(request).rows) {
                numbers.push_back(QString::fromUtf8(record.valueOf("numero_ssa")));
            }
            // Python DEC-02, filter_domain_rules.py:20; full-table grouping before sector mask.
            QCOMPARE(numbers, expected);
        }

        // Owner 2026-12-14 ("voltaram os textos curtos ... Sit. Loc. Emis."): the per-column
        // filter lines carry the whole names of the details panel, not the table headers.
        void column_filter_lines_carry_the_whole_column_names() {
            ssa::presentation::filterpanel::FilterPanelState state;
            const ssa::presentation::ColumnFilterViewModel columns(state);
            QHash<QString, QString> labels;
            for (const auto& row : columns.rows()) {
                const auto map = row.toMap();
                labels.insert(map.value("key").toString(), map.value("label").toString());
            }
            QCOMPARE(labels.value("situacao"), QString::fromUtf8("Situa\xC3\xA7\xC3\xA3o"));
            QCOMPARE(labels.value("localizacao_codigo"),
                     QString::fromUtf8("Localiza\xC3\xA7\xC3\xA3o"));
            QCOMPARE(labels.value("setor_emissor"), QString::fromUtf8("Emiss\xC3\xA3o"));
            QCOMPARE(labels.value("derivada_de"), QStringLiteral("Derivada da SSA"));
            QCOMPARE(labels.value("numero_ssa"), QStringLiteral("No SSA"));
        }

        void reprogramming_filter_accepts_zero() {
            ssa::presentation::filterpanel::FilterPanelState state;

            state.advanced().setReprogrammingValues("0,2,-1");

            QCOMPARE(state.advanced().filters().reprogrammingValues, std::vector<int>({0, 2}));
            QVERIFY(state.advanced().hasFilterForColumn("num_reprogramacoes"));
        }

        void advanced_week_state_rejects_invalid_year_and_week_inputs() {
            ssa::presentation::filterpanel::FilterPanelAdvancedState state;
            ssa::presentation::AdvancedWeekFilterViewModel week(
                state, {"semana_programada", "semana_cadastro", "semana_executada"});
            QSignalSpy changedSpy(&week, &ssa::presentation::AdvancedWeekFilterViewModel::changed);

            week.setIssueYearFilter("2");
            week.setExecutionYearFilter("3000");
            week.setWeekFilter("54");

            QCOMPARE(week.issueYearFilter(), QString());
            QCOMPARE(week.executionYearFilter(), QString());
            QCOMPARE(week.weekFilter(), QString());
            QCOMPARE(changedSpy.count(), 0);
            QVERIFY(!state.filters().issueYear.has_value());
            QVERIFY(!state.filters().executionYear.has_value());
            QVERIFY(!state.filters().week.has_value());

            week.setIssueYearFilter("1900");
            week.setExecutionYearFilter("2999");
            week.setWeekFilter("53");

            QCOMPARE(state.filters().issueYear, std::optional<int>{1900});
            QCOMPARE(state.filters().executionYear, std::optional<int>{2999});
            QCOMPARE(state.filters().week, std::optional<int>{53});
            QCOMPARE(changedSpy.count(), 3);
        }

        void sector_selector_marks_multiple_executor_selections() {
            auto repository = std::make_shared<FilterPanelRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            ssa::presentation::FilterPanelViewModel filters(service);
            auto* advanced =
                qobject_cast<ssa::presentation::FilterPanelAdvancedViewModel*>(filters.advanced());
            auto* sector =
                qobject_cast<ssa::presentation::FilterPanelSectorViewModel*>(filters.sector());
            QVERIFY(advanced != nullptr);
            auto* text =
                qobject_cast<ssa::presentation::AdvancedTextFilterViewModel*>(advanced->text());
            QVERIFY(text != nullptr);
            QVERIFY(sector != nullptr);

            text->setTextFilter("setor_executor", "=IEE3,=IEE1");

            QVERIFY(sector->hasMultipleSectorSelections());
            QCOMPARE(sector->quickSector(), QString());
            QCOMPARE(sector->selectedSectors(), QStringList({"IEE3", "IEE1"}));

            text->setTextFilter("setor_executor", "=IEE3");

            QVERIFY(!sector->hasMultipleSectorSelections());
            QCOMPARE(sector->quickSector(), QString("IEE3"));
        }

        void sector_selector_matches_a_lowercase_option_once() {
            auto repository = std::make_shared<FilterPanelRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            ssa::presentation::FilterPanelViewModel filters(service);
            auto* sector =
                qobject_cast<ssa::presentation::FilterPanelSectorViewModel*>(filters.sector());
            QVERIFY(sector != nullptr);

            // P114: the shortcut is stored upper case; the database option keeps its own case.
            sector->setOptions({"smin", "MEG2"});
            sector->setQuickSector("smin");

            QCOMPARE(sector->quickSector(), QString("SMIN"));
            QCOMPARE(sector->selectorValues(), (QStringList{"", "smin", "MEG2"}));
            QCOMPARE(sector->selectorIndex(), 1);
        }

        void clear_status_shortcuts_removes_shortcut_exclusions() {
            auto repository = std::make_shared<FilterPanelRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            ssa::presentation::FilterPanelViewModel filters(service);
            auto* advanced =
                qobject_cast<ssa::presentation::FilterPanelAdvancedViewModel*>(filters.advanced());
            QVERIFY(advanced != nullptr);
            auto* text =
                qobject_cast<ssa::presentation::AdvancedTextFilterViewModel*>(advanced->text());
            QVERIFY(text != nullptr);

            text->setTextFilter("situacao", "=APV,!STE");

            QVERIFY(filters.statusShortcutSelected("APV"));
            QVERIFY(!filters.statusShortcutSelected("STE"));

            filters.clearStatusShortcuts();

            QCOMPARE(text->textFilter("situacao"), QString(""));
            QVERIFY(!filters.columnFilters().contains("situacao"));
            QVERIFY(!filters.statusShortcutSelected("APV"));
            QVERIFY(!filters.statusShortcutSelected("STE"));
        }
    };

} // namespace

QTEST_GUILESS_MAIN(FilterPanelSmokeTest)

#include "FilterPanelSmokeTest.moc"
