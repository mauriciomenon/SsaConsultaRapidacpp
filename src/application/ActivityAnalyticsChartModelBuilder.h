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

    struct AnalyticsChartModel final {
        std::vector<std::string> categories;
        std::vector<AnalyticsChartSeries> series;
        std::optional<double> total;
        std::string subtitle;
        std::string qualityNote;
        bool percentage{false};
        // Owner 2026-12-07 (P151 6): a gap is a person outside the sector, not a missing capture,
        // so a category of zeros and gaps has no occurrence ("Ocultar categorias" hides it).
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
        // keepEmptySelections only matters for person breakdowns: when false, a person is charted
        // only in the divisions and sectors where the result has rows for them; when true, also
        // as a zero in each of their personAreas (division, sector and person of the rows the
        // person list comes from; owner 2026-12-07), never in an area they are not in.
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
