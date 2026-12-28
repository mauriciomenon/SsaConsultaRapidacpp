// Implementation of SqliteStageIndicatorPort: one aggregate over the searched rows, the "Status
// prazo" classes of the overdue stage, the SSAs of one stage over the same rows and, for a search
// of the whole base, the stored weekly stock of the analytics sidecar.

#include "infra/sqlite/SqliteStageIndicatorPort.h"

#include "domain/ActivityAnalyticsTypes.h"
#include "infra/sqlite/SqliteActivityAnalyticsProjection.h"
#include "infra/sqlite/SqliteConnection.h"
#include "infra/sqlite/SqliteProgressHandler.h"
#include "query/SqlQueryBuilder.h"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace ssa::infra::sqlite {

    namespace {

        // "situacao IN (codes)" read as the analytics stock predicates read it
        // (SqliteActivityAnalyticsProjection kMetrics): trimmed, without case.
        std::string stateIn(const std::span<const std::string_view> codes) {
            std::string list;
            for (const auto code : codes) {
                list += (list.empty() ? "'" : ", '") + std::string{code} + "'";
            }
            return "UPPER(TRIM(COALESCE(situacao, ''))) IN (" + list + ")";
        }

        std::string countWhere(const std::span<const std::string_view> codes,
                               const std::string& alsoTrue = {}) {
            return "COUNT(CASE WHEN " + stateIn(codes) +
                   (alsoTrue.empty() ? "" : " AND " + alsoTrue) + " THEN 1 END)";
        }

        std::string filled(const std::string_view column) {
            return "TRIM(COALESCE(" + std::string{column} + ", '')) <> ''";
        }

        // The columns of the aggregate before the stages: rows, deviation (R02) and the wait
        // after a partial execution (R07; P196).
        constexpr int kFirstStageColumn = 3;

        void bindFrom(SqliteStatement& statement, const int first,
                      const std::vector<std::string>& bindings) {
            int index = first;
            for (const auto& binding : bindings) {
                statement.bindTextOneBased(index++, binding);
            }
        }

        // The stock metric of the analytics sidecar that keeps a stage's past weeks; its predicate
        // is the stage's codes. Nothing keeps the emission approval stock.
        std::string_view snapshotMetric(const domain::SsaStage stage) {
            switch (stage) {
            case domain::SsaStage::Emission:
                return {};
            case domain::SsaStage::Planning:
                return "apl";
            case domain::SsaStage::Programming:
                return "apg";
            case domain::SsaStage::Execution:
                return "spg";
            }
            throw std::invalid_argument("unknown SSA stage");
        }

        // The "Status prazo" text and the offset of the analytics projection (data_limite minus
        // the observed day, bound as the first parameter; NULL without a date): the two inputs
        // of domain::classifyDeadline (contract 9.7).
        constexpr std::string_view kDeadlineInputsSql =
            "TRIM(COALESCE(status_execucao_prazo, '')), CASE WHEN "
            "julianday(NULLIF(TRIM(COALESCE(data_limite, '')), '')) IS NULL THEN NULL ELSE "
            "CAST(julianday(TRIM(data_limite)) - julianday(?) AS INTEGER) END";

        // The class of the deadline inputs read at `column` and `column + 1`. The warning window
        // only splits the classes that are not overdue.
        domain::DeadlineClass deadlineClassAt(const SqliteStatement& statement, const int column) {
            const auto offset =
                sqlite3_column_type(statement.handle(), column + 1) == SQLITE_NULL
                    ? std::optional<int>{}
                    : std::optional<int>{static_cast<int>(statement.columnInt64(column + 1))};
            return domain::classifyDeadline(statement.columnText(column), offset, 0);
        }

        // The rows of `codes` that the "Status prazo" rule of the program
        // (domain::classifyDeadline, contract 9.7) calls overdue; empty when no row has a known
        // class.
        std::optional<std::int64_t> overdueCount(sqlite3* db, const query::SqlQuery& rows,
                                                 const std::span<const std::string_view> codes,
                                                 const std::string& observedDate,
                                                 const std::stop_token& stopToken,
                                                 const std::atomic_bool* cancel) {
            SqliteStatement deadlines(db,
                                      "SELECT " + std::string{kDeadlineInputsSql} +
                                          ", COUNT(*) FROM (" + rows.sql + ") WHERE " +
                                          stateIn(codes) + " GROUP BY 1, 2",
                                      cancel);
            deadlines.bindTextOneBased(1, observedDate);
            bindFrom(deadlines, 2, rows.bindings);
            std::int64_t overdue = 0;
            bool known = false;
            while (deadlines.step()) {
                throwIfCanceled(stopToken);
                const auto deadlineClass = deadlineClassAt(deadlines, 0);
                known = known || deadlineClass != domain::DeadlineClass::NotApplicableOrUnknown;
                if (deadlineClass == domain::DeadlineClass::Overdue) {
                    overdue += deadlines.columnInt64(2);
                }
            }
            return known ? std::optional{overdue} : std::nullopt;
        }

        // A date column as a day number, NULL when empty or not a date.
        std::string dayOf(const std::string_view column) {
            return "julianday(NULLIF(TRIM(COALESCE(" + std::string{column} + ", '')), ''))";
        }

        // ORDER BY of a card's list (domain::StageSsaOrder). The worst case of an overdue stage
        // is the oldest deadline; of the others, the oldest registration. Ties: SSA number.
        // Owner 2026-12-17 (questionnaire P182 item 2, "Atrasadas primeiro"): stageSsas then moves
        // the overdue rows of that order to the top, as only classifyDeadline tells them apart.
        std::string listOrderBy(const domain::StageSsaOrder order, const bool overdueStage) {
            switch (order) {
            case domain::StageSsaOrder::WorstCase: {
                const auto day = dayOf(overdueStage ? "data_limite" : "data_cadastro");
                return day + " IS NULL, " + day + ", numero_ssa";
            }
            case domain::StageSsaOrder::NumberAscending:
                return "numero_ssa";
            case domain::StageSsaOrder::NumberDescending:
                return "numero_ssa DESC";
            case domain::StageSsaOrder::LocationAscending:
                return "COALESCE(localizacao_codigo, '') COLLATE NOCASE, numero_ssa";
            case domain::StageSsaOrder::LocationDescending:
                return "COALESCE(localizacao_codigo, '') COLLATE NOCASE DESC, numero_ssa";
            }
            throw std::invalid_argument("unknown stage list order");
        }

        // The sidecar holds the projection schema this build writes.
        bool snapshotsReadable(sqlite3* db, const std::atomic_bool* cancel) {
            {
                SqliteStatement tables(
                    db,
                    "SELECT COUNT(*) FROM analytics.sqlite_schema WHERE type = 'table' AND name IN "
                    "('activity_analytics_meta', 'activity_analytics_snapshot', "
                    "'activity_analytics_point')",
                    cancel);
                if (!tables.step() || tables.columnInt64(0) != 3) {
                    return false;
                }
            }
            SqliteStatement version(db,
                                    "SELECT 1 FROM analytics.activity_analytics_meta "
                                    "WHERE dataset = 'SSA' AND schema_version = ?",
                                    cancel);
            version.bindInt64OneBased(1, SqliteActivityAnalyticsProjection::kSchemaVersion);
            return version.step();
        }

        // The last ISO weeks in a row of a stock metric, oldest first, as the imports stored
        // them; empty when one of them has no snapshot (missing data is never zero, contract
        // 6.3). Each SSA of a snapshot is in exactly one point of the executor role. Design
        // choice 2026-12-04 (P148 o5), proposed and not answered by the owner: empty too when
        // the newest week is older than the week before the one of `observedDate`, so an old
        // trend never reads as the current one.
        std::vector<std::int64_t> weeklyStock(sqlite3* db, const std::string_view metric,
                                              const std::string& observedDate,
                                              const std::atomic_bool* cancel) {
            SqliteStatement weeks(
                db,
                "SELECT CAST(julianday(snapshot.observed_date, '-6 days', 'weekday 1') AS "
                "INTEGER), "
                "snapshot.complete, (SELECT COALESCE(SUM(point.count), 0) FROM "
                "analytics.activity_analytics_point AS point WHERE point.dataset = "
                "snapshot.dataset AND point.observed_iso_week = snapshot.observed_iso_week AND "
                "point.metric = snapshot.metric AND point.person_role = 'executor'), "
                "CAST(julianday(?, '-6 days', 'weekday 1') AS INTEGER) FROM "
                "analytics.activity_analytics_snapshot AS snapshot WHERE snapshot.dataset = 'SSA' "
                "AND snapshot.metric = ? ORDER BY snapshot.observed_iso_week DESC LIMIT ?",
                cancel);
            weeks.bindTextOneBased(1, observedDate);
            weeks.bindTextOneBased(2, std::string{metric});
            weeks.bindInt64OneBased(3, static_cast<long long>(domain::kStageTrendWeeks));
            std::vector<std::int64_t> newestFirst;
            long long monday = 0;
            while (weeks.step()) {
                // Columns 0 and 3 are the day numbers of the Mondays of the snapshot week and of
                // the observed day's week.
                const bool previousWeek = newestFirst.empty()
                                              ? weeks.columnInt64(0) >= weeks.columnInt64(3) - 7
                                              : weeks.columnInt64(0) == monday - 7;
                if (!previousWeek || weeks.columnInt64(1) != 1) {
                    return {};
                }
                monday = weeks.columnInt64(0);
                newestFirst.push_back(weeks.columnInt64(2));
            }
            if (newestFirst.size() != domain::kStageTrendWeeks) {
                return {};
            }
            return {newestFirst.rbegin(), newestFirst.rend()};
        }

    } // namespace

    SqliteStageIndicatorPort::SqliteStageIndicatorPort(std::filesystem::path databasePath)
        : databasePath_(std::move(databasePath)) {}

    std::vector<domain::StageIndicator>
    SqliteStageIndicatorPort::stageIndicators(const domain::SsaPageRequest& request,
                                              const std::string& observedDate,
                                              const std::stop_token stopToken) const {
        // The browse compilation of the request. shortcut: without the search index, an
        // accelerator only (every query applies the LIKE predicate too); share the repository's
        // index if a general search counts slowly.
        const query::SqlQueryBuilder builder;
        // A request that adds no condition searches the whole base, the population of the weekly
        // snapshots: they cannot follow a filter.
        const bool wholeBase = builder.buildCount(request).sql == builder.buildCount({}).sql;
        throwIfCanceled(stopToken);
        SqliteConnection connection(databasePath_);
        SqliteBusyHandler busy(connection.handle(), stopToken, kMainWindowReadBusyWait);
        SqliteProgressHandler progress(connection.handle(), stopToken);
        const auto* cancel = busy.cancellationObserved();

        std::vector<domain::StageIndicator> indicators;
        bool hasRows = false;
        {
            SqliteReadTransaction transaction(connection.handle(), stopToken, cancel);
            const auto deviationMarked = filled(domain::kDeviationMarkColumnKey);
            std::string projection =
                "COUNT(*), " + countWhere(domain::kDeviationCodes, deviationMarked) + ", " +
                countWhere(domain::kDeviationCodes, "NOT " + deviationMarked + " AND " +
                                                        filled(domain::kPartialMarkColumnKey));
            for (const auto& definition : domain::kStageDefinitions) {
                projection += ", " + countWhere(definition.codes);
            }
            const auto counts = builder.buildSnapshotRows(request, projection);
            SqliteStatement totals(connection.handle(), counts.sql, cancel);
            bindFrom(totals, 1, counts.bindings);
            if (!totals.step()) {
                throw std::runtime_error("sqlite stage count query did not return a result");
            }
            hasRows = totals.columnInt64(0) > 0;

            for (std::size_t index = 0; index < domain::kStageDefinitions.size(); ++index) {
                throwIfCanceled(stopToken);
                const auto& definition = domain::kStageDefinitions[index];
                auto& indicator = indicators.emplace_back();
                indicator.stage = definition.stage;
                if (!hasRows) {
                    continue;
                }
                const auto value = totals.columnInt64(static_cast<int>(index) + kFirstStageColumn);
                indicator.value = value;
                switch (definition.lateRule) {
                case domain::StageLateRule::None:
                    break;
                case domain::StageLateRule::Deviation:
                    indicator.late = totals.columnInt64(1);
                    indicator.partial = totals.columnInt64(2);
                    break;
                case domain::StageLateRule::Overdue:
                    indicator.late =
                        value == 0
                            ? std::optional<std::int64_t>{0}
                            : overdueCount(
                                  connection.handle(),
                                  builder.buildSnapshotRows(
                                      request, "situacao, status_execucao_prazo, data_limite"),
                                  definition.codes, observedDate, stopToken, cancel);
                    break;
                }
            }
            transaction.commit();
        }

        // Owner 2026-12-09 (analytics menu disabled): the sidecar is attached only after the
        // whole-base count, in a read of its own. Held during that count (seconds on a cold
        // disk), it kept the startup capture of a new week from committing past its 3 s wait.
        if (hasRows && wholeBase) {
            SqliteActivityAnalyticsProjection::attachSidecar(connection.handle(), cancel);
            SqliteReadTransaction transaction(connection.handle(), stopToken, cancel);
            if (snapshotsReadable(connection.handle(), cancel)) {
                for (auto& indicator : indicators) {
                    if (const auto metric = snapshotMetric(indicator.stage); !metric.empty()) {
                        indicator.trend =
                            weeklyStock(connection.handle(), metric, observedDate, cancel);
                    }
                }
            }
            transaction.commit();
        }
        return indicators;
    }

    domain::StageSsaList SqliteStageIndicatorPort::stageSsas(
        const domain::SsaPageRequest& request, const domain::SsaStage stage,
        const std::size_t rowLimit, const domain::StageSsaOrder order,
        const std::string& observedDate, const std::stop_token stopToken) const {
        const auto definition =
            std::ranges::find(domain::kStageDefinitions, stage, &domain::StageDefinition::stage);
        if (definition == domain::kStageDefinitions.end()) {
            throw std::invalid_argument("unknown SSA stage");
        }
        // LIMIT 0 would return no row to read the total from.
        if (rowLimit == 0) {
            throw std::invalid_argument("stage SSA list limit must be above zero");
        }
        // Only the stage with the "Status prazo" rule marks overdue rows (P182 (2)).
        const bool overdueStage = definition->lateRule == domain::StageLateRule::Overdue;
        // Its worst case puts the overdue rows first (owner 2026-12-17), so the limit is applied
        // after reading the stage's rows, not in the SQL.
        const bool overdueFirst = overdueStage && order == domain::StageSsaOrder::WorstCase;
        // The rows stageIndicators counts, narrowed by the same predicate as the stage's count.
        // COUNT(*) OVER () is taken before LIMIT: every SSA of the card, also past the limit.
        std::string columns = "numero_ssa, localizacao_codigo, descricao_ssa, situacao";
        if (overdueStage) {
            columns += ", status_execucao_prazo, data_limite";
        } else if (order == domain::StageSsaOrder::WorstCase) {
            columns += ", data_cadastro";
        }
        const query::SqlQueryBuilder builder;
        const auto rows = builder.buildSnapshotRows(request, columns);
        throwIfCanceled(stopToken);
        SqliteConnection connection(databasePath_);
        SqliteBusyHandler busy(connection.handle(), stopToken, kMainWindowReadBusyWait);
        SqliteProgressHandler progress(connection.handle(), stopToken);
        SqliteStatement statement(
            connection.handle(),
            "SELECT numero_ssa, localizacao_codigo, descricao_ssa, " +
                (overdueStage ? std::string{kDeadlineInputsSql} : std::string{"'', NULL"}) +
                ", COUNT(*) OVER () FROM (" + rows.sql + ") WHERE " + stateIn(definition->codes) +
                " ORDER BY " + listOrderBy(order, overdueStage) + (overdueFirst ? "" : " LIMIT ?"),
            busy.cancellationObserved());
        int parameter = 1;
        if (overdueStage) {
            statement.bindTextOneBased(parameter++, observedDate);
        }
        bindFrom(statement, parameter, rows.bindings);
        if (!overdueFirst) {
            statement.bindInt64OneBased(parameter + static_cast<int>(rows.bindings.size()),
                                        static_cast<long long>(rowLimit));
        }
        // Columns of the SELECT above: number, location, description, the two deadline inputs
        // (status at kDeadlineColumn, offset after it) and the total.
        constexpr int kNumberColumn = 0;
        constexpr int kLocationColumn = 1;
        constexpr int kDescriptionColumn = 2;
        constexpr int kDeadlineColumn = 3;
        constexpr int kTotalColumn = 5;
        domain::StageSsaList list;
        while (statement.step()) {
            throwIfCanceled(stopToken);
            list.rows.push_back({statement.columnText(kNumberColumn),
                                 statement.columnText(kLocationColumn),
                                 statement.columnText(kDescriptionColumn),
                                 overdueStage && deadlineClassAt(statement, kDeadlineColumn) ==
                                                     domain::DeadlineClass::Overdue});
            list.total = statement.columnInt64(kTotalColumn);
        }
        if (overdueFirst) {
            std::ranges::stable_partition(list.rows, &domain::StageSsa::overdue);
            list.rows.resize(std::min(list.rows.size(), rowLimit));
        }
        return list;
    }

} // namespace ssa::infra::sqlite
