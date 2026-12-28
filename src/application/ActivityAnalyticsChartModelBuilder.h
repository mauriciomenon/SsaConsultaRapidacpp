// Chart models of the analytics screen (categories, series, totals) and the builder that turns an
// analytics series result or a whole dashboard into them. Application layer, no Qt.
#pragma once

#include "domain/ActivityAnalyticsTypes.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace ssa::application {

    struct ActivityAnalyticsDashboard;

    enum class AnalyticsChartMode : std::uint8_t {
        SimpleBar,
        CohortStacked,
        DeadlineStacked,
        LineTotal,
        Custom,
    };

    enum class AnalyticsChartScale : std::uint8_t {
        Quantity,
        Percentage,
    };

    struct AnalyticsChartSeries final {
        std::string name;
        std::string tag;
        std::vector<std::optional<double>> values;
        std::vector<std::optional<double>> trendValues;
        std::optional<double> total;

        bool operator==(const AnalyticsChartSeries&) const = default;
    };

    // The parts of AnalyticsChartModel::qualityNote: a domain::analytics_reason, or one of these
    // two followed by a number. The presentation has the text of the screen for each part.
    inline constexpr const char* kExcludedNote = "excluded_for_data_quality=";
    inline constexpr const char* kStaleNote = "snapshot_stale_by_weeks=";
    inline constexpr const char* kQualityNoteSeparator = " | ";

    struct AnalyticsChartModel final {
        std::vector<std::string> categories;
        std::vector<AnalyticsChartSeries> series;
        std::optional<double> total;
        std::string subtitle;
        std::string qualityNote;
        bool percentage{false};
        // P154 6 (symptom from owner 2026-12-07; the scope is a design choice 2026-12-07, not
        // asked to the owner; the owner answered P154 (d) on 2026-12-08, item 24): a gap is a
        // person outside the sector, not a missing capture, so a category of zeros and gaps has
        // no occurrence ("Ocultar categorias" hides it).
        bool gapsAreNoOccurrence{false};

        bool operator==(const AnalyticsChartModel&) const = default;
    };

    struct ActivityAnalyticsDashboardCharts final {
        AnalyticsChartModel registeredBySector;
        AnalyticsChartModel registeredMonthly;
        AnalyticsChartModel executedBySector;
        AnalyticsChartModel executedMonthly;
        AnalyticsChartModel partialAttentionBySector;
        AnalyticsChartModel spgBySector;
        AnalyticsChartModel apgBySector;
        AnalyticsChartModel aplBySector;
        AnalyticsChartModel pendingBySector;
        AnalyticsChartModel pendingMonthly;
        AnalyticsChartModel issuedByDivision;
        AnalyticsChartModel issuedMonthly;
        AnalyticsChartModel pendingDeadlinePercentage;
        AnalyticsChartModel pendingDeadlineQuantity;
    };

    class ActivityAnalyticsChartModelBuilder final {
      public:
        // A bar or series is named by the parts of the request breakdown (division, sector,
        // person, in that order) joined by " / "; Breakdown::Total names it "Total". Whole-period
        // Custom charts with sector and person put the division and sector parts on the axis
        // and one series per person.
        // keepEmptySelections only matters for person breakdowns: when false, a person is charted
        // only in the divisions and sectors where the result has rows for them; when true, also
        // as a zero in each of their personAreas (P154 6: symptom from owner 2026-12-07; the
        // same-period/metric/role scope was a design choice 2026-12-07, not asked to the owner).
        // Owner 2026-12-08 (questionnaire item 24, the answer to P154 (d)): personAreas are read
        // from the rows the chart counts, current states included
        // (ActivityAnalyticsSqlBuilder::buildPersonAreas).
        [[nodiscard]] static AnalyticsChartModel
        build(const domain::AnalyticsRequest& request, const domain::AnalyticsSeriesResult& result,
              AnalyticsChartMode mode, AnalyticsChartScale scale = AnalyticsChartScale::Quantity,
              bool keepEmptySelections = true,
              std::span<const domain::AnalyticsPoint> personAreas = {});

        [[nodiscard]] static ActivityAnalyticsDashboardCharts
        buildDashboard(const domain::AnalyticsPeriod& reportPeriod,
                       const domain::AnalyticsPeriod& historyPeriod,
                       const ActivityAnalyticsDashboard& dashboard);
    };

    // A stock bucket is zero only when its observation metadata exists. A bucket without an
    // observation remains a gap, so missing historical captures are never invented.

} // namespace ssa::application
