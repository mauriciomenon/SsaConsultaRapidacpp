// Implementation of ActivityAnalyticsViewModel: selection parsing, chart maps and async requests.
#include "presentation/ActivityAnalyticsViewModel.h"

#include "presentation/AsyncOperationErrorLog.h"

#include "application/ActivityAnalyticsChartModelBuilder.h"
#include "diagnostics/StartupTrace.h"
#include "domain/ActivityAnalyticsTypes.h"
#include "domain/ColumnCatalog.h"
#include "domain/SamOrganizationalUnits.h"
#include "domain/SsaTypes.h"
#include "presentation/BackgroundTask.h"
#include "qt/FilesystemPath.h"
#include "qt/StringList.h"

#include <QDate>
#include <QDebug>
#include <QMetaObject>
#include <QMetaType>
#include <QStringList>
#include <QThreadPool>
#include <QtConcurrentRun>

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <limits>
#include <numeric>
#include <ranges>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <utility>

namespace ssa::presentation {

    namespace {

        // A save supersedes a pending load: the loaded value would overwrite the saved one.
        constexpr std::size_t slotOf(const ActivityAnalyticsViewModel::RequestKind kind) noexcept {
            using Kind = ActivityAnalyticsViewModel::RequestKind;
            return static_cast<std::size_t>(
                kind == Kind::WarningWindowSave ? Kind::WarningWindowLoad : kind);
        }

        QString requestStatusText(const ActivityAnalyticsViewModel::RequestStatus status) {
            using Status = ActivityAnalyticsViewModel::RequestStatus;
            switch (status) {
            case Status::Idle:
                return QStringLiteral("idle");
            case Status::Loading:
                return QStringLiteral("loading");
            case Status::Ready:
                return QStringLiteral("ready");
            case Status::Failed:
                return QStringLiteral("failed");
            case Status::Canceled:
                return QStringLiteral("canceled");
            }
            return QStringLiteral("idle");
        }

        QVariant optionalInt(const std::optional<int>& value) {
            return value ? QVariant{*value} : QVariant{};
        }

        QVariant optionalDouble(const std::optional<double>& value) {
            return value ? QVariant{*value} : QVariant{};
        }

        // Selection of the period picker: the month it names and the weeks it covers.
        QVariantMap selectionMap(const QVariant& year, const QVariant& month,
                                 const domain::AnalyticsPeriod& period) {
            return {{QStringLiteral("year"), year},
                    {QStringLiteral("month"), month},
                    {QStringLiteral("firstYear"), period.first.year},
                    {QStringLiteral("firstWeek"), period.first.week},
                    {QStringLiteral("lastYear"), period.last.year},
                    {QStringLiteral("lastWeek"), period.last.week}};
        }

        QVariantMap calendarMonthMap(const int year, const int month) {
            return selectionMap(year, month, domain::calendarMonthPeriod(year, month));
        }

        QVariantMap isoReferenceMonthMap(const int year, const int month) {
            return selectionMap(year, month, domain::isoReferenceMonthPeriod(year, month));
        }

        struct CurrentIsoWeek {
            domain::IsoWeek week;
            domain::IsoReferenceMonth month;
        };

        // The ISO week of today and the reference month that holds it.
        std::optional<CurrentIsoWeek> currentIsoWeek() {
            const auto week =
                domain::isoWeekForDate(QDate::currentDate().toString(Qt::ISODate).toStdString());
            if (!week.has_value()) {
                return std::nullopt;
            }
            const auto month = domain::isoReferenceMonthParts(*week);
            if (!month.has_value()) {
                return std::nullopt;
            }
            return CurrentIsoWeek{*week, *month};
        }

        std::pair<int, int> previousMonth(const int year, const int month) {
            if (month == 1) {
                return {year - 1, 12};
            }
            return {year, month - 1};
        }

        // The text of the screen for a domain::analytics_reason or the range of the warning
        // window; empty for any other text.
        QString knownReasonText(const std::string_view reason) {
            namespace reasons = domain::analytics_reason;
            struct ReasonText {
                std::string_view reason;
                QStringView text;
            };
            static constexpr std::array kTexts{
                ReasonText{reasons::kPartialAttentionIncomplete,
                           u"fonte completa de aten\u00E7\u00E3o parcial n\u00E3o dispon\u00EDvel"},
                ReasonText{reasons::kSnapshotIncomplete, u"captura anal\u00EDtica incompleta"},
                ReasonText{reasons::kSnapshotHistoryMissing,
                           u"hist\u00F3rico de capturas indispon\u00EDvel"},
                ReasonText{reasons::kResultIncomplete, u"resultado anal\u00EDtico incompleto"},
                ReasonText{reasons::kWarningWindowMissing,
                           u"informe a janela de alerta para analisar prazos"},
                // Design choice 2026-12-24, not asked to the owner: the texts below. They were
                // shown in English.
                ReasonText{reasons::kSchemaMissing,
                           u"dados das an\u00E1lises ainda n\u00E3o preparados"},
                ReasonText{reasons::kMetadataMissing,
                           u"dados das an\u00E1lises ainda n\u00E3o preparados"},
                ReasonText{reasons::kSchemaIncompatible,
                           u"dados das an\u00E1lises gravados por outra vers\u00E3o do programa"},
                ReasonText{reasons::kPeriodInvalid, u"o per\u00EDodo n\u00E3o \u00E9 v\u00E1lido"},
                ReasonText{reasons::kPeopleMissing,
                           u"escolha ao menos uma pessoa para separar por pessoa"},
                ReasonText{reasons::kStatesNotSupported,
                           u"o filtro de situa\u00E7\u00E3o s\u00F3 vale para SSAs cadastradas, "
                           u"executadas e emitidas"},
                ReasonText{domain::kWarningWindowRangeError,
                           u"a janela de alerta vai de 0 a 365 dias"},
            };
            const auto found = std::ranges::find(kTexts, reason, &ReasonText::reason);
            return found == kTexts.end() ? QString{} : found->text.toString();
        }

        // A reason without a text here came from the analytics file: it is shown as it is.
        QString reasonText(const std::string& reason) {
            const auto known = knownReasonText(reason);
            return known.isEmpty() ? QString::fromStdString(reason) : known;
        }

        // AnalyticsChartModel::qualityNote in the words of the screen, part by part.
        QString qualityNoteText(const std::string& note) {
            const QLatin1StringView separator{application::kQualityNoteSeparator};
            const QLatin1StringView excluded{application::kExcludedNote};
            const QLatin1StringView stale{application::kStaleNote};
            auto parts = QString::fromStdString(note).split(separator);
            for (auto& part : parts) {
                if (part.startsWith(excluded)) {
                    part = QStringLiteral("Itens fora do denominador: %1")
                               .arg(part.sliced(excluded.size()));
                } else if (part.startsWith(stale)) {
                    part = QStringLiteral("Captura atrasada em %1 semana(s)")
                               .arg(part.sliced(stale.size()));
                } else {
                    part = reasonText(part.toStdString());
                }
            }
            return parts.join(separator);
        }

        QVariantMap seriesMetadataMap(const domain::AnalyticsSeriesResult& series,
                                      const domain::AnalyticsMetric metric) {
            return {
                {QStringLiteral("metric"), static_cast<int>(metric)},
                {QStringLiteral("sourceRevision"), QString::fromStdString(series.sourceRevision)},
                {QStringLiteral("observedIsoYearWeek"), optionalInt(series.observedIsoYearWeek)},
                {QStringLiteral("excludedForDataQuality"),
                 QVariant::fromValue<qlonglong>(series.excludedForDataQuality)},
                {QStringLiteral("complete"), series.complete},
                {QStringLiteral("available"), series.available()},
                {QStringLiteral("unavailableReason"), reasonText(series.unavailableReason)}};
        }

        QVariantList optionalValues(const std::vector<std::optional<double>>& values) {
            QVariantList result;
            result.reserve(static_cast<qsizetype>(values.size()));
            std::ranges::transform(values, std::back_inserter(result), optionalDouble);
            return result;
        }

        QVariantMap chartReadySeriesMap(const domain::AnalyticsSeriesResult& result,
                                        const domain::AnalyticsMetric metric,
                                        const application::AnalyticsChartModel& chart) {
            auto model = seriesMetadataMap(result, metric);
            model.insert(QStringLiteral("categories"), qt::toQStringList(chart.categories));
            QVariantList series;
            series.reserve(static_cast<qsizetype>(chart.series.size()));
            QVariantList allTrends;
            allTrends.reserve(static_cast<qsizetype>(chart.series.size()));
            for (const auto& chartSeries : chart.series) {
                const auto trends = optionalValues(chartSeries.trendValues);
                series.push_back(QVariantMap{
                    {QStringLiteral("name"), QString::fromStdString(chartSeries.name)},
                    {QStringLiteral("tag"), QString::fromStdString(chartSeries.tag)},
                    {QStringLiteral("values"), optionalValues(chartSeries.values)},
                    {QStringLiteral("trendValues"), trends},
                    {QStringLiteral("total"), optionalDouble(chartSeries.total)},
                });
                allTrends.push_back(trends);
            }
            model.insert(QStringLiteral("series"), series);
            model.insert(QStringLiteral("trendValues"),
                         chart.series.size() == 1 ? allTrends.value(0) : QVariant{allTrends});
            model.insert(QStringLiteral("total"), optionalDouble(chart.total));
            model.insert(QStringLiteral("subtitle"), QString::fromStdString(chart.subtitle));
            model.insert(QStringLiteral("qualityText"), qualityNoteText(chart.qualityNote));
            model.insert(QStringLiteral("percentage"), chart.percentage);
            model.insert(QStringLiteral("gapsAreNoOccurrence"), chart.gapsAreNoOccurrence);
            return model;
        }

        QVariantMap dimensionMap(const domain::AnalyticsDimensionValues& values) {
            return {{QStringLiteral("divisions"), qt::toQStringList(values.divisions)},
                    {QStringLiteral("sectors"), qt::toQStringList(values.sectors)},
                    {QStringLiteral("people"), qt::toQStringList(values.people)}};
        }

        QString stringViewText(const std::string_view value) {
            return QString::fromLatin1(value.data(), static_cast<qsizetype>(value.size()));
        }

        QVariantList
        availabilityList(const std::vector<domain::AnalyticsMetricAvailability>& values) {
            QVariantList result;
            result.reserve(static_cast<qsizetype>(values.size()));
            std::ranges::transform(
                values, std::back_inserter(result),
                [](const domain::AnalyticsMetricAvailability& value) -> QVariant {
                    return QVariantMap{
                        {QStringLiteral("metric"), static_cast<int>(value.metric)},
                        {QStringLiteral("firstIsoYearWeek"), optionalInt(value.firstIsoYearWeek)},
                        {QStringLiteral("lastIsoYearWeek"), optionalInt(value.lastIsoYearWeek)},
                        {QStringLiteral("available"), value.available},
                        {QStringLiteral("reason"), QString::fromStdString(value.reason)}};
                });
            return result;
        }

        QVariantMap dashboardMap(const application::ActivityAnalyticsDashboard& dashboard,
                                 const application::ActivityAnalyticsDashboardCharts& charts) {
            return {
                {QStringLiteral("registeredBySector"),
                 chartReadySeriesMap(dashboard.registeredBySector,
                                     domain::AnalyticsMetric::Registered,
                                     charts.registeredBySector)},
                {QStringLiteral("registeredMonthly"),
                 chartReadySeriesMap(dashboard.registeredMonthly,
                                     domain::AnalyticsMetric::Registered,
                                     charts.registeredMonthly)},
                {QStringLiteral("executedBySector"),
                 chartReadySeriesMap(dashboard.executedBySector, domain::AnalyticsMetric::Executed,
                                     charts.executedBySector)},
                {QStringLiteral("executedMonthly"),
                 chartReadySeriesMap(dashboard.executedMonthly, domain::AnalyticsMetric::Executed,
                                     charts.executedMonthly)},
                {QStringLiteral("partialAttentionBySector"),
                 chartReadySeriesMap(dashboard.partialAttentionBySector,
                                     domain::AnalyticsMetric::PartialAttention,
                                     charts.partialAttentionBySector)},
                {QStringLiteral("spgBySector"),
                 chartReadySeriesMap(dashboard.spgBySector, domain::AnalyticsMetric::Spg,
                                     charts.spgBySector)},
                {QStringLiteral("apgBySector"),
                 chartReadySeriesMap(dashboard.apgBySector, domain::AnalyticsMetric::Apg,
                                     charts.apgBySector)},
                {QStringLiteral("aplBySector"),
                 chartReadySeriesMap(dashboard.aplBySector, domain::AnalyticsMetric::Apl,
                                     charts.aplBySector)},
                {QStringLiteral("pendingBySector"),
                 chartReadySeriesMap(dashboard.pendingBySector, domain::AnalyticsMetric::Pending,
                                     charts.pendingBySector)},
                {QStringLiteral("pendingMonthly"),
                 chartReadySeriesMap(dashboard.pendingMonthly, domain::AnalyticsMetric::Pending,
                                     charts.pendingMonthly)},
                {QStringLiteral("issuedByDivision"),
                 chartReadySeriesMap(dashboard.issuedByDivision, domain::AnalyticsMetric::Issued,
                                     charts.issuedByDivision)},
                {QStringLiteral("issuedMonthly"),
                 chartReadySeriesMap(dashboard.issuedMonthly, domain::AnalyticsMetric::Issued,
                                     charts.issuedMonthly)},
                {QStringLiteral("pendingDeadlinePercentage"),
                 chartReadySeriesMap(dashboard.pendingDeadlineWeekly,
                                     domain::AnalyticsMetric::PendingDeadline,
                                     charts.pendingDeadlinePercentage)},
                {QStringLiteral("pendingDeadlineQuantity"),
                 chartReadySeriesMap(dashboard.pendingDeadlineWeekly,
                                     domain::AnalyticsMetric::PendingDeadline,
                                     charts.pendingDeadlineQuantity)},
            };
        }

        int selectionInt(const QVariantMap& selection, const QString& key) {
            const auto found = selection.constFind(key);
            if (found == selection.cend()) {
                throw std::invalid_argument("missing field: " + key.toStdString());
            }
            bool numeric = false;
            const double raw = found->toDouble(&numeric);
            if (!numeric || !std::isfinite(raw) || std::trunc(raw) != raw ||
                raw < static_cast<double>((std::numeric_limits<int>::min)()) ||
                raw > static_cast<double>((std::numeric_limits<int>::max)())) {
                throw std::invalid_argument("invalid integer field: " + key.toStdString());
            }
            return static_cast<int>(raw);
        }

        std::optional<int> warningWindow(const QVariantMap& selection) {
            const auto key = QStringLiteral("warningWindowDays");
            const auto found = selection.constFind(key);
            if (found == selection.cend() || found->isNull()) {
                return std::nullopt;
            }
            const int value = selectionInt(selection, key);
            if (!domain::isValidWarningWindowDays(value)) {
                throw std::invalid_argument(domain::kWarningWindowRangeError);
            }
            return value;
        }

        // The four fields of a period as the form holds them, valid or not.
        domain::AnalyticsPeriod typedPeriod(const QVariantMap& selection, const QString& prefix) {
            const auto firstYearKey = prefix.isEmpty() ? QStringLiteral("firstYear")
                                                       : prefix + QStringLiteral("FirstYear");
            const auto firstWeekKey = prefix.isEmpty() ? QStringLiteral("firstWeek")
                                                       : prefix + QStringLiteral("FirstWeek");
            const auto lastYearKey =
                prefix.isEmpty() ? QStringLiteral("lastYear") : prefix + QStringLiteral("LastYear");
            const auto lastWeekKey =
                prefix.isEmpty() ? QStringLiteral("lastWeek") : prefix + QStringLiteral("LastWeek");
            return {.first = {selectionInt(selection, firstYearKey),
                              selectionInt(selection, firstWeekKey)},
                    .last = {selectionInt(selection, lastYearKey),
                             selectionInt(selection, lastWeekKey)}};
        }

        domain::AnalyticsPeriod selectionPeriod(const QVariantMap& selection,
                                                const QString& prefix = {}) {
            const auto period = typedPeriod(selection, prefix);
            if (!domain::isValidPeriod(period)) {
                throw std::invalid_argument(domain::analytics_reason::kPeriodInvalid);
            }
            return period;
        }

        domain::AnalyticsMetric selectionMetric(const int value) {
            switch (value) {
            case 0:
                return domain::AnalyticsMetric::Registered;
            case 1:
                return domain::AnalyticsMetric::Executed;
            case 2:
                return domain::AnalyticsMetric::PartialAttention;
            case 3:
                return domain::AnalyticsMetric::Spg;
            case 4:
                return domain::AnalyticsMetric::Apg;
            case 5:
                return domain::AnalyticsMetric::Apl;
            case 6:
                return domain::AnalyticsMetric::Pending;
            case 7:
                return domain::AnalyticsMetric::Issued;
            case 8:
                return domain::AnalyticsMetric::PendingDeadline;
            default:
                throw std::invalid_argument("analytics metric is invalid");
            }
        }

        domain::TimeGrain selectionGrain(const int value) {
            switch (value) {
            case 0:
                return domain::TimeGrain::WholePeriod;
            case 1:
                return domain::TimeGrain::IsoWeek;
            case 2:
                return domain::TimeGrain::IsoReferenceMonth;
            default:
                throw std::invalid_argument("analytics grain is invalid");
            }
        }

        // Owner 2026-12-08 (questionnaire item 5): the three boxes of the form.
        domain::Breakdown selectionBreakdown(const QVariantMap& selection) {
            return domain::breakdownFromFlags(
                selection.value(QStringLiteral("breakdownDivision")).toBool(),
                selection.value(QStringLiteral("breakdownSector")).toBool(),
                selection.value(QStringLiteral("breakdownPerson")).toBool());
        }

        domain::PersonRole selectionPersonRole(const int value) {
            switch (value) {
            case 0:
                return domain::PersonRole::Requester;
            case 1:
                return domain::PersonRole::Planner;
            case 2:
                return domain::PersonRole::Executor;
            default:
                throw std::invalid_argument("analytics person role is invalid");
            }
        }

        std::vector<std::string> selectionStrings(const QVariantMap& selection,
                                                  const QString& key) {
            const auto found = selection.constFind(key);
            if (found == selection.cend() || found->isNull()) {
                return {};
            }
            QStringList strings;
            if (found->metaType().id() == QMetaType::QStringList) {
                strings = found->toStringList();
            } else if (found->metaType().id() == QMetaType::QVariantList) {
                const auto values = found->toList();
                strings.reserve(values.size());
                for (const auto& value : values) {
                    if (value.metaType().id() != QMetaType::QString) {
                        throw std::invalid_argument("invalid string list field: " +
                                                    key.toStdString());
                    }
                    strings.push_back(value.toString());
                }
            } else {
                throw std::invalid_argument("invalid string list field: " + key.toStdString());
            }
            std::vector<std::string> result;
            result.reserve(static_cast<std::size_t>(strings.size()));
            std::ranges::transform(strings, std::back_inserter(result),
                                   [](const auto& value) { return value.toStdString(); });
            return result;
        }

        domain::AnalyticsRequest analyticsRequest(const QVariantMap& selection) {
            return {.metric = selectionMetric(selectionInt(selection, QStringLiteral("metric"))),
                    .period = selectionPeriod(selection),
                    .grain = selectionGrain(selectionInt(selection, QStringLiteral("grain"))),
                    .breakdown = selectionBreakdown(selection),
                    .personRole =
                        selectionPersonRole(selectionInt(selection, QStringLiteral("personRole"))),
                    .divisions = selectionStrings(selection, QStringLiteral("divisions")),
                    .sectors = selectionStrings(selection, QStringLiteral("sectors")),
                    .people = selectionStrings(selection, QStringLiteral("people")),
                    .warningWindowDays = warningWindow(selection),
                    .states = selectionStrings(selection, QStringLiteral("states"))};
        }

        // A refused selection says why when the screen has a text for the reason; the log has the
        // text of the exception.
        QString invalidSelectionMessage(const std::string_view reason) {
            const auto message = QStringLiteral("Sele\u00E7\u00E3o de an\u00E1lise inv\u00E1lida");
            const auto known = knownReasonText(reason);
            return known.isEmpty() ? message : message + QStringLiteral(": ") + known;
        }

        // The text of the screen for a failed analysis; start() wrote the exception to the log.
        QString exceptionMessage(const std::exception_ptr& error) {
            const auto failure = QStringLiteral("Falha ao carregar an\u00E1lises");
            try {
                // std::rethrow_exception never returns, so every path returns in a catch;
                // cppcheck does not know it and reports a missing return.
                // cppcheck-suppress missingReturn
                std::rethrow_exception(error);
            } catch (const std::invalid_argument& exception) {
                return knownReasonText(exception.what()).isEmpty()
                           ? failure
                           : invalidSelectionMessage(exception.what());
            } catch (...) {
                return publicErrorMessage(error, failure);
            }
        }

        QString formatIsoWeekLabel(const int year, const int week) {
            return QString::fromStdString(domain::formatIsoYearWeekDisplay(year, week));
        }

        QString metricTitleLabel(const domain::AnalyticsMetric metric) {
            switch (metric) {
            case domain::AnalyticsMetric::Registered:
                return QStringLiteral("SSAs cadastradas");
            case domain::AnalyticsMetric::Executed:
                return QStringLiteral("SSAs executadas");
            case domain::AnalyticsMetric::PartialAttention:
                return QStringLiteral("SSAs com aten\u00E7\u00E3o parcial");
            case domain::AnalyticsMetric::Spg:
                return QStringLiteral("SSAs SPG");
            case domain::AnalyticsMetric::Apg:
                return QStringLiteral("SSAs APG");
            case domain::AnalyticsMetric::Apl:
                return QStringLiteral("SSAs APL");
            case domain::AnalyticsMetric::Pending:
                return QStringLiteral("SSAs pendentes");
            case domain::AnalyticsMetric::Issued:
                return QStringLiteral("SSAs emitidas");
            case domain::AnalyticsMetric::PendingDeadline:
                return QStringLiteral("Prazo das SSAs pendentes");
            }
            return QStringLiteral("SSAs");
        }

        // Owner 2026-12-01: "SSAs executadas de 202645 a 202648"; the breakdown and the person
        // role stay in the options next to the chart, so only the metric, the period and the
        // states are read. The form asks for the title on every change: while it is built (the
        // metric combo has no index yet) and while a period is typed or a shortcut sets it field
        // by field (the first week passes the last). Such a selection is not whole and has no
        // title yet; it is no failure (owner log of 2026-12-03, five warnings on each opening).
        std::optional<QString> customChartTitleFromSelection(const QVariantMap& selection) {
            constexpr int kComboWithoutIndex = -1;
            const int metricIndex = selectionInt(selection, QStringLiteral("metric"));
            const auto period = typedPeriod(selection, {});
            if (metricIndex == kComboWithoutIndex || !domain::isValidPeriod(period)) {
                return std::nullopt;
            }
            const auto firstWeek = formatIsoWeekLabel(period.first.year, period.first.week);
            const auto lastWeek = formatIsoWeekLabel(period.last.year, period.last.week);
            const auto periodText = firstWeek == lastWeek
                                        ? QStringLiteral("em %1").arg(firstWeek)
                                        : QStringLiteral("de %1 a %2").arg(firstWeek, lastWeek);
            const QString title = QStringLiteral("%1 %2").arg(
                metricTitleLabel(selectionMetric(metricIndex)), periodText);
            const auto states = selectionStrings(selection, QStringLiteral("states"));
            if (states.empty()) {
                return title;
            }
            return title + QStringLiteral(" - situa\u00E7\u00E3o atual: ") +
                   qt::toQStringList(states).join(QStringLiteral(", "));
        }

        // A category is the parts of the checked boxes, division, sector and person, joined by
        // " / " (the three boxes: owner 2026-12-08, item 5; the name with one part per checked box:
        // design recommendation, pending owner questionnaire B-Q1). Its key is the sector part, the
        // second when the division is checked; without the sector box, the last part.
        std::string sectorSortKey(const std::string& category, const domain::Breakdown breakdown) {
            std::vector<std::string> parts;
            std::size_t start = 0;
            for (auto separator = category.find(" / "); separator != std::string::npos;
                 separator = category.find(" / ", start)) {
                parts.push_back(category.substr(start, separator - start));
                start = separator + 3;
            }
            parts.push_back(category.substr(start));
            const std::size_t index = !domain::breakdownHasSector(breakdown)    ? parts.size() - 1
                                      : domain::breakdownHasDivision(breakdown) ? 1
                                                                                : 0;
            return index < parts.size() ? parts[index] : category;
        }

        void sortChartModelCategories(application::AnalyticsChartModel& chart,
                                      const domain::Breakdown breakdown, const int categorySort) {
            if (categorySort != 1 || chart.categories.size() < 2) {
                return;
            }
            std::vector<std::size_t> order(chart.categories.size());
            std::iota(order.begin(), order.end(), 0);
            std::ranges::sort(order, [&](const std::size_t left, const std::size_t right) {
                const auto leftKey = sectorSortKey(chart.categories[left], breakdown);
                const auto rightKey = sectorSortKey(chart.categories[right], breakdown);
                if (leftKey != rightKey) {
                    return leftKey < rightKey;
                }
                return chart.categories[left] < chart.categories[right];
            });
            const auto reorderValues = [&order](std::vector<std::optional<double>>& values) {
                if (values.size() != order.size()) {
                    return;
                }
                std::vector<std::optional<double>> sorted;
                sorted.reserve(values.size());
                for (const auto index : order) {
                    sorted.push_back(values[index]);
                }
                values = std::move(sorted);
            };
            std::vector<std::string> sortedCategories;
            sortedCategories.reserve(chart.categories.size());
            for (const auto index : order) {
                sortedCategories.push_back(chart.categories[index]);
            }
            chart.categories = std::move(sortedCategories);
            for (auto& series : chart.series) {
                reorderValues(series.values);
                reorderValues(series.trendValues);
            }
        }

        int selectionCategorySort(const QVariantMap& selection) {
            const auto found = selection.constFind(QStringLiteral("categorySort"));
            if (found == selection.cend() || found->isNull()) {
                return 0;
            }
            bool numeric = false;
            const int value = found->toInt(&numeric);
            if (!numeric || value < 0 || value > 1) {
                throw std::invalid_argument("category sort is invalid");
            }
            return value;
        }

    } // namespace

    ActivityAnalyticsViewModel::ActivityAnalyticsViewModel(
        std::shared_ptr<const application::ActivityAnalyticsService> service, QObject* parent,
        std::shared_ptr<const ports::ITextFileWriter> textWriter)
        : QObject(parent), service_(std::move(service)), textWriter_(std::move(textWriter)) {
        if (!service_) {
            throw std::invalid_argument("activity analytics service is required");
        }
        if (service_->needsPreparation()) {
            prepare();
        } else {
            ready_ = true;
        }
    }

    // Owner 2026-12-04 (P148 o7): the sidecar preparation (write lock, current week capture) left
    // the GUI thread. As before, a failure keeps the analytics closed for this session, with the
    // cause in the log. It is not an active operation (it would hold "Cancelando..."); closing the
    // program waits for it through backgroundTasksRunning().
    // Stress test 2026-12-10: a database in use is no failure; retryPreparation() runs it again.
    // Audit 2026-12-10: Cancel All, the exit and the destructor stop it (its lock retry waits up
    // to 5 s and the busy wait 3 s more); a stopped one runs again from the menu too.
    void ActivityAnalyticsViewModel::prepare() {
        enum class Outcome { Failed, InUse, Canceled, Prepared };
        preparationStop_ = {};
        runInBackground(
            *this, "Activity analytics unavailable:",
            [service = service_, stopToken = preparationStop_.get_token()] {
                diagnostics::traceStartupEvent("analytics_start", "thread=worker");
                try {
                    const bool prepared = service->prepare(stopToken);
                    diagnostics::traceStartupEvent("analytics_end",
                                                   prepared ? "thread=worker outcome=success"
                                                            : "thread=worker outcome=in_use");
                    return prepared ? Outcome::Prepared : Outcome::InUse;
                } catch (const std::system_error& error) {
                    if (error.code() != std::make_error_code(std::errc::operation_canceled)) {
                        throw;
                    }
                    diagnostics::traceStartupEvent("analytics_end",
                                                   "thread=worker outcome=canceled");
                    return Outcome::Canceled;
                }
            },
            Outcome::Failed,
            [this](const Outcome outcome) {
                ready_ = outcome == Outcome::Prepared;
                retryPreparation_ = outcome == Outcome::InUse || outcome == Outcome::Canceled;
                emit readyChanged();
            });
    }

    void ActivityAnalyticsViewModel::retryPreparation() {
        if (!retryPreparation_ || closing_) {
            return;
        }
        retryPreparation_ = false;
        prepare();
    }

    void ActivityAnalyticsViewModel::shutdown() {
        closing_ = true;
        preparationStop_.request_stop();
    }

    bool ActivityAnalyticsViewModel::ready() const noexcept {
        return ready_;
    }

    ActivityAnalyticsViewModel::~ActivityAnalyticsViewModel() {
        closing_ = true;
        shuttingDown_ = true;
        preparationStop_.request_stop();
        ++generation_;
        for (const auto& operation : operations_) {
            disconnect(&operation->watcher, nullptr, this, nullptr);
            stop(*operation);
        }
        operations_.clear();
    }

    bool ActivityAnalyticsViewModel::loading() const noexcept {
        return loading_;
    }

    bool ActivityAnalyticsViewModel::canceling() const noexcept {
        return canceling_;
    }

    bool ActivityAnalyticsViewModel::canCancel() const noexcept {
        return loading_ && !canceling_ && hasActiveOperations();
    }

    const QString& ActivityAnalyticsViewModel::errorMessage() const {
        return errorMessage_;
    }

    QString ActivityAnalyticsViewModel::dimensionValuesStatus() const {
        return requestStatusText(requestStatuses_.at(slotOf(RequestKind::DimensionValues)));
    }

    QString ActivityAnalyticsViewModel::customSeriesStatus() const {
        return requestStatusText(requestStatuses_.at(slotOf(RequestKind::CustomSeries)));
    }

    const QVariantMap& ActivityAnalyticsViewModel::dashboard() const noexcept {
        return dashboard_;
    }

    const QVariantMap& ActivityAnalyticsViewModel::customSeries() const noexcept {
        return customSeries_;
    }

    const QVariantMap& ActivityAnalyticsViewModel::dimensionValues() const noexcept {
        return dimensionValues_;
    }

    const QVariantList& ActivityAnalyticsViewModel::availability() const noexcept {
        return availability_;
    }

    const QVariant& ActivityAnalyticsViewModel::warningWindowDays() const noexcept {
        return warningWindowDays_;
    }

    QString ActivityAnalyticsViewModel::quickReportDefaultDivision() {
        return stringViewText(domain::kQuickReportDefaultDivision);
    }

    QString ActivityAnalyticsViewModel::quickReportDefaultSector() {
        return stringViewText(domain::kQuickReportDefaultSector);
    }

    QVariantList ActivityAnalyticsViewModel::stateOptions() {
        QVariantList options;
        for (const auto& status : domain::ColumnCatalog::statusShortcutCodes()) {
            options.push_back(QVariantMap{
                {QStringLiteral("code"),
                 QString::fromUtf8(status.code.data(), static_cast<qsizetype>(status.code.size()))},
                {QStringLiteral("description"),
                 QString::fromUtf8(status.description.data(),
                                   static_cast<qsizetype>(status.description.size()))}});
        }
        return options;
    }

    bool ActivityAnalyticsViewModel::hasActiveOperations() const noexcept {
        return std::ranges::any_of(operations_,
                                   [](const auto& operation) { return !operation->completed; });
    }

    void ActivityAnalyticsViewModel::loadDashboard(const domain::AnalyticsPeriod& reportPeriod,
                                                   const domain::AnalyticsPeriod& historyPeriod,
                                                   const std::optional<int> warningWindowDays) {
        const auto service = service_;
        start(
            RequestKind::Dashboard,
            [service, reportPeriod, historyPeriod,
             warningWindowDays](const std::stop_token& stopToken) -> TaskResult {
                const auto dashboard = service->loadDashboard(reportPeriod, historyPeriod,
                                                              warningWindowDays, stopToken);
                const auto charts = application::ActivityAnalyticsChartModelBuilder::buildDashboard(
                    reportPeriod, historyPeriod, dashboard);
                DashboardPayload payload{.model = dashboardMap(dashboard, charts)};
                const auto appendUnavailable =
                    [&payload](const domain::AnalyticsMetric metric,
                               const domain::AnalyticsSeriesResult& series) {
                        if (!series.available()) {
                            payload.unavailableMetrics.push_back(
                                {.metric = metric,
                                 .reason = QString::fromStdString(series.unavailableReason)});
                        }
                    };
                appendUnavailable(domain::AnalyticsMetric::Registered,
                                  dashboard.registeredBySector);
                appendUnavailable(domain::AnalyticsMetric::Registered, dashboard.registeredMonthly);
                appendUnavailable(domain::AnalyticsMetric::Executed, dashboard.executedBySector);
                appendUnavailable(domain::AnalyticsMetric::Executed, dashboard.executedMonthly);
                appendUnavailable(domain::AnalyticsMetric::PartialAttention,
                                  dashboard.partialAttentionBySector);
                appendUnavailable(domain::AnalyticsMetric::Spg, dashboard.spgBySector);
                appendUnavailable(domain::AnalyticsMetric::Apg, dashboard.apgBySector);
                appendUnavailable(domain::AnalyticsMetric::Apl, dashboard.aplBySector);
                appendUnavailable(domain::AnalyticsMetric::Pending, dashboard.pendingBySector);
                appendUnavailable(domain::AnalyticsMetric::Pending, dashboard.pendingMonthly);
                appendUnavailable(domain::AnalyticsMetric::Issued, dashboard.issuedByDivision);
                appendUnavailable(domain::AnalyticsMetric::Issued, dashboard.issuedMonthly);
                appendUnavailable(domain::AnalyticsMetric::PendingDeadline,
                                  dashboard.pendingDeadlineWeekly);
                return payload;
            });
    }

    void ActivityAnalyticsViewModel::loadCustomSeries(domain::AnalyticsRequest request,
                                                      const int categorySort,
                                                      const bool includeEmptySelections) {
        const auto service = service_;
        const auto breakdown = request.breakdown;
        start(RequestKind::CustomSeries,
              [service, request = std::move(request), categorySort, includeEmptySelections,
               breakdown](const std::stop_token& stopToken) -> TaskResult {
                  auto result = service->series(request, stopToken);
                  const auto mode = request.metric == domain::AnalyticsMetric::PendingDeadline
                                        ? application::AnalyticsChartMode::DeadlineStacked
                                        : application::AnalyticsChartMode::Custom;
                  // P154 6 (symptom from owner 2026-12-07; the same-period/metric/role scope was
                  // a design choice 2026-12-07, not asked to the owner; the owner answered P154
                  // (d) on 2026-12-08, item 24): a person without occurrences is a zero only in
                  // the areas where the person list found them. Not for an unavailable result,
                  // nor for a deadline chart over time: neither seeds people.
                  // Owner 2026-12-08 (item 4): screen and filtered data agree. Assumed reading
                  // (owner questionnaire 2, block E1 (b)): the people list filters whatever the
                  // boxes say. Owner 2026-12-08 (item 5): three boxes; the zeros are seeded only
                  // when the person box names the series.
                  const bool seedsPeople = mode == application::AnalyticsChartMode::Custom ||
                                           request.grain == domain::TimeGrain::WholePeriod;
                  const auto areas = includeEmptySelections && !request.people.empty() &&
                                             domain::breakdownHasPerson(request.breakdown) &&
                                             result.available() && seedsPeople
                                         ? service->personAreas(request, stopToken)
                                         : std::vector<domain::AnalyticsPoint>{};
                  auto chart = application::ActivityAnalyticsChartModelBuilder::build(
                      request, result, mode, application::AnalyticsChartScale::Quantity,
                      includeEmptySelections, areas);
                  sortChartModelCategories(chart, breakdown, categorySort);
                  return CustomSeriesPayload{
                      .model = chartReadySeriesMap(result, request.metric, chart),
                      .metric = request.metric,
                      .unavailable = !result.available(),
                      .unavailableReason = QString::fromStdString(result.unavailableReason),
                  };
              });
    }

    void ActivityAnalyticsViewModel::loadDimensionValues(domain::AnalyticsRequest request) {
        const auto service = service_;
        start(RequestKind::DimensionValues,
              [service, request = std::move(request)](const std::stop_token& stopToken)
                  -> TaskResult { return service->dimensionValues(request, stopToken); });
    }

    void ActivityAnalyticsViewModel::loadAvailability() {
        const auto service = service_;
        start(RequestKind::Availability, [service](const std::stop_token& stopToken) -> TaskResult {
            return service->availability(stopToken);
        });
    }

    void ActivityAnalyticsViewModel::loadWarningWindowDays() {
        const auto service = service_;
        start(RequestKind::WarningWindowLoad,
              [service](const std::stop_token& stopToken) -> TaskResult {
                  return WarningWindowPayload{.days = service->warningWindowDays(stopToken)};
              });
    }

    bool ActivityAnalyticsViewModel::saveWarningWindowDays(const int days) {
        if (!domain::isValidWarningWindowDays(days)) {
            const std::invalid_argument error(domain::kWarningWindowRangeError);
            rejectSelection(error, RequestKind::WarningWindowSave);
            return false;
        }
        const auto service = service_;
        start(RequestKind::WarningWindowSave,
              [service, days](const std::stop_token& stopToken) -> TaskResult {
                  service->setWarningWindowDays(days, stopToken);
                  return WarningWindowPayload{.days = days};
              });
        return true;
    }

    QVariantMap ActivityAnalyticsViewModel::currentMonthSelection() const {
        const QDate month = QDate::currentDate().addMonths(-1);
        return calendarMonthMap(month.year(), month.month());
    }

    QVariantMap ActivityAnalyticsViewModel::calendarMonthSelection(const int year,
                                                                   const int month) try {
        return calendarMonthMap(year, month);
    } catch (const std::exception& error) {
        qWarning() << "ActivityAnalyticsViewModel::calendarMonthSelection" << year << month
                   << error.what();
        rejectSelection(error);
        return {};
    }

    QVariantMap ActivityAnalyticsViewModel::isoMonthSelection(const int year, const int month) try {
        return isoReferenceMonthMap(year, month);
    } catch (const std::exception& error) {
        qWarning() << "ActivityAnalyticsViewModel::isoMonthSelection" << year << month
                   << error.what();
        rejectSelection(error);
        return {};
    }

    QVariantMap ActivityAnalyticsViewModel::yearToDateSelection() const {
        const auto selection = domain::yearToDateCalendarSelection(
            QDate::currentDate().toString(Qt::ISODate).toStdString());
        if (!selection.has_value()) {
            return currentMonthSelection();
        }
        return selectionMap(selection->first.year, 0, {selection->first, selection->last});
    }

    QVariantMap ActivityAnalyticsViewModel::currentIsoWeekSelection() const {
        const auto current = currentIsoWeek();
        if (!current.has_value()) {
            return currentMonthSelection();
        }
        return selectionMap(current->month.year, current->month.month,
                            {current->week, current->week});
    }

    QVariantMap ActivityAnalyticsViewModel::currentIsoMonthSelection() const {
        const auto current = currentIsoWeek();
        if (!current.has_value()) {
            return currentMonthSelection();
        }
        const auto previous = previousMonth(current->month.year, current->month.month);
        return isoReferenceMonthMap(previous.first, previous.second);
    }

    QVariantMap ActivityAnalyticsViewModel::lastTwelveIsoMonthsSelection() const {
        const auto lastComplete = currentIsoMonthSelection();
        const domain::IsoWeek last{lastComplete.value(QStringLiteral("lastYear")).toInt(),
                                   lastComplete.value(QStringLiteral("lastWeek")).toInt()};
        return selectionMap(lastComplete.value(QStringLiteral("year")),
                            lastComplete.value(QStringLiteral("month")),
                            domain::referenceMonthHistoryPeriod(last, 12));
    }

    QVariantList ActivityAnalyticsViewModel::isoYearCalendar(const int year) try {
        QVariantList months;
        months.reserve(12);
        for (int month = 1; month <= 12; ++month) {
            const auto period = domain::isoReferenceMonthPeriod(year, month);
            auto entry = selectionMap(year, month, period);
            entry.insert(QStringLiteral("firstWeekLabel"),
                         QString::fromStdString(domain::formatIsoYearWeekDisplay(
                             period.first.year, period.first.week)));
            entry.insert(QStringLiteral("lastWeekLabel"),
                         QString::fromStdString(
                             domain::formatIsoYearWeekDisplay(period.last.year, period.last.week)));
            months.push_back(entry);
        }
        return months;
    } catch (const std::exception& error) {
        qWarning() << "ActivityAnalyticsViewModel::isoYearCalendar" << year << error.what();
        rejectSelection(error);
        return {};
    }

    QVariantMap ActivityAnalyticsViewModel::isoWeekOfDate(const QDate date) const {
        if (!date.isValid()) {
            return {};
        }
        int year = 0;
        const int week = date.weekNumber(&year); // ISO 8601, as the SAM weeks
        return {{QStringLiteral("year"), year}, {QStringLiteral("week"), week}};
    }

    QVariantMap ActivityAnalyticsViewModel::isoWeekDays(const int year, const int week) const {
        // Week 1 holds 4 January; its Monday is that day minus its weekday from Monday.
        const QDate january4(year, 1, 4);
        const QDate monday = january4.addDays(1 - january4.dayOfWeek() + 7 * (week - 1));
        int mondayYear = 0;
        const auto month = domain::isoReferenceMonthParts(domain::IsoWeek{year, week});
        if (!january4.isValid() || week < 1 || monday.weekNumber(&mondayYear) != week ||
            mondayYear != year || !month.has_value()) {
            return {};
        }
        return {{QStringLiteral("monday"), monday},
                {QStringLiteral("sunday"), monday.addDays(6)},
                {QStringLiteral("month"), month->month}};
    }

    int ActivityAnalyticsViewModel::isoWeeksInYear(const int year) const {
        return domain::lastIsoWeekOfYear(year).value_or(domain::kLastIsoWeek);
    }

    QString ActivityAnalyticsViewModel::organizationalUnitLabel(const QString& rawCode) const {
        const auto asStored = rawCode.trimmed();
        const auto code = asStored.toUpper();
        if (code.isEmpty()) {
            return {};
        }
        if (code == QStringLiteral("SMI")) {
            return QStringLiteral("SMI - Departamento de Engenharia de Manutencao\n"
                                  "Superintendencia de Manutencao (SM.DT)");
        }
        if (code == QStringLiteral("SMM")) {
            return QStringLiteral("SMM - Departamento de Manutencao\n"
                                  "Superintendencia de Manutencao (SM.DT)");
        }

        const auto bytes = code.toLatin1();
        const auto view =
            std::string_view{bytes.constData(), static_cast<std::size_t>(bytes.size())};
        const auto* unit = domain::samOrganizationalUnit(view);
        QByteArray divisionCode;
        // A division name keeps the description its prefix always had (SMIN shows what IEE showed).
        const auto named =
            std::ranges::find(domain::kDivisionPrefixes, view, &domain::DivisionPrefix::division);
        if (unit == nullptr && named != domain::kDivisionPrefixes.end()) {
            divisionCode = QByteArray(named->prefix.data(), 3) + '0';
            unit = domain::samOrganizationalUnit(std::string_view{
                divisionCode.constData(), static_cast<std::size_t>(divisionCode.size())});
        }
        if (unit == nullptr && code.size() == 3) {
            divisionCode = bytes + '0';
            unit = domain::samOrganizationalUnit(std::string_view{
                divisionCode.constData(), static_cast<std::size_t>(divisionCode.size())});
        }
        if (unit == nullptr) {
            return asStored;
        }
        return code + QStringLiteral(" - ") + stringViewText(unit->name) + QStringLiteral("\n") +
               stringViewText(domain::samOrganizationGroupName(unit->group));
    }

    void ActivityAnalyticsViewModel::clearCustomSeries() {
        // The selection changed: a custom query still running belongs to the previous
        // selection and must not publish over the cleared chart.
        auto& latestCustom = latestOperationIds_[slotOf(RequestKind::CustomSeries)];
        const auto pending =
            std::ranges::find_if(operations_, [latestCustom](const auto& operation) {
                return operation->id == latestCustom && !operation->completed;
            });
        if (pending != operations_.end()) {
            stop(**pending);
            latestCustom = 0;
            settleState();
        }
        // No chart and none asked: a failure or a cancel of the old selection is over too.
        setRequestStatus(RequestKind::CustomSeries, RequestStatus::Idle);
        clearErrorMessageOf(RequestKind::CustomSeries);
        if (customSeries_.isEmpty()) {
            return;
        }
        customSeries_.clear();
        emit customSeriesChanged();
    }

    // A selection that is not whole gets the general title without a warning; the request
    // reports what is wrong on screen when the user asks for the chart. Any other failure is
    // logged (P148 o9: the catch swallowed it).
    QString ActivityAnalyticsViewModel::customChartTitle(const QVariantMap& selection) const {
        const auto general = QStringLiteral("Resultado da an\u00E1lise customizada");
        try {
            return customChartTitleFromSelection(selection).value_or(general);
        } catch (const std::exception& error) {
            qWarning() << "ActivityAnalyticsViewModel::customChartTitle" << selection
                       << error.what();
            return general;
        }
    }

    // The legend shown apart from the chart (owner 2026-12-01), always A-Z: order 0 by sector, 1
    // by division, 2 by name alone. A series is the parts of the checked boxes joined by " / "
    // (the three boxes: owner 2026-12-08, item 5; the name: design recommendation, pending owner
    // questionnaire B-Q1); over the whole period with an area and the person
    // box it is the person alone, and QML passes the area the person has most SSAs in.
    QVariantList
    ActivityAnalyticsViewModel::sortedLegendEntries(const QVariantList& entries, const int order,
                                                    const QVariantMap& selection) const {
        if (order < 0 || order > 2) {
            qWarning() << "ActivityAnalyticsViewModel::sortedLegendEntries: invalid order" << order;
            return entries;
        }
        const auto kind = selectionBreakdown(selection);
        const bool hasDivision = domain::breakdownHasDivision(kind);
        const bool hasSector = domain::breakdownHasSector(kind);
        const bool hasArea = hasDivision || hasSector;
        const QString separatorText = QStringLiteral(" / ");
        struct Keyed final {
            QStringList keys;
            QVariant entry;
        };
        std::vector<Keyed> keyed;
        keyed.reserve(static_cast<std::size_t>(entries.size()));
        for (const auto& entry : entries) {
            const auto map = entry.toMap();
            const auto name = map.value(QStringLiteral("name")).toString();
            const auto parts = name.split(separatorText);
            const auto& person = parts.constLast();
            const bool personAlone =
                domain::breakdownHasPerson(kind) && hasArea && parts.size() == 1;
            const auto area =
                personAlone ? map.value(QStringLiteral("sector")).toString().split(separatorText)
                            : parts;
            const auto divisionPart = hasDivision ? area.value(0) : QString{};
            const auto sector = hasSector ? area.value(hasDivision ? 1 : 0) : QString{};
            // A person without SSAs has no area: no division either.
            const auto division =
                hasDivision || sector.isEmpty()
                    ? divisionPart
                    : QString::fromStdString(domain::divisionOfSector(sector.toStdString()));
            const std::array<QStringList, 3> keysByOrder{QStringList{sector, person, name},
                                                         QStringList{division, sector, person},
                                                         QStringList{person, name}};
            keyed.push_back({keysByOrder.at(static_cast<std::size_t>(order)), entry});
        }
        std::ranges::stable_sort(keyed, [](const Keyed& left, const Keyed& right) {
            for (qsizetype index = 0; index < left.keys.size(); ++index) {
                // A person without SSAs has no sector or division: last, not first.
                if (left.keys.at(index).isEmpty() != right.keys.at(index).isEmpty()) {
                    return right.keys.at(index).isEmpty();
                }
                if (const int compared = QString::compare(left.keys.at(index), right.keys.at(index),
                                                          Qt::CaseInsensitive);
                    compared != 0) {
                    return compared < 0;
                }
            }
            return false;
        });
        QVariantList sorted;
        sorted.reserve(entries.size());
        for (auto& item : keyed) {
            sorted.push_back(std::move(item.entry));
        }
        return sorted;
    }

    void ActivityAnalyticsViewModel::writeExportFile(const QString& path, const QString& content) {
        if (!textWriter_) {
            qWarning() << "Analytics export write failed: no text file writer";
            emit exportFileWritten(false);
            return;
        }
        runInBackground(
            *this, "Analytics export write failed:",
            // The UTF-8 copy is made in the worker: a large export never encodes on the GUI thread.
            [writer = textWriter_, file = qt::toFileSystemPath(path), content] {
                const auto utf8 = content.toUtf8();
                return writer->writeText(
                    file,
                    std::string_view{utf8.constData(), static_cast<std::size_t>(utf8.size())});
            },
            false, [this](const bool succeeded) { emit exportFileWritten(succeeded); });
    }

    void ActivityAnalyticsViewModel::reportExportFailure() {
        setErrorMessage(QStringLiteral("Falha ao exportar: o arquivo n\u00E3o foi gravado."));
    }

    bool ActivityAnalyticsViewModel::requestDashboard(const QVariantMap& selection) {
        try {
            const auto reportPeriod = selectionPeriod(selection, QStringLiteral("report"));
            // P89 (a), owner 2026-12-01: the "Historico" charts cover the 12 ISO reference months
            // up to the end of the report period; they reused the report period before.
            loadDashboard(reportPeriod, domain::referenceMonthHistoryPeriod(reportPeriod.last, 12),
                          warningWindow(selection));
            return true;
        } catch (const std::exception& error) {
            qWarning() << "ActivityAnalyticsViewModel::requestDashboard" << selection
                       << error.what();
            rejectSelection(error, RequestKind::Dashboard);
            return false;
        }
    }

    bool ActivityAnalyticsViewModel::requestCustomSeries(const QVariantMap& selection) {
        try {
            // An absent key charts people only where they have rows.
            loadCustomSeries(analyticsRequest(selection), selectionCategorySort(selection),
                             selection.value(QStringLiteral("includeEmptySelections")).toBool());
            return true;
        } catch (const std::exception& error) {
            qWarning() << "ActivityAnalyticsViewModel::requestCustomSeries" << selection
                       << error.what();
            rejectSelection(error, RequestKind::CustomSeries);
            return false;
        }
    }

    bool ActivityAnalyticsViewModel::requestDimensionValues(const QVariantMap& selection) {
        try {
            loadDimensionValues(analyticsRequest(selection));
            return true;
        } catch (const std::exception& error) {
            qWarning() << "ActivityAnalyticsViewModel::requestDimensionValues" << selection
                       << error.what();
            rejectSelection(error, RequestKind::DimensionValues);
            return false;
        }
    }

    void ActivityAnalyticsViewModel::cancel() {
        // The preparation is no active operation (nothing shows "Cancelando..."): stopped apart.
        preparationStop_.request_stop();
        if (!canCancel()) {
            return;
        }
        bool stopped = false;
        for (const auto& operation : operations_) {
            if (!operation->completed &&
                operation->id == latestOperationIds_[slotOf(operation->kind)]) {
                operation->explicitlyCanceled = true;
                stop(*operation);
                stopped = true;
            }
        }
        if (stopped) {
            setState(true, true);
        }
    }

    void ActivityAnalyticsViewModel::replaceService(
        std::shared_ptr<const application::ActivityAnalyticsService> service) {
        if (!service) {
            throw std::invalid_argument("activity analytics service is required");
        }
        service_ = std::move(service);
        invalidate(true);
    }

    void ActivityAnalyticsViewModel::invalidateAfterImport() {
        invalidate(false);
    }

    void ActivityAnalyticsViewModel::start(const RequestKind kind, Work work) {
        if (closing_) {
            return;
        }
        // Only the same kind is replaced: opening the custom tab must not drop the dashboard.
        const auto slot = slotOf(kind);
        bool replacing = false;
        for (const auto& running : operations_) {
            if (!running->completed && slotOf(running->kind) == slot) {
                stop(*running);
                replacing = true;
            }
        }

        auto operation = std::make_unique<Operation>();
        operation->id = ++nextOperationId_;
        operation->generation = generation_;
        operation->kind = kind;
        operation->state = std::make_shared<TaskState>();
        const auto operationId = operation->id;
        const auto state = operation->state;
        const auto stopToken = operation->stopSource.get_token();
        connect(&operation->watcher, &QFutureWatcher<void>::finished, this,
                [this, operationId] { finish(operationId); });
        auto* watcher = &operation->watcher;
        latestOperationIds_[slot] = operationId;
        operations_.push_back(std::move(operation));
        emit activeOperationsChanged();
        if (replacing) {
            emit replaced();
        }
        // A request of another kind keeps the message of this one's failure on screen.
        clearErrorMessageOf(kind);
        setRequestStatus(kind, RequestStatus::Loading);
        setState(true, false);

        watcher->setFuture(QtConcurrent::run(
            QThreadPool::globalInstance(), [state, stopToken, work = std::move(work)]() mutable {
                try {
                    auto result = work(stopToken);
                    const std::scoped_lock lock(state->mutex);
                    state->result = std::move(result);
                    state->canceled = stopToken.stop_requested();
                } catch (...) {
                    const auto error = std::current_exception();
                    const std::scoped_lock lock(state->mutex);
                    if (isCancellation(error)) {
                        state->canceled = true;
                    } else {
                        state->error = error;
                        logAsyncOperationError("Activity analytics query failed:", error);
                    }
                }
            }));
    }

    void ActivityAnalyticsViewModel::finish(const std::uint64_t operationId) {
        const auto found = std::ranges::find_if(operations_, [operationId](const auto& operation) {
            return operation->id == operationId;
        });
        if (found == operations_.end()) {
            return;
        }
        auto& operation = **found;
        operation.completed = true;
        emit activeOperationsChanged();

        std::optional<TaskResult> result;
        std::exception_ptr error;
        bool taskCanceled = false;
        {
            const std::scoped_lock lock(operation.state->mutex);
            result = std::move(operation.state->result);
            error = operation.state->error;
            taskCanceled = operation.state->canceled;
        }

        const bool mayPublish = !shuttingDown_ &&
                                operation.id == latestOperationIds_[slotOf(operation.kind)] &&
                                operation.generation == generation_;
        std::optional<bool> warningWindowLoadSucceeded;
        if (mayPublish) {
            // A save that returned a result committed its value; a cancel arriving
            // after the commit must publish the saved value, not report canceled.
            const bool committedSave =
                operation.kind == RequestKind::WarningWindowSave && result.has_value();
            const bool canceledOperation =
                !committedSave && (operation.explicitlyCanceled || taskCanceled ||
                                   operation.stopSource.stop_requested());
            if (canceledOperation) {
                clearErrorMessageOf(operation.kind);
                setRequestStatus(operation.kind, RequestStatus::Canceled);
                settleState();
                emit canceled();
            } else if (error) {
                const auto message = exceptionMessage(error);
                setErrorMessage(message, operation.kind);
                setRequestStatus(operation.kind, RequestStatus::Failed);
                settleState();
                emit failed(message);
                if (operation.kind == RequestKind::WarningWindowLoad) {
                    warningWindowLoadSucceeded = false;
                }
            } else if (!result) {
                const auto message =
                    QStringLiteral("A consulta anal\u00EDtica n\u00E3o retornou resultado");
                qWarning().noquote() << message;
                setErrorMessage(message, operation.kind);
                setRequestStatus(operation.kind, RequestStatus::Failed);
                settleState();
                emit failed(message);
                if (operation.kind == RequestKind::WarningWindowLoad) {
                    warningWindowLoadSucceeded = false;
                }
            } else {
                // Result signals must see loading == false when nothing else runs: QML
                // quick reports start the follow-up analysis from dimensionValuesChanged. They
                // see the status of the kind ready too.
                setRequestStatus(operation.kind, RequestStatus::Ready);
                settleState();
                publish(operation, std::move(*result));
                emit succeeded(operation.kind);
                if (operation.kind == RequestKind::WarningWindowLoad) {
                    warningWindowLoadSucceeded = true;
                }
            }
        }
        if (warningWindowLoadSucceeded.has_value()) {
            emit warningWindowLoadFinished(*warningWindowLoadSucceeded);
        }
        QMetaObject::invokeMethod(this, [this] { pruneCompleted(); }, Qt::QueuedConnection);
    }

    void ActivityAnalyticsViewModel::stop(Operation& operation) {
        operation.stopSource.request_stop();
        operation.watcher.cancel();
    }

    void ActivityAnalyticsViewModel::stopAll() {
        for (const auto& operation : operations_) {
            if (!operation->completed) {
                stop(*operation);
            }
        }
    }

    bool ActivityAnalyticsViewModel::hasPendingResult(const RequestKind kind) const noexcept {
        const auto latest = latestOperationIds_[slotOf(kind)];
        return std::ranges::any_of(operations_, [latest](const auto& operation) {
            return !operation->completed && operation->id == latest;
        });
    }

    // The dashboard waits for the warning window on its first load.
    bool ActivityAnalyticsViewModel::dashboardLoading() const noexcept {
        return hasPendingResult(RequestKind::Dashboard) ||
               hasPendingResult(RequestKind::WarningWindowLoad);
    }

    bool ActivityAnalyticsViewModel::dimensionValuesLoading() const noexcept {
        return hasPendingResult(RequestKind::DimensionValues);
    }

    bool ActivityAnalyticsViewModel::hasPendingResults() const noexcept {
        return std::ranges::any_of(operations_, [this](const auto& operation) {
            return !operation->completed &&
                   operation->id == latestOperationIds_[slotOf(operation->kind)];
        });
    }

    // Requests of other kinds may still run; the view stays busy until each current one ends.
    void ActivityAnalyticsViewModel::settleState() {
        const bool pending = hasPendingResults();
        setState(pending, pending && canceling_);
    }

    void ActivityAnalyticsViewModel::pruneCompleted() {
        std::erase_if(operations_, [](const auto& operation) { return operation->completed; });
    }

    void ActivityAnalyticsViewModel::publish(const Operation& operation, TaskResult result) {
        switch (operation.kind) {
        case RequestKind::Dashboard: {
            const auto& value = std::get<DashboardPayload>(result);
            dashboard_ = value.model;
            emit dashboardChanged();
            for (const auto& unavailable : value.unavailableMetrics) {
                emit metricUnavailable(static_cast<int>(unavailable.metric), unavailable.reason);
            }
            break;
        }
        case RequestKind::CustomSeries: {
            const auto& value = std::get<CustomSeriesPayload>(result);
            customSeries_ = value.model;
            emit customSeriesChanged();
            if (value.unavailable) {
                emit metricUnavailable(static_cast<int>(value.metric), value.unavailableReason);
            }
            break;
        }
        case RequestKind::DimensionValues:
            dimensionValues_ = dimensionMap(std::get<domain::AnalyticsDimensionValues>(result));
            emit dimensionValuesChanged();
            break;
        case RequestKind::Availability: {
            const auto& values = std::get<std::vector<domain::AnalyticsMetricAvailability>>(result);
            availability_ = availabilityList(values);
            emit availabilityChanged();
            for (const auto& value : values) {
                if (!value.available) {
                    emit metricUnavailable(static_cast<int>(value.metric),
                                           QString::fromStdString(value.reason));
                }
            }
            break;
        }
        case RequestKind::WarningWindowLoad:
        case RequestKind::WarningWindowSave: {
            const auto& value = std::get<WarningWindowPayload>(result);
            const auto next = optionalInt(value.days);
            if (warningWindowDays_ != next) {
                warningWindowDays_ = next;
                emit warningWindowDaysChanged();
            }
            break;
        }
        }
    }

    void ActivityAnalyticsViewModel::clearModels(const bool clearSettings) {
        if (!dashboard_.isEmpty()) {
            dashboard_.clear();
            emit dashboardChanged();
        }
        if (!customSeries_.isEmpty()) {
            customSeries_.clear();
            emit customSeriesChanged();
        }
        if (!dimensionValues_.isEmpty()) {
            dimensionValues_.clear();
            emit dimensionValuesChanged();
        }
        if (!availability_.isEmpty()) {
            availability_.clear();
            emit availabilityChanged();
        }
        if (clearSettings && warningWindowDays_.isValid()) {
            warningWindowDays_.clear();
            emit warningWindowDaysChanged();
        }
    }

    void ActivityAnalyticsViewModel::invalidate(const bool clearSettings) {
        ++generation_;
        latestOperationIds_.fill(0);
        stopAll();
        setErrorMessage({});
        setState(false, false);
        // Before the models: the handlers of their change signals read the status.
        if (std::ranges::any_of(requestStatuses_, [](const RequestStatus status) {
                return status != RequestStatus::Idle;
            })) {
            requestStatuses_.fill(RequestStatus::Idle);
            emit requestStatusChanged();
        }
        clearModels(clearSettings);
        emit invalidated();
    }

    void ActivityAnalyticsViewModel::rejectSelection(const std::exception& error,
                                                     const std::optional<RequestKind> kind) {
        const auto message = invalidSelectionMessage(error.what());
        setErrorMessage(message, kind);
        if (kind.has_value()) {
            setRequestStatus(*kind, RequestStatus::Failed);
        }
        emit failed(message);
    }

    void ActivityAnalyticsViewModel::setRequestStatus(const RequestKind kind,
                                                      const RequestStatus status) {
        auto& current = requestStatuses_.at(slotOf(kind));
        if (current == status) {
            return;
        }
        current = status;
        emit requestStatusChanged();
    }

    void ActivityAnalyticsViewModel::setState(const bool nowLoading, const bool nowCanceling) {
        if (loading_ == nowLoading && canceling_ == nowCanceling) {
            return;
        }
        loading_ = nowLoading;
        canceling_ = nowCanceling;
        emit stateChanged();
    }

    void ActivityAnalyticsViewModel::setErrorMessage(QString message,
                                                     const std::optional<RequestKind> kind) {
        errorSlot_ =
            kind.has_value() && !message.isEmpty() ? std::optional{slotOf(*kind)} : std::nullopt;
        if (errorMessage_ == message) {
            return;
        }
        errorMessage_ = std::move(message);
        emit errorMessageChanged();
    }

    // A message with no kind (an export, a helper) goes with any request, as it always did.
    void ActivityAnalyticsViewModel::clearErrorMessageOf(const RequestKind kind) {
        if (!errorSlot_.has_value() || *errorSlot_ == slotOf(kind)) {
            setErrorMessage({});
        }
    }

} // namespace ssa::presentation
