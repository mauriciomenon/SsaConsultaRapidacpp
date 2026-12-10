// Implementation of ActivityAnalyticsSqlBuilder: metric keys and the text of the analytics queries.
#include "query/ActivityAnalyticsSqlBuilder.h"

#include "query/SqlQueryText.h"

#include <sstream>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace ssa::query {

    namespace {

        constexpr std::string_view kAnalyticsSnapshotTable = "activity_analytics_snapshot";
        constexpr std::string_view kAnalyticsPointTable = "activity_analytics_point";
        constexpr std::string_view kUnassigned = domain::kUnassignedDimension;

        bool isEventMetric(const domain::AnalyticsMetric metric) noexcept {
            return metric == domain::AnalyticsMetric::Registered ||
                   metric == domain::AnalyticsMetric::Executed ||
                   metric == domain::AnalyticsMetric::Issued;
        }

        std::string metricKey(const domain::AnalyticsMetric metric) {
            switch (metric) {
            case domain::AnalyticsMetric::Registered:
                return "registered";
            case domain::AnalyticsMetric::Executed:
                return "executed";
            case domain::AnalyticsMetric::PartialAttention:
                return "partial_attention";
            case domain::AnalyticsMetric::Spg:
                return "spg";
            case domain::AnalyticsMetric::Apg:
                return "apg";
            case domain::AnalyticsMetric::Apl:
                return "apl";
            case domain::AnalyticsMetric::Pending:
                return "pending";
            case domain::AnalyticsMetric::Issued:
                return "issued";
            case domain::AnalyticsMetric::PendingDeadline:
                return "pending_deadline";
            }
            throw std::invalid_argument("unknown analytics metric");
        }

        std::string personRoleKey(const domain::PersonRole role) {
            switch (role) {
            case domain::PersonRole::Requester:
                return "requester";
            case domain::PersonRole::Planner:
                return "planner";
            case domain::PersonRole::Executor:
                return "executor";
            }
            throw std::invalid_argument("unknown analytics person role");
        }

        std::string personColumn(const domain::PersonRole role) {
            switch (role) {
            case domain::PersonRole::Requester:
                return quoteColumnIdentifier("solicitante");
            case domain::PersonRole::Planner:
                return quoteColumnIdentifier("responsavel_programacao");
            case domain::PersonRole::Executor:
                return quoteColumnIdentifier("responsavel_execucao");
            }
            throw std::invalid_argument("unknown analytics person role");
        }

        std::string sectorColumn(const domain::AnalyticsRequest& request) {
            return quoteColumnIdentifier(
                std::string{analyticsSectorColumn(request.metric, request.personRole)});
        }

        std::string normalizedDimension(const std::string& column) {
            return "COALESCE(NULLIF(UPPER(TRIM(COALESCE(" + column + ", ''))), ''), '" +
                   std::string{kUnassigned} + "')";
        }

        std::string normalizedPerson(const std::string& column) {
            return "COALESCE(NULLIF(TRIM(COALESCE(" + column + ", '')), ''), '" +
                   std::string{kUnassigned} + "')";
        }

        // A named division sorts where its prefix always sorted (SMIN where IEE was).
        std::string divisionOrderSql(const std::string& division) {
            std::string sql = "CASE " + division;
            for (const auto& [code, name] : domain::kDivisionPrefixes) {
                sql += " WHEN '" + std::string{name} + "' THEN '" + std::string{code} + "'";
            }
            return sql + " ELSE " + division + " END COLLATE NOCASE";
        }

        std::string weekExpression(const std::string& column) {
            return canonicalIsoWeekSqlExpression(column);
        }

        // Executed membership follows closed executed statuses already used by pending
        // stock (NOT IN SCA/SES/STE), minus SCA which is cancellation rather than execution.
        // Since P137 pending also leaves out SCC (cancelled at registration, not executed).
        std::string executedMembershipSql() {
            return "UPPER(TRIM(COALESCE(" + quoteColumnIdentifier("situacao") +
                   ", ''))) IN ('STE', 'SES')";
        }

        // The week an SSA was executed is semana_executada and nothing else: the programmed week
        // is a plan and the registration week is when it was opened, never an execution. An
        // STE/SES row without an execution week is not counted in any week.
        std::string executedEventWeekExpression() {
            return weekExpression(quoteColumnIdentifier("semana_executada"));
        }

        std::string eventWeekExpression(const domain::AnalyticsMetric metric) {
            switch (metric) {
            case domain::AnalyticsMetric::Registered:
            case domain::AnalyticsMetric::Issued:
                return weekExpression(quoteColumnIdentifier("semana_cadastro"));
            case domain::AnalyticsMetric::Executed:
                return executedEventWeekExpression();
            default:
                throw std::invalid_argument("stock analytics has no event week column");
            }
        }

        std::string eventMembershipSql(const domain::AnalyticsMetric metric) {
            if (metric == domain::AnalyticsMetric::Executed) {
                return executedMembershipSql();
            }
            return {};
        }

        std::string isoThursdayExpression(const std::string& isoYearWeek) {
            const auto year = "((" + isoYearWeek + ") / 100)";
            const auto week = "((" + isoYearWeek + ") % 100)";
            const auto januaryFourth = "printf('%04d-01-04', " + year + ")";
            const auto mondayOffset =
                "((CAST(strftime('%w', " + januaryFourth + ") AS INTEGER) + 6) % 7)";
            const auto thursdayOffset = "((" + week + " - 1) * 7 + 3 - " + mondayOffset + ")";
            return "date(" + januaryFourth + ", printf('%+d days', " + thursdayOffset + "))";
        }

        std::string validIsoWeekExpression(const std::string& isoYearWeek) {
            const auto year = "((" + isoYearWeek + ") / 100)";
            const auto week = "((" + isoYearWeek + ") % 100)";
            return "(" + year + " BETWEEN 1900 AND 2999 AND " + week +
                   " BETWEEN 1 AND 53 AND CAST(strftime('%Y', " +
                   isoThursdayExpression(isoYearWeek) + ") AS INTEGER) = " + year + ')';
        }

        std::string registrationWeekExpression() {
            const auto column = quoteColumnIdentifier("semana_cadastro");
            return canonicalIsoWeekSqlExpression(column);
        }

        std::string numberExpression() {
            return "TRIM(COALESCE(" + quoteColumnIdentifier("numero_ssa") + ", ''))";
        }

        std::string bucketExpression(const std::string& isoYearWeek,
                                     const domain::TimeGrain grain) {
            switch (grain) {
            case domain::TimeGrain::WholePeriod:
                return "''";
            case domain::TimeGrain::IsoWeek:
                return "printf('%04d%02d', (" + isoYearWeek + ") / 100, (" + isoYearWeek +
                       ") % 100)";
            case domain::TimeGrain::IsoReferenceMonth: {
                return "strftime('%Y-%m', " + isoThursdayExpression(isoYearWeek) + ')';
            }
            }
            throw std::invalid_argument("unknown analytics time grain");
        }

        // A dimension outside the breakdown is projected empty and left out of the grouping; the
        // selection filter still reads it.
        std::string projectedDivision(const domain::Breakdown breakdown) {
            return domain::breakdownHasDivision(breakdown) ? "\"division\" AS \"division\""
                                                           : "'' AS \"division\"";
        }

        std::string projectedSector(const domain::Breakdown breakdown) {
            return domain::breakdownHasSector(breakdown) ? "\"sector\" AS \"sector\""
                                                         : "'' AS \"sector\"";
        }

        std::string projectedPerson(const domain::Breakdown breakdown) {
            return domain::breakdownHasPerson(breakdown) ? "\"person\" AS \"person\""
                                                         : "'' AS \"person\"";
        }

        std::string groupedDimensions(const domain::Breakdown breakdown) {
            std::string dimensions{"\"bucket_key\""};
            if (domain::breakdownHasDivision(breakdown)) {
                dimensions += ", \"division\"";
            }
            if (domain::breakdownHasSector(breakdown)) {
                dimensions += ", \"sector\"";
            }
            if (domain::breakdownHasPerson(breakdown)) {
                dimensions += ", \"person\"";
            }
            return dimensions + ", \"registration_cohort\", \"deadline_class\"";
        }

        void appendInFilter(std::ostringstream& where, bool& hasCondition,
                            const std::string_view column, const std::vector<std::string>& values,
                            std::vector<std::string>& bindings) {
            if (values.empty()) {
                return;
            }
            where << (hasCondition ? " AND " : " WHERE ") << '"' << column << "\" IN (";
            for (std::size_t index = 0; index < values.size(); ++index) {
                if (index != 0) {
                    where << ", ";
                }
                where << '?';
                bindings.push_back(values[index]);
            }
            where << ')';
            hasCondition = true;
        }

        std::string selectionWhere(const domain::AnalyticsRequest& request,
                                   std::vector<std::string>& bindings, const bool divisions,
                                   const bool sectors, const bool people) {
            std::ostringstream where;
            bool hasCondition = false;
            if (divisions) {
                appendInFilter(where, hasCondition, "division", request.divisions, bindings);
            }
            if (sectors) {
                appendInFilter(where, hasCondition, "sector", request.sectors, bindings);
            }
            if (people) {
                appendInFilter(where, hasCondition, "person", request.people, bindings);
            }
            return where.str();
        }

        // The source keeps only the current state of an SSA; codes compare without case.
        void appendStateFilter(std::ostringstream& sql, const std::vector<std::string>& states,
                               std::vector<std::string>& bindings) {
            if (states.empty()) {
                return;
            }
            sql << " AND UPPER(TRIM(COALESCE(" << quoteColumnIdentifier("situacao")
                << ", ''))) IN (";
            for (std::size_t index = 0; index < states.size(); ++index) {
                sql << (index == 0 ? "" : ", ") << "UPPER(TRIM(?))";
                bindings.push_back(states[index]);
            }
            sql << ')';
        }

        std::string registrationCohortExpression() {
            return "CASE WHEN \"registration_iso_week\" IS NULL THEN 'unknown' "
                   "WHEN \"registration_iso_week\" < CAST(? AS INTEGER) THEN 'before' "
                   "WHEN \"registration_iso_week\" <= CAST(? AS INTEGER) THEN 'in_period' "
                   "ELSE 'unknown' END";
        }

        std::string deadlineClassExpression(const domain::AnalyticsMetric metric) {
            if (metric != domain::AnalyticsMetric::PendingDeadline) {
                return "'not_applicable_or_unknown'";
            }
            // Same rule as domain::classifyDeadline; char(227) and char(195) are the accented A of
            // "Nao Aplica" (UPPER only folds ASCII).
            const std::string state = "UPPER(TRIM(COALESCE(\"deadline_source_state\", '')))";
            return "CASE WHEN " + state +
                   " IN ('FORA DE PRAZO', 'EXCEED TIME') THEN 'overdue' "
                   "WHEN " +
                   state +
                   " IN ('NAO SE APLICA', 'NAO APLICA', 'N' || char(227) || 'O APLICA', "
                   "'N' || char(195) || 'O APLICA') THEN 'not_applicable_or_unknown' "
                   "WHEN \"deadline_offset_days\" < 0 THEN 'overdue' "
                   "WHEN \"deadline_offset_days\" BETWEEN 0 AND ? THEN 'warning' "
                   "WHEN \"deadline_offset_days\" > ? THEN 'on_time' "
                   "WHEN \"deadline_offset_days\" IS NULL AND " +
                   state +
                   " IN ('DENTRO DO PRAZO', 'IN TIME') THEN 'on_time_status' "
                   "ELSE 'not_applicable_or_unknown' END";
        }

        void appendCohortBindings(const domain::AnalyticsRequest& request,
                                  std::vector<std::string>& bindings) {
            bindings.push_back(std::to_string(domain::toIsoYearWeek(request.period.first)));
            bindings.push_back(std::to_string(domain::toIsoYearWeek(request.period.last)));
        }

        SqlQuery buildEventSeries(const domain::AnalyticsRequest& request,
                                  const std::string& sourceTable,
                                  const SqlWhereClause& sourceFilter = {},
                                  const bool collapseRegistrationCohorts = false) {
            const auto week = eventWeekExpression(request.metric);
            const auto membership = eventMembershipSql(request.metric);
            const auto sector = sectorColumn(request);
            const auto bucket = bucketExpression("\"event_iso_week\"", request.grain);
            const auto periodFirst = std::to_string(domain::toIsoYearWeek(request.period.first));
            const auto periodLast = std::to_string(domain::toIsoYearWeek(request.period.last));

            std::vector<std::string> bindings;
            std::ostringstream sql;
            // Period bounds apply on the source table so SQLite can use week indexes.
            // Bindings follow placeholder order: sourceFilter first, then period.
            sql << "WITH event_rows AS (SELECT " << week << " AS \"event_iso_week\", "
                << analyticsDivisionSql(sector) << " AS \"division\", "
                << normalizedDimension(sector) << " AS \"sector\", "
                << normalizedPerson(personColumn(request.personRole)) << " AS \"person\", "
                << registrationWeekExpression() << " AS \"registration_iso_week\", "
                << numberExpression() << " AS \"ssa_number\" FROM " << sourceTable << " WHERE "
                << numberExpression() << " <> ''";
            if (!membership.empty()) {
                sql << " AND " << membership;
            }
            if (!sourceFilter.sql.empty()) {
                sql << " AND (" << sourceFilter.sql << ')';
                bindings.insert(bindings.end(), sourceFilter.bindings.begin(),
                                sourceFilter.bindings.end());
            }
            if (request.metric == domain::AnalyticsMetric::Registered ||
                request.metric == domain::AnalyticsMetric::Issued) {
                sql << " AND " << quoteColumnIdentifier("semana_cadastro") << " BETWEEN ? AND ?"
                    << " AND " << week << " IS NOT NULL";
            } else {
                sql << " AND " << week << " BETWEEN CAST(? AS INTEGER) AND CAST(? AS INTEGER)"
                    << " AND " << week << " IS NOT NULL";
            }
            bindings.push_back(periodFirst);
            bindings.push_back(periodLast);
            appendStateFilter(sql, request.states, bindings);
            sql << "), classified_rows AS (SELECT \"event_iso_week\", \"division\", \"sector\", "
                   "\"person\", \"registration_iso_week\", \"ssa_number\", ";
            if (collapseRegistrationCohorts) {
                sql << "'unknown'";
            } else {
                sql << registrationCohortExpression();
                appendCohortBindings(request, bindings);
            }
            sql << " AS \"registration_cohort\" FROM event_rows) ";
            sql << "SELECT " << bucket << " AS \"bucket_key\", "
                << projectedDivision(request.breakdown) << ", "
                << projectedSector(request.breakdown) << ", " << projectedPerson(request.breakdown)
                << ", \"registration_cohort\" AS \"registration_cohort\", "
                << "'not_applicable_or_unknown' AS \"deadline_class\", "
                << "NULL AS \"observed_iso_week\", '' AS \"source_revision\", "
                   "COUNT(DISTINCT \"ssa_number\") AS \"count\" "
                << "FROM classified_rows";
            sql << selectionWhere(request, bindings, true, true, true);
            sql << " GROUP BY " << groupedDimensions(request.breakdown)
                << " ORDER BY \"bucket_key\", " << divisionOrderSql("\"division\"")
                << ", \"sector\" COLLATE NOCASE, \"person\" COLLATE "
                   "NOCASE, \"registration_cohort\", \"deadline_class\"";
            return {sql.str(), std::move(bindings)};
        }

        std::string stockSelectionCte(const domain::AnalyticsRequest& request,
                                      const std::string& dataset,
                                      std::vector<std::string>& bindings,
                                      const bool requireComplete = true) {
            const auto first = std::to_string(domain::toIsoYearWeek(request.period.first));
            const auto last = std::to_string(domain::toIsoYearWeek(request.period.last));
            const std::string completeFilter =
                requireComplete ? " AND \"complete\" = 1" : std::string{};
            bindings.push_back(dataset);
            bindings.push_back(metricKey(request.metric));

            std::ostringstream sql;
            const auto snapshotTable = quoteTableIdentifier(std::string{kAnalyticsSnapshotTable});
            if (request.grain == domain::TimeGrain::WholePeriod) {
                bindings.push_back(last);
                sql << "eligible_snapshots AS (SELECT *, '' AS \"bucket_key\", "
                       "ROW_NUMBER() OVER (ORDER BY \"observed_iso_week\" DESC) AS \"rank\" FROM "
                    << snapshotTable
                    << " WHERE \"dataset\" = ? AND \"metric\" = ? AND "
                       "\"observed_iso_week\" <= ?"
                    << completeFilter
                    << "), "
                       "selected_snapshots AS (SELECT * FROM eligible_snapshots WHERE \"rank\" = "
                       "1)";
                return sql.str();
            }

            bindings.push_back(first);
            bindings.push_back(last);
            const auto bucket = bucketExpression("\"observed_iso_week\"", request.grain);
            if (request.grain == domain::TimeGrain::IsoWeek) {
                sql << "selected_snapshots AS (SELECT *, " << bucket << " AS \"bucket_key\" FROM "
                    << snapshotTable
                    << " WHERE \"dataset\" = ? AND \"metric\" = ? AND "
                       "\"observed_iso_week\" BETWEEN ? AND ?"
                    << completeFilter << ')';
                return sql.str();
            }

            sql << "eligible_snapshots AS (SELECT *, " << bucket
                << " AS \"bucket_key\", ROW_NUMBER() OVER (PARTITION BY " << bucket
                << " ORDER BY \"observed_iso_week\" DESC) AS \"rank\" FROM " << snapshotTable
                << " WHERE \"dataset\" = ? AND \"metric\" = ? AND "
                   "\"observed_iso_week\" BETWEEN ? AND ?"
                << completeFilter
                << "), "
                   "selected_snapshots AS (SELECT * FROM eligible_snapshots WHERE \"rank\" = 1)";
            return sql.str();
        }

        SqlQuery buildStockSeries(const domain::AnalyticsRequest& request,
                                  const std::string& dataset) {
            std::vector<std::string> bindings;
            std::ostringstream sql;
            sql << "WITH " << stockSelectionCte(request, dataset, bindings)
                << ", stock_rows AS (SELECT snapshots.\"bucket_key\", "
                   "snapshots.\"observed_iso_week\", snapshots.\"source_revision\", "
                << analyticsDivisionSql("points.\"sector\"")
                << " AS \"division\", points.\"sector\", "
                   "points.\"person\", points.\"registration_iso_week\", "
                   "points.\"deadline_source_state\", points.\"deadline_offset_days\", "
                   "points.\"count\" FROM selected_snapshots AS snapshots JOIN "
                << quoteTableIdentifier(std::string{kAnalyticsPointTable})
                << " AS points ON points.\"dataset\" = snapshots.\"dataset\" AND "
                   "points.\"metric\" = snapshots.\"metric\" AND "
                   "points.\"observed_iso_week\" = snapshots.\"observed_iso_week\" WHERE "
                   "points.\"person_role\" = ?), classified_rows AS (SELECT *, "
                << registrationCohortExpression() << " AS \"registration_cohort\", "
                << deadlineClassExpression(request.metric)
                << " AS \"deadline_class\" FROM stock_rows) ";
            bindings.push_back(personRoleKey(request.personRole));
            appendCohortBindings(request, bindings);
            if (request.metric == domain::AnalyticsMetric::PendingDeadline) {
                if (!request.warningWindowDays.has_value()) {
                    throw std::logic_error("validated deadline analytics lacks a warning window");
                }
                const auto window = std::to_string(request.warningWindowDays.value());
                bindings.push_back(window);
                bindings.push_back(window);
            }
            sql << "SELECT \"bucket_key\" AS \"bucket_key\", "
                << projectedDivision(request.breakdown) << ", "
                << projectedSector(request.breakdown) << ", " << projectedPerson(request.breakdown)
                << ", \"registration_cohort\" AS \"registration_cohort\", "
                   "\"deadline_class\" AS \"deadline_class\", "
                   "MAX(\"observed_iso_week\") AS \"observed_iso_week\", "
                   "\"source_revision\" AS \"source_revision\", "
                   "SUM(\"count\") AS \"count\" FROM classified_rows";
            sql << selectionWhere(request, bindings, true, true, true);
            sql << " GROUP BY " << groupedDimensions(request.breakdown) << ", \"source_revision\""
                << " ORDER BY \"bucket_key\", " << divisionOrderSql("\"division\"")
                << ", \"sector\" COLLATE NOCASE, \"person\" COLLATE "
                   "NOCASE, \"registration_cohort\", \"deadline_class\"";
            return {sql.str(), std::move(bindings)};
        }

        struct DimensionBase final {
            std::string sql;
            std::vector<std::string> bindings;
        };

        DimensionBase buildEventDimensionBase(const domain::AnalyticsRequest& request,
                                              const std::string& sourceTable) {
            const auto week = eventWeekExpression(request.metric);
            const auto membership = eventMembershipSql(request.metric);
            const auto sector = sectorColumn(request);
            std::ostringstream sql;
            sql << "WITH dimension_rows AS (SELECT " << analyticsDivisionSql(sector)
                << " AS \"division\", " << normalizedDimension(sector) << " AS \"sector\", "
                << normalizedPerson(personColumn(request.personRole)) << " AS \"person\" FROM "
                << sourceTable << " WHERE " << numberExpression() << " <> ''";
            if (!membership.empty()) {
                sql << " AND " << membership;
            }
            if (request.metric == domain::AnalyticsMetric::Registered ||
                request.metric == domain::AnalyticsMetric::Issued) {
                sql << " AND " << quoteColumnIdentifier("semana_cadastro") << " BETWEEN ? AND ?"
                    << " AND " << week << " IS NOT NULL";
            } else {
                sql << " AND " << week << " BETWEEN CAST(? AS INTEGER) AND CAST(? AS INTEGER)"
                    << " AND " << week << " IS NOT NULL";
            }
            std::vector<std::string> bindings{
                std::to_string(domain::toIsoYearWeek(request.period.first)),
                std::to_string(domain::toIsoYearWeek(request.period.last))};
            // Owner 2026-12-08 (questionnaire item 24): the lists and the person areas read the
            // rows the chart counts, so the same current states as buildEventSeries.
            appendStateFilter(sql, request.states, bindings);
            sql << ") ";
            return {sql.str(), std::move(bindings)};
        }

        DimensionBase buildStockDimensionBase(const domain::AnalyticsRequest& request,
                                              const std::string& dataset) {
            std::vector<std::string> bindings;
            std::ostringstream sql;
            sql << "WITH " << stockSelectionCte(request, dataset, bindings)
                << ", dimension_rows AS (SELECT " << analyticsDivisionSql("points.\"sector\"")
                << " AS \"division\", "
                   "points.\"sector\" AS \"sector\", points.\"person\" AS \"person\" FROM "
                   "selected_snapshots AS snapshots JOIN "
                << quoteTableIdentifier(std::string{kAnalyticsPointTable})
                << " AS points ON points.\"dataset\" = snapshots.\"dataset\" AND "
                   "points.\"metric\" = snapshots.\"metric\" AND "
                   "points.\"observed_iso_week\" = snapshots.\"observed_iso_week\" WHERE "
                   "points.\"person_role\" = ?) ";
            bindings.push_back(personRoleKey(request.personRole));
            return {sql.str(), std::move(bindings)};
        }

        SqlQuery dimensionQuery(const DimensionBase& base, const std::string_view valueColumn,
                                const domain::AnalyticsRequest& request, const bool divisions,
                                const bool sectors) {
            auto bindings = base.bindings;
            std::ostringstream sql;
            sql << base.sql << "SELECT DISTINCT \"" << valueColumn
                << "\" AS \"value\" FROM dimension_rows";
            sql << selectionWhere(request, bindings, divisions, sectors, false);
            sql << " ORDER BY "
                << (valueColumn == "division" ? divisionOrderSql("\"value\"")
                                              : std::string{"\"value\" COLLATE NOCASE"})
                << " ASC, \"value\" ASC";
            return {sql.str(), std::move(bindings)};
        }

        // The rows the dimension values and the person areas are read from.
        DimensionBase dimensionBase(const domain::AnalyticsRequest& request,
                                    const std::string& sourceTable, const std::string& dataset) {
            if (!domain::isValidPeriod(request.period)) {
                throw std::invalid_argument("analytics period is invalid");
            }
            static_cast<void>(metricKey(request.metric));
            return isEventMetric(request.metric)
                       ? buildEventDimensionBase(request, quoteTableIdentifier(sourceTable))
                       : buildStockDimensionBase(request, dataset);
        }

        std::string eventAvailabilitySql(const std::string_view metric, const std::string& week,
                                         const std::string_view sourceTable,
                                         const std::string& membership = {}) {
            auto valid = week + " IS NOT NULL AND " + numberExpression() + " <> ''";
            if (!membership.empty()) {
                valid += " AND " + membership;
            }
            return "SELECT '" + std::string{metric} + "' AS \"metric\", MIN(CASE WHEN " + valid +
                   " THEN " + week + " END) AS \"first_iso_week\", MAX(CASE WHEN " + valid +
                   " THEN " + week + " END) AS \"last_iso_week\", CASE WHEN SUM(CASE WHEN " +
                   valid +
                   " THEN 1 ELSE 0 END) > 0 THEN 1 ELSE 0 END AS \"available\", "
                   "CASE WHEN SUM(CASE WHEN " +
                   valid +
                   " THEN 1 ELSE 0 END) > 0 THEN '' ELSE 'event history is unavailable' END AS "
                   "\"reason\" FROM " +
                   std::string{sourceTable};
        }

        std::string eventAvailabilityUnion(const std::string& sourceTable) {
            const auto registrationWeek = weekExpression(quoteColumnIdentifier("semana_cadastro"));
            return eventAvailabilitySql("registered", registrationWeek, sourceTable) +
                   " UNION ALL " +
                   eventAvailabilitySql("executed", executedEventWeekExpression(), sourceTable,
                                        executedMembershipSql()) +
                   " UNION ALL " + eventAvailabilitySql("issued", registrationWeek, sourceTable);
        }

        std::string stockMetricsCte() {
            return "stock_metrics(\"metric\") AS (VALUES ('partial_attention'), ('spg'), "
                   "('apg'), ('apl'), ('pending'), ('pending_deadline'))";
        }

        std::string stockAvailabilitySelect() {
            return "SELECT metrics.\"metric\", MIN(CASE WHEN snapshots.\"complete\" = 1 THEN "
                   "snapshots.\"observed_iso_week\" END) AS \"first_iso_week\", MAX(CASE WHEN "
                   "snapshots.\"complete\" = 1 THEN snapshots.\"observed_iso_week\" END) AS "
                   "\"last_iso_week\", COALESCE(MAX(snapshots.\"complete\"), 0) AS "
                   "\"available\", CASE WHEN COUNT(snapshots.\"metric\") = 0 THEN "
                   "'snapshot history is unavailable' WHEN MAX(snapshots.\"complete\") = 0 "
                   "THEN MAX(snapshots.\"reason\") ELSE '' END AS \"reason\" FROM "
                   "stock_metrics AS metrics LEFT JOIN " +
                   quoteTableIdentifier(std::string{kAnalyticsSnapshotTable}) +
                   " AS snapshots ON snapshots.\"dataset\" = ? AND snapshots.\"metric\" = "
                   "metrics.\"metric\" GROUP BY metrics.\"metric\"";
        }

    } // namespace

    std::string analyticsDivisionSql(const std::string& sectorSql) {
        const auto sector = "UPPER(TRIM(COALESCE(" + sectorSql + ", '')))";
        const auto prefix = "SUBSTR(" + sector + ", 1, 3)";
        const auto unassigned = "'" + std::string{kUnassigned} + "'";
        // Stock points store an empty sector as the unassigned label itself.
        std::string sql = "CASE WHEN " + sector + " IN ('', UPPER(" + unassigned + ")) THEN " +
                          unassigned + " ELSE CASE " + prefix;
        for (const auto& [code, division] : domain::kDivisionPrefixes) {
            sql += " WHEN '" + std::string{code} + "' THEN '" + std::string{division} + "'";
        }
        return sql + " ELSE " + prefix + " END END";
    }

    std::string_view analyticsSectorColumn(const domain::AnalyticsMetric metric,
                                           const domain::PersonRole role) {
        return metric == domain::AnalyticsMetric::Issued || role == domain::PersonRole::Requester
                   ? "setor_emissor"
                   : "setor_executor";
    }

    std::string canonicalIsoWeekSqlExpression(const std::string& column) {
        const auto value = "CAST(" + column + " AS INTEGER)";
        const auto storage = "(TYPEOF(" + column + ") = 'integer' OR (TYPEOF(" + column +
                             ") = 'real' AND " + column + " = " + value + ") OR (TYPEOF(" + column +
                             ") = 'text' AND LENGTH(CAST(" + column + " AS BLOB)) = 6 AND " +
                             column + " GLOB '[0-9][0-9][0-9][0-9][0-9][0-9]'))";
        return "CASE WHEN " + storage + " AND " + validIsoWeekExpression(value) + " THEN " + value +
               " ELSE NULL END";
    }

    ActivityAnalyticsSqlBuilder::ActivityAnalyticsSqlBuilder(std::string sourceTable,
                                                             std::string dataset)
        : sourceTable_(std::move(sourceTable)), dataset_(std::move(dataset)) {
        static_cast<void>(quoteTableIdentifier(sourceTable_));
        if (dataset_.empty()) {
            throw std::invalid_argument("analytics dataset is required");
        }
    }

    SqlQuery
    ActivityAnalyticsSqlBuilder::buildSeries(const domain::AnalyticsRequest& request) const {
        if (const auto error = domain::validateAnalyticsRequest(request); error.has_value()) {
            throw std::invalid_argument(*error);
        }
        static_cast<void>(metricKey(request.metric));
        const auto sourceTable = quoteTableIdentifier(sourceTable_);
        return isEventMetric(request.metric) ? buildEventSeries(request, sourceTable)
                                             : buildStockSeries(request, dataset_);
    }

    SqlQuery ActivityAnalyticsSqlBuilder::buildSeries(const domain::AnalyticsRequest& request,
                                                      const SqlWhereClause& sourceFilter) const {
        auto validationRequest = request;
        if (domain::breakdownHasPerson(validationRequest.breakdown) &&
            validationRequest.people.empty()) {
            validationRequest.people.emplace_back("source-filtered-report");
        }
        if (const auto error = domain::validateAnalyticsRequest(validationRequest);
            error.has_value()) {
            throw std::invalid_argument(*error);
        }
        if (!isEventMetric(request.metric)) {
            throw std::invalid_argument("source filters are supported only for event analytics");
        }
        static_cast<void>(metricKey(request.metric));
        return buildEventSeries(request, quoteTableIdentifier(sourceTable_), sourceFilter, true);
    }

    ActivityAnalyticsDimensionQueries ActivityAnalyticsSqlBuilder::buildDimensionValues(
        const domain::AnalyticsRequest& request) const {
        const auto metric = dimensionBase(request, sourceTable_, dataset_);
        return {
            dimensionQuery(metric, "division", request, false, false),
            dimensionQuery(metric, "sector", request, true, false),
            dimensionQuery(metric, "person", request, true, true),
        };
    }

    SqlQuery
    ActivityAnalyticsSqlBuilder::buildPersonAreas(const domain::AnalyticsRequest& request) const {
        if (!domain::breakdownHasPerson(request.breakdown)) {
            return {};
        }
        auto metric = dimensionBase(request, sourceTable_, dataset_);
        auto sql = metric.sql + "SELECT DISTINCT \"division\", \"sector\", \"person\" FROM " +
                   "dimension_rows" + selectionWhere(request, metric.bindings, true, true, true);
        return {std::move(sql), std::move(metric.bindings)};
    }

    SqlQuery ActivityAnalyticsSqlBuilder::buildEventAvailability() const {
        const auto sourceTable = quoteTableIdentifier(sourceTable_);
        return {eventAvailabilityUnion(sourceTable) + " ORDER BY \"metric\"", {}};
    }

    SqlQuery ActivityAnalyticsSqlBuilder::buildStockAvailability() const {
        return {"WITH " + stockMetricsCte() + ' ' + stockAvailabilitySelect() +
                    " ORDER BY metrics.\"metric\"",
                {dataset_}};
    }

    SqlQuery ActivityAnalyticsSqlBuilder::buildAvailability() const {
        const auto sourceTable = quoteTableIdentifier(sourceTable_);
        return {"WITH " + stockMetricsCte() + ' ' + eventAvailabilityUnion(sourceTable) +
                    " UNION ALL " + stockAvailabilitySelect() + " ORDER BY \"metric\"",
                {dataset_}};
    }

    SqlQuery ActivityAnalyticsSqlBuilder::buildSnapshotMetadata(
        const domain::AnalyticsRequest& request) const {
        if (!domain::isValidPeriod(request.period)) {
            throw std::invalid_argument("analytics period is invalid");
        }
        if (isEventMetric(request.metric)) {
            throw std::invalid_argument("event analytics has no snapshot metadata");
        }

        std::vector<std::string> bindings;
        const bool requireComplete = request.metric != domain::AnalyticsMetric::PartialAttention;
        std::ostringstream sql;
        sql << "WITH " << stockSelectionCte(request, dataset_, bindings, requireComplete)
            << " SELECT \"bucket_key\", \"observed_iso_week\", \"source_revision\", "
               "\"complete\", \"reason\" FROM selected_snapshots ORDER BY \"bucket_key\", "
               "\"observed_iso_week\"";
        return {sql.str(), std::move(bindings)};
    }

} // namespace ssa::query
