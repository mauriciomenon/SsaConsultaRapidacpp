// Implementation of AdvancedMacroFilterViewModel: macro presets and the async executed-SSA report.
#include "presentation/AdvancedMacroFilterViewModel.h"

#include "domain/ColumnCatalog.h"
#include "domain/PendingAction.h"
#include "domain/SsaDerivationMode.h"
#include "domain/SsaTypes.h"
#include "domain/TextFilterToken.h"
#include "presentation/AdvancedWeekFilterViewModel.h"
#include "presentation/AsyncOperationErrorLog.h"

#include <QDate>
#include <QStringList>
#include <QVariantMap>
#include <QtConcurrentRun>

#include <algorithm>
#include <map>
#include <optional>
#include <set>
#include <system_error>
#include <utility>

namespace ssa::presentation {

    namespace {
        constexpr auto kGraph = "ssas_executadas_grafico";
        constexpr auto kBaixar = "ssas_para_baixar";
        constexpr auto kExecutadasSetor = "ssas_executadas_setor";
        constexpr auto kExecutadasDivisao = "ssas_executadas_divisao";
        // Owner 2026-12-17 (P195, "1. b"): every SSA that needs an action, by the "Acao
        // pendente" card; it stays selected while the card holds every category, as Baixar.
        constexpr auto kPrecisaAcao = "precisa_de_acao";

        QString pendingActionKey() {
            return QString::fromUtf8(domain::kPendingActionColumnKey);
        }

        // "=Aprovacao da emissao,=Planejamento,...": the card's "igual a" terms, one per category.
        QString pendingActionFilterExpression() {
            QStringList terms;
            for (const auto& category : domain::kPendingActionCategories) {
                terms.push_back(QLatin1Char('=') +
                                QString::fromUtf8(category.label.data(),
                                                  static_cast<qsizetype>(category.label.size())));
            }
            return terms.join(QLatin1Char(','));
        }

        // Execution weeks (semana_executada only) the report counts. Analytics restricts
        // Executed rows by STE/SES membership and this range, so the macro report never loads
        // the full table just to filter it in memory. The label names the period on the card
        // and the chart, so the report never claims a period it did not use.
        struct ReportPeriod {
            std::optional<int> start;
            std::optional<int> end;
            QString label;
        };

        // The month of the current ISO week (the month of its Thursday, as the analytics month
        // grain), from its first ISO week up to the current week: no week of the previous month
        // and no future week while the month is still running.
        ReportPeriod currentMonthPeriod(const QDate& today) {
            constexpr int kThursday = 4;
            const QDate thursday = today.addDays(kThursday - today.dayOfWeek());
            const QDate firstDay(thursday.year(), thursday.month(), 1);
            const QDate firstThursday =
                firstDay.addDays((kThursday - firstDay.dayOfWeek() + 7) % 7);
            return {AdvancedWeekFilterViewModel::isoYearWeek(firstThursday),
                    AdvancedWeekFilterViewModel::isoYearWeek(today),
                    QObject::tr("M\xC3\xAAs atual")};
        }

        ReportPeriod reportPeriod(const MacroReportPeriod choice,
                                  const domain::AdvancedFilterSpec& filters, const QDate& today) {
            switch (choice) {
            case MacroReportPeriod::Week: {
                const int week = AdvancedWeekFilterViewModel::isoYearWeek(today);
                return {week, week, QObject::tr("Semana %1").arg(week)};
            }
            case MacroReportPeriod::Month:
                return currentMonthPeriod(today);
            case MacroReportPeriod::Year: {
                const int isoYear =
                    AdvancedWeekFilterViewModel::isoYearWeek(today) / domain::kYearWeekMultiplier;
                // December 28 always falls in the last ISO week of its year (52 or 53).
                const int lastWeek = QDate(isoYear, 12, 28).weekNumber();
                const int base = isoYear * domain::kYearWeekMultiplier;
                return {base + 1, base + lastWeek, QObject::tr("Ano %1").arg(isoYear)};
            }
            case MacroReportPeriod::Panel:
                break;
            }
            const auto& start = filters.executionWeekStart;
            const auto& end = filters.executionWeekEnd;
            if (!start && !end) {
                return currentMonthPeriod(today);
            }
            const QString range = start && end ? QStringLiteral("%1-%2").arg(*start).arg(*end)
                                  : start      ? QObject::tr("desde %1").arg(*start)
                                               : QObject::tr("at\xC3\xA9 %1").arg(*end);
            return {start, end, QObject::tr("Execu\xC3\xA7\xC3\xA3o %1").arg(range)};
        }

        QVariantMap reportRowMap(const application::ExecutadasReportRow& row) {
            return QVariantMap{{"group", QString::fromStdString(row.group)},
                               {"week", QString::fromStdString(row.week)},
                               {"person", QString::fromStdString(row.person)},
                               {"count", row.count}};
        }

        QString chartWeek(const std::string& value) {
            return QString::fromStdString(value);
        }

        QVariantMap reportChartMap(const std::vector<application::ExecutadasReportRow>& rows,
                                   const QString& subtitle) {
            std::set<QString> categories;
            std::set<QString> groups;
            for (const auto& row : rows) {
                categories.insert(chartWeek(row.week));
                groups.insert(QString::fromStdString(row.group));
            }

            const bool includeGroup = groups.size() > 1;
            std::map<QString, std::map<QString, int>> counts;
            for (const auto& row : rows) {
                const QString group = QString::fromStdString(row.group);
                const QString person = QString::fromStdString(row.person);
                const QString name = includeGroup ? group + QStringLiteral(" / ") + person : person;
                counts[name][chartWeek(row.week)] += row.count;
            }

            QStringList categoryList;
            for (const auto& category : categories) {
                categoryList.push_back(category);
            }
            QVariantList series;
            for (const auto& [name, valuesByCategory] : counts) {
                QVariantList values;
                int total = 0;
                for (const auto& category : categoryList) {
                    const auto found = valuesByCategory.find(category);
                    const int value = found == valuesByCategory.end() ? 0 : found->second;
                    values.push_back(value);
                    total += value;
                }
                series.push_back(QVariantMap{{QStringLiteral("name"), name},
                                             {QStringLiteral("values"), values},
                                             {QStringLiteral("trendValues"), QVariantList{}},
                                             {QStringLiteral("total"), total}});
            }
            return {{QStringLiteral("categories"), categoryList},
                    {QStringLiteral("series"), series},
                    {QStringLiteral("subtitle"), subtitle},
                    {QStringLiteral("qualityText"), QString{}},
                    {QStringLiteral("available"), true}};
        }

        // M2: the filters of the grid on screen (search included), without its page, sort and
        // columns; M3: the execution weeks are the report period (open ends stay open, as in the
        // grid; SqlQueryBuilder bounds them).
        domain::SsaPageRequest reportRequestFor(const domain::SsaPageRequest& shown,
                                                const ReportPeriod& period) {
            domain::SsaPageRequest request;
            request.visibleColumns = {"numero_ssa", "setor_executor", "semana_executada",
                                      "responsavel_execucao"};
            request.searchText = shown.searchText;
            request.quickSector = shown.quickSector;
            request.excludeScaSesSte = shown.excludeScaSesSte;
            request.columnFilters = shown.columnFilters;
            request.advancedFilters = shown.advancedFilters;
            request.advancedFilters.executionWeekStart = period.start;
            request.advancedFilters.executionWeekEnd = period.end;
            request.pageSize = 0;
            return request;
        }
    } // namespace

    AdvancedMacroFilterViewModel::AdvancedMacroFilterViewModel(
        filterpanel::FilterPanelAdvancedState& advancedState,
        const filterpanel::FilterPanelState& filterState,
        std::shared_ptr<ports::IExecutadasReportPort> reportPort, QObject* parent,
        CurrentDate currentDate)
        : QObject(parent), advancedState_(advancedState), filterState_(filterState),
          reportService_(
              std::make_shared<application::SsaExecutadasReportService>(std::move(reportPort))),
          currentDate_(std::move(currentDate)),
          options_{
              QVariantMap{{"label", tr("Gr\xC3\xA1"
                                       "fico SSA Executadas")},
                          {"value", QString::fromLatin1(kGraph)}},
              QVariantMap{{"label", tr("Baixar")}, {"value", QString::fromLatin1(kBaixar)}},
              QVariantMap{{"label", tr("SSA Executadas Setor")},
                          {"value", QString::fromLatin1(kExecutadasSetor)}},
              QVariantMap{{"label", tr("SSA Executadas Divis\xC3\xA3o")},
                          {"value", QString::fromLatin1(kExecutadasDivisao)}},
              QVariantMap{{"label", tr("Precisa de a\xC3\xA7\xC3\xA3o")},
                          {"value", QString::fromLatin1(kPrecisaAcao)}},
          } {}

    AdvancedMacroFilterViewModel::~AdvancedMacroFilterViewModel() {
        shuttingDown_ = true;
        for (const auto& operation : reportOperations_) {
            disconnect(&operation->watcher, nullptr, this, nullptr);
        }
        stopReportOperations();
    }

    const QVariantList& AdvancedMacroFilterViewModel::options() const {
        return options_;
    }

    const QString& AdvancedMacroFilterViewModel::selectedMacro() const {
        return selectedMacro_;
    }

    void AdvancedMacroFilterViewModel::setSelectedMacro(const QString& value) {
        const auto normalized = value.trimmed();
        // Baixar and Precisa de acao stay selected after they apply, so a repeated pick must
        // reapply them.
        const bool staysSelected = normalized == QString::fromLatin1(kBaixar) ||
                                   normalized == QString::fromLatin1(kPrecisaAcao);
        if (selectedMacro_ == normalized && !staysSelected) {
            return;
        }
        selectedMacro_ = normalized;
        emit changed();
        if (staysSelected) {
            stopReportOperations();
            if (selectedMacro_ == QString::fromLatin1(kBaixar)) {
                applyBaixarPreset();
            } else {
                advancedState_.setTextFilter(pendingActionKey(), pendingActionFilterExpression());
            }
            clearReport();
            emit filterStateChanged();
            emit reportChanged();
        } else if (selectedMacro_ == QString::fromLatin1(kGraph)) {
            buildExecutadasReport(QString::fromLatin1(kExecutadasSetor), true);
            selectedMacro_.clear();
            emit changed();
        } else if (selectedMacro_ == QString::fromLatin1(kExecutadasSetor) ||
                   selectedMacro_ == QString::fromLatin1(kExecutadasDivisao)) {
            buildExecutadasReport(selectedMacro_, false);
            selectedMacro_.clear();
            emit changed();
        } else {
            stopReportOperations();
            latestReportOperationId_ = 0;
            clearReport();
            // Clearing the macro removes what Baixar or Precisa de acao wrote, like the "x" of the
            // other cards.
            const bool baixar = baixarPresetActive();
            const bool pendingAction = pendingActionPresetActive();
            if (baixar) {
                advancedState_.removeTextFilter(statusKey());
                advancedState_.setDerivationMode(QString::fromUtf8(
                    domain::derivationModeKey(domain::DerivationFilterMode::All)));
            }
            if (pendingAction) {
                advancedState_.removeTextFilter(pendingActionKey());
            }
            if (baixar || pendingAction) {
                emit filterStateChanged();
            }
            emit reportChanged();
        }
    }

    const QString& AdvancedMacroFilterViewModel::reportTitle() const {
        return reportTitle_;
    }

    QString AdvancedMacroFilterViewModel::reportText() const {
        return reportStale_ ? tr("Desatualizado") : reportText_;
    }

    bool AdvancedMacroFilterViewModel::reportStale() const {
        return reportStale_;
    }

    void AdvancedMacroFilterViewModel::setShownRequestSource(ShownRequest source) {
        shownRequestSource_ = std::move(source);
    }

    void AdvancedMacroFilterViewModel::checkReportFreshness() {
        if (!reportRequest_ || reportStale_) {
            return;
        }
        const auto shown = shownRequest();
        if (reportRequestFor(shown, reportPeriod(reportPeriod_, shown.advancedFilters,
                                                 currentDate_())) == *reportRequest_) {
            return;
        }
        reportStale_ = true;
        emit reportChanged();
    }

    void AdvancedMacroFilterViewModel::showReportPeriod(const QString& period) {
        static const std::map<QString, MacroReportPeriod> periods{
            {QStringLiteral("semana"), MacroReportPeriod::Week},
            {QStringLiteral("mes"), MacroReportPeriod::Month},
            {QStringLiteral("ano"), MacroReportPeriod::Year}};
        const auto found = periods.find(period);
        if (found == periods.end() || reportMacro_.isEmpty()) {
            qWarning() << "AdvancedMacroFilterViewModel::showReportPeriod ignored" << period
                       << "for macro" << reportMacro_;
            return;
        }
        buildExecutadasReport(reportMacro_, reportGraphOnly_, found->second);
    }

    domain::SsaPageRequest AdvancedMacroFilterViewModel::shownRequest() const {
        if (shownRequestSource_) {
            return shownRequestSource_();
        }
        domain::SsaPageRequest shown;
        shown.quickSector = filterState_.quickSector().trimmed().toStdString();
        shown.excludeScaSesSte = filterState_.excludeScaSesSte();
        shown.columnFilters = filterState_.columnFilters();
        shown.advancedFilters = filterState_.advancedFilters();
        return shown;
    }

    const QVariantList& AdvancedMacroFilterViewModel::reportRows() const {
        return reportRows_;
    }

    const QVariantMap& AdvancedMacroFilterViewModel::reportChart() const {
        return reportChart_;
    }

    bool AdvancedMacroFilterViewModel::reportGraphOnly() const {
        return reportGraphOnly_;
    }

    bool AdvancedMacroFilterViewModel::reportLoading() const {
        return reportLoading_;
    }

    const QString& AdvancedMacroFilterViewModel::reportError() const {
        return reportError_;
    }

    bool AdvancedMacroFilterViewModel::hasActiveOperations() const {
        return std::ranges::any_of(reportOperations_,
                                   [](const auto& operation) { return !operation->completed; });
    }

    void AdvancedMacroFilterViewModel::cancel() const {
        stopReportOperations();
    }

    // Baixar and Precisa de acao are the macros that stay selected; they are read back from the
    // filters, so clear, undo, saved filters and preferences move the combo with them.
    void AdvancedMacroFilterViewModel::refreshFromState() {
        const auto derived = baixarPresetActive()          ? QString::fromLatin1(kBaixar)
                             : pendingActionPresetActive() ? QString::fromLatin1(kPrecisaAcao)
                                                           : QString{};
        if (selectedMacro_ == derived) {
            return;
        }
        selectedMacro_ = derived;
        emit changed();
    }

    QString AdvancedMacroFilterViewModel::statusKey() {
        return QString::fromUtf8(domain::ColumnCatalog::statusColumnKey());
    }

    // Compared as parsed terms: "!SCA" (written before M6, still in saved filters and
    // preferences) and "!=SCA" are the same "diferente de" term.
    bool AdvancedMacroFilterViewModel::baixarPresetActive() const {
        return domain::sameTextFilterTokens(
                   domain::parseTextFilterTokens(
                       advancedState_.textFilter(statusKey()).toStdString()),
                   domain::parseTextFilterTokens(
                       domain::ColumnCatalog::downloadableStatusFilterExpression())) &&
               advancedState_.derivationMode() == QString::fromUtf8(domain::derivationModeKey(
                                                      domain::DerivationFilterMode::ClosedDerived));
    }

    bool AdvancedMacroFilterViewModel::pendingActionPresetActive() const {
        return domain::sameTextFilterTokens(
            domain::parseTextFilterTokens(
                advancedState_.textFilter(pendingActionKey()).toStdString()),
            domain::parseTextFilterTokens(pendingActionFilterExpression().toStdString()));
    }

    void AdvancedMacroFilterViewModel::applyBaixarPreset() {
        advancedState_.setTextFilter(
            statusKey(),
            QString::fromUtf8(domain::ColumnCatalog::downloadableStatusFilterExpression()));
        advancedState_.setDerivationMode(QString::fromUtf8(
            domain::derivationModeKey(domain::DerivationFilterMode::ClosedDerived)));
    }

    void AdvancedMacroFilterViewModel::buildExecutadasReport(const QString& value,
                                                             const bool graphOnly,
                                                             const MacroReportPeriod period) try {
        const bool byDivision = value == QString::fromLatin1(kExecutadasDivisao);
        stopReportOperations();
        reportTitle_ = graphOnly    ? tr("SSA Executadas por Setor")
                       : byDivision ? tr("SSA Executadas Divis\xC3\xA3o")
                                    : tr("SSA Executadas Setor");
        reportText_.clear();
        reportRows_.clear();
        reportChart_.clear();
        reportError_.clear();
        reportLoading_ = true;
        reportGraphOnly_ = graphOnly;
        reportMacro_ = value;
        reportPeriod_ = period;

        const auto shown = shownRequest();
        auto weeks = reportPeriod(period, shown.advancedFilters, currentDate_());
        auto request = reportRequestFor(shown, weeks);
        reportRequest_ = request;
        reportStale_ = false;
        auto operation = std::make_unique<ReportOperation>();
        operation->id = ++nextReportOperationId_;
        operation->byDivision = byDivision;
        operation->periodLabel = std::move(weeks.label);
        operation->state = std::make_shared<ReportTaskState>();
        const auto operationId = operation->id;
        const auto service = reportService_;
        const auto state = operation->state;
        const auto stopToken = operation->stopSource.get_token();
        connect(&operation->watcher, &QFutureWatcher<void>::finished, this,
                [this, operationId] { finishExecutadasReport(operationId); });
        auto* watcher = &operation->watcher;
        latestReportOperationId_ = operationId;
        reportOperations_.push_back(std::move(operation));
        emit activeOperationsChanged();
        emit reportChanged();

        watcher->setFuture(QtConcurrent::run(
            [service, request = std::move(request), byDivision, stopToken, state] {
                try {
                    auto result = service->buildExecutadasReport(request, byDivision, stopToken);
                    std::scoped_lock lock(state->mutex);
                    state->result = std::move(result);
                    state->canceled = stopToken.stop_requested();
                } catch (...) {
                    const auto error = std::current_exception();
                    std::scoped_lock lock(state->mutex);
                    if (isCancellation(error)) {
                        state->canceled = true;
                    } else {
                        state->error = error;
                        logAsyncOperationError("Macro report failed:", error);
                    }
                }
            }));
    } catch (const std::exception& error) {
        qWarning() << "AdvancedMacroFilterViewModel::buildExecutadasReport" << value
                   << error.what();
        reportLoading_ = false;
        reportError_ = QStringLiteral("Falha ao preparar relat\u00F3rio");
        reportText_ = reportError_;
        emit reportChanged();
    } catch (...) {
        qWarning() << "AdvancedMacroFilterViewModel::buildExecutadasReport" << value
                   << "unknown error";
        reportLoading_ = false;
        reportError_ = QStringLiteral("Falha interna ao preparar relat\u00F3rio");
        reportText_ = reportError_;
        emit reportChanged();
    }

    void AdvancedMacroFilterViewModel::finishExecutadasReport(const std::uint64_t operationId) {
        const auto found =
            std::ranges::find_if(reportOperations_, [operationId](const auto& operation) {
                return operation->id == operationId;
            });
        if (found == reportOperations_.end()) {
            return;
        }
        auto& operation = **found;
        operation.completed = true;
        emit activeOperationsChanged();
        if (!shuttingDown_ && operation.id == latestReportOperationId_) {
            std::optional<application::ExecutadasReportResult> result = std::nullopt;
            std::exception_ptr error;
            bool canceled = false;
            {
                std::scoped_lock lock(operation.state->mutex);
                result = std::move(operation.state->result);
                error = operation.state->error;
                canceled = operation.state->canceled || operation.stopSource.stop_requested();
            }
            reportLoading_ = false;
            reportError_.clear();
            if (!canceled && error) {
                try {
                    std::rethrow_exception(error);
                } catch (const std::exception& exception) {
                    reportError_ = QString::fromUtf8(exception.what());
                } catch (...) {
                    reportError_ = tr("Falha interna ao gerar relat\xC3\xB3rio");
                }
            } else if (!canceled && result) {
                if (!result->ok) {
                    reportError_ = QString::fromStdString(result->error);
                    qWarning().noquote() << "Macro report failed:" << reportError_;
                } else {
                    reportChart_ = reportChartMap(result->rows, operation.periodLabel);
                    reportRows_.reserve(static_cast<int>(result->rows.size()));
                    for (const auto& row : result->rows) {
                        reportRows_.push_back(reportRowMap(row));
                    }
                }
            }
            if (!canceled) {
                if (!reportError_.isEmpty()) {
                    reportText_ = reportError_;
                } else {
                    // The card shows only the period; the table and the chart carry the counts.
                    reportText_ = reportRows_.empty()
                                      ? tr("Nenhuma SSA: %1").arg(operation.periodLabel)
                                      : operation.periodLabel;
                }
            }
            emit reportChanged();
        }
        QMetaObject::invokeMethod(this, [this] { pruneCompletedReports(); }, Qt::QueuedConnection);
    }

    void AdvancedMacroFilterViewModel::stopReportOperations() const {
        for (const auto& operation : reportOperations_) {
            if (!operation->completed) {
                operation->stopSource.request_stop();
                operation->watcher.cancel();
            }
        }
    }

    void AdvancedMacroFilterViewModel::pruneCompletedReports() {
        std::erase_if(reportOperations_,
                      [](const auto& operation) { return operation->completed; });
    }

    void AdvancedMacroFilterViewModel::clearReport() {
        reportTitle_.clear();
        reportText_.clear();
        reportRows_.clear();
        reportChart_.clear();
        reportError_.clear();
        reportLoading_ = false;
        reportGraphOnly_ = false;
        reportRequest_.reset();
        reportStale_ = false;
        reportMacro_.clear();
        reportPeriod_ = MacroReportPeriod::Panel;
    }

} // namespace ssa::presentation
