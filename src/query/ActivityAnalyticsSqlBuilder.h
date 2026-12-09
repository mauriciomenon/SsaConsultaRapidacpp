// ActivityAnalyticsSqlBuilder: SQL for activity analytics - series, dimension values, availability
// and snapshot metadata - plus the ISO week, division and sector SQL expressions.
#pragma once

#include "domain/ActivityAnalyticsTypes.h"
#include "query/SqlQueryBuilder.h"

#include <string>

namespace ssa::query {

    [[nodiscard]] std::string canonicalIsoWeekSqlExpression(const std::string& column);
    // Division of a sector by its three-letter prefix (domain::kDivisionPrefixes), else the
    // prefix itself; an empty or unassigned sector stays unassigned.
    [[nodiscard]] std::string analyticsDivisionSql(const std::string& sectorSql);
    // Sector column a point is filed under: the issuing sector for requesters and for issued
    // counts, the executing sector otherwise.
    [[nodiscard]] std::string_view analyticsSectorColumn(domain::AnalyticsMetric metric,
                                                         domain::PersonRole role);

    struct ActivityAnalyticsDimensionQueries final {
        SqlQuery divisions;
        SqlQuery sectors;
        SqlQuery people;
    };

    // Series query columns, in order: bucket_key, division, sector, person,
    // registration_cohort, deadline_class, observed_iso_week, source_revision and count.
    // The series groups by the dimensions of the breakdown only: division, sector or person
    // outside it comes back empty. The chosen divisions, sectors and people filter in any
    // breakdown.
    class ActivityAnalyticsSqlBuilder final {
      public:
        explicit ActivityAnalyticsSqlBuilder(std::string sourceTable = "ssa_table",
                                             std::string dataset = "SSA");

        [[nodiscard]] SqlQuery buildSeries(const domain::AnalyticsRequest& request) const;
        [[nodiscard]] SqlQuery buildSeries(const domain::AnalyticsRequest& request,
                                           const SqlWhereClause& sourceFilter) const;
        // The values of each list, from the rows the chart counts: same metric, period, role
        // and, for an event metric, the same current states (owner 2026-12-08, questionnaire
        // item 24). Sectors follow the chosen divisions; people the chosen divisions and sectors.
        [[nodiscard]] ActivityAnalyticsDimensionQueries
        buildDimensionValues(const domain::AnalyticsRequest& request) const;
        // Columns division, sector and person of the rows the people come from (the same rows
        // as the lists), for the chosen divisions, sectors and people; empty sql when the
        // breakdown has no person.
        [[nodiscard]] SqlQuery buildPersonAreas(const domain::AnalyticsRequest& request) const;
        [[nodiscard]] SqlQuery buildEventAvailability() const;
        [[nodiscard]] SqlQuery buildStockAvailability() const;
        [[nodiscard]] SqlQuery buildAvailability() const;
        [[nodiscard]] SqlQuery buildSnapshotMetadata(const domain::AnalyticsRequest& request) const;

      private:
        std::string sourceTable_;
        std::string dataset_;
    };

} // namespace ssa::query
