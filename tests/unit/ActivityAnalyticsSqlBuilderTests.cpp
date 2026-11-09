#include "query/ActivityAnalyticsSqlBuilder.h"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

    using ssa::domain::AnalyticsMetric;
    using ssa::domain::AnalyticsRequest;
    using ssa::domain::Breakdown;
    using ssa::domain::PersonRole;
    using ssa::domain::TimeGrain;

    AnalyticsRequest requestFor(const AnalyticsMetric metric = AnalyticsMetric::Registered) {
        AnalyticsRequest request;
        request.metric = metric;
        request.period = {{2026, 1}, {2026, 5}};
        request.warningWindowDays =
            metric == AnalyticsMetric::PendingDeadline ? std::optional<int>{14} : std::nullopt;
        return request;
    }

    void checkContains(const std::string& text, const std::string& expected) {
        CAPTURE(text, expected);
        CHECK(text.find(expected) != std::string::npos);
    }

    void checkNotContains(const std::string& text, const std::string& unexpected) {
        CAPTURE(text, unexpected);
        CHECK(text.find(unexpected) == std::string::npos);
    }

} // namespace

TEST_CASE("activity analytics files requesters under the issuing sector") {
    const ssa::query::ActivityAnalyticsSqlBuilder builder;
    auto request = requestFor(AnalyticsMetric::Registered);
    request.personRole = PersonRole::Requester;
    const auto requester = builder.buildSeries(request);
    checkContains(requester.sql, "\"setor_emissor\"");
    checkNotContains(requester.sql, "\"setor_executor\"");
    checkContains(builder.buildDimensionValues(request).people.sql, "\"setor_emissor\"");
    for (const auto role : {PersonRole::Planner, PersonRole::Executor}) {
        request.personRole = role;
        const auto series = builder.buildSeries(request);
        checkContains(series.sql, "\"setor_executor\"");
        checkNotContains(series.sql, "\"setor_emissor\"");
    }
    // Division comes from the official table, also for points stored before it existed.
    request.metric = AnalyticsMetric::Pending;
    checkContains(builder.buildSeries(request).sql, "WHEN 'IEE' THEN 'SMIN'");
}
