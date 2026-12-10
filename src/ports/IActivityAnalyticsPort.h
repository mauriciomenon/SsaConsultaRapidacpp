// Port for reading activity analytics: series, dimension values and metric availability.
#pragma once

#include "domain/ActivityAnalyticsTypes.h"

#include <stop_token>
#include <vector>

namespace ssa::ports {

    class IActivityAnalyticsPort {
      public:
        virtual ~IActivityAnalyticsPort() = default;

        [[nodiscard]] virtual domain::AnalyticsSeriesResult
        series(const domain::AnalyticsRequest& request, std::stop_token stopToken = {}) const = 0;

        [[nodiscard]] virtual domain::AnalyticsDimensionValues
        dimensionValues(const domain::AnalyticsRequest& request,
                        std::stop_token stopToken = {}) const = 0;

        // P154 6 (symptom from owner 2026-12-07; the same-period/metric/role scope was a Claude
        // choice 2026-12-07, not asked to the owner; the owner answered P154 (d) on 2026-12-08,
        // item 24): division, sector and person (count 0) of the rows each chosen person comes
        // from, for person breakdowns. Empty for the other breakdowns.
        [[nodiscard]] virtual std::vector<domain::AnalyticsPoint>
        personAreas(const domain::AnalyticsRequest& request,
                    std::stop_token stopToken = {}) const = 0;

        [[nodiscard]] virtual std::vector<domain::AnalyticsMetricAvailability>
        availability(std::stop_token stopToken = {}) const = 0;
    };

} // namespace ssa::ports
