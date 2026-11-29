// Catch2 tests of the analytics domain rules: ISO week months, periods, state filter, deadlines.
#include "domain/ActivityAnalyticsTypes.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

    using ssa::domain::AnalyticsPeriod;
    using ssa::domain::AnalyticsRequest;
    using ssa::domain::Breakdown;
    using ssa::domain::IsoWeek;
    using ssa::domain::PersonRole;

} // namespace

TEST_CASE("activity analytics maps an ISO week to the month of its Thursday") {
    CHECK(ssa::domain::isoReferenceMonth({2020, 53}) == "2020-12");
    CHECK(ssa::domain::isoReferenceMonth({2021, 1}) == "2021-01");
    CHECK(ssa::domain::isoReferenceMonth({2025, 1}) == "2025-01");
}

TEST_CASE("activity analytics derives the requested ISO reference month history") {
    CHECK(ssa::domain::referenceMonthHistoryPeriod({2026, 31}, 12) ==
          AnalyticsPeriod{{2025, 32}, {2026, 31}});
    CHECK(ssa::domain::referenceMonthHistoryPeriod({2026, 10}, 13) ==
          AnalyticsPeriod{{2025, 10}, {2026, 10}});
    CHECK(ssa::domain::referenceMonthHistoryPeriod({2021, 1}, 13) ==
          AnalyticsPeriod{{2020, 1}, {2021, 1}});
    CHECK(ssa::domain::referenceMonthHistoryPeriod({2020, 53}, 13) ==
          AnalyticsPeriod{{2019, 49}, {2020, 53}});
    CHECK_THROWS_AS(ssa::domain::referenceMonthHistoryPeriod({2026, 10}, 0), std::invalid_argument);
}

TEST_CASE("activity analytics maps a calendar month to its complete ISO week range") {
    CHECK(ssa::domain::calendarMonthPeriod(2026, 7) == AnalyticsPeriod{{2026, 27}, {2026, 31}});
    CHECK(ssa::domain::calendarMonthPeriod(2021, 1) == AnalyticsPeriod{{2020, 53}, {2021, 4}});
    CHECK_THROWS_AS(ssa::domain::calendarMonthPeriod(2026, 13), std::invalid_argument);
}

TEST_CASE("activity analytics year-to-date uses ISO reference month at year boundary") {
    const auto selection = ssa::domain::yearToDateCalendarSelection("2024-12-31");
    REQUIRE(selection.has_value());
    CHECK(selection->year == 2025);
    CHECK(selection->month == 1);
    CHECK(selection->first == IsoWeek{2025, 1});
    CHECK(selection->last == IsoWeek{2025, 1});
}

TEST_CASE("activity analytics accepts a state filter only for event metrics") {
    using ssa::domain::AnalyticsMetric;

    AnalyticsRequest request;
    request.period = {{2026, 1}, {2026, 9}};
    request.warningWindowDays = 7;
    request.states = {"ADM"};
    for (const auto metric :
         {AnalyticsMetric::Registered, AnalyticsMetric::Executed, AnalyticsMetric::Issued}) {
        request.metric = metric;
        CHECK_FALSE(ssa::domain::validateAnalyticsRequest(request).has_value());
    }
    for (const auto metric :
         {AnalyticsMetric::PartialAttention, AnalyticsMetric::Spg, AnalyticsMetric::Apg,
          AnalyticsMetric::Apl, AnalyticsMetric::Pending, AnalyticsMetric::PendingDeadline}) {
        request.metric = metric;
        CHECK(ssa::domain::validateAnalyticsRequest(request) ==
              "state filter is supported only for registered, executed and issued analytics");
        request.states.clear();
        CHECK_FALSE(ssa::domain::validateAnalyticsRequest(request).has_value());
        request.states = {"ADM"};
    }
}

TEST_CASE("activity analytics classifies pending deadlines") {
    using ssa::domain::DeadlineClass;

    CHECK(ssa::domain::classifyDeadline("Fora de Prazo", 20, 14) == DeadlineClass::Overdue);
    CHECK(ssa::domain::classifyDeadline("Dentro do Prazo", -1, 14) == DeadlineClass::Overdue);
    CHECK(ssa::domain::classifyDeadline("Dentro do Prazo", 0, 14) == DeadlineClass::Warning);
    CHECK(ssa::domain::classifyDeadline("Dentro do Prazo", 14, 14) == DeadlineClass::Warning);
    CHECK(ssa::domain::classifyDeadline("Dentro do Prazo", 15, 14) == DeadlineClass::OnTime);
    CHECK(ssa::domain::classifyDeadline("", 5, 14) == DeadlineClass::Warning);
    CHECK(ssa::domain::classifyDeadline("", 20, 14) == DeadlineClass::OnTime);
    CHECK(ssa::domain::classifyDeadline("Nao Se Aplica", 5, 14) ==
          DeadlineClass::NotApplicableOrUnknown);
    // Owner 2026-11-12 changed this assertion: without a date the SAM text is a best effort,
    // kept apart from the date-based OnTime.
    CHECK(ssa::domain::classifyDeadline("Dentro do Prazo", std::nullopt, 14) ==
          DeadlineClass::OnTimeByStatus);
}

TEST_CASE("activity analytics reads the deadline state in English and with the accent") {
    using ssa::domain::DeadlineClass;

    CHECK(ssa::domain::classifyDeadline("In Time", std::nullopt, 14) ==
          DeadlineClass::OnTimeByStatus);
    CHECK(ssa::domain::classifyDeadline(" in time ", 30, 14) == DeadlineClass::OnTime);
    CHECK(ssa::domain::classifyDeadline("Exceed Time", std::nullopt, 14) == DeadlineClass::Overdue);
    CHECK(ssa::domain::classifyDeadline("N\xC3\xA3o Aplica", 5, 14) ==
          DeadlineClass::NotApplicableOrUnknown);
    CHECK(ssa::domain::classifyDeadline("Nao Aplica", std::nullopt, 14) ==
          DeadlineClass::NotApplicableOrUnknown);
    // The date still wins over a stale "Dentro do Prazo".
    CHECK(ssa::domain::classifyDeadline("Dentro do Prazo", -3, 14) == DeadlineClass::Overdue);
    CHECK(ssa::domain::classifyDeadline("", std::nullopt, 14) ==
          DeadlineClass::NotApplicableOrUnknown);
}
