// Catch2 tests of the analytics chart model builder: bars, stacks, deadline, stock, custom.
#include "application/ActivityAnalyticsChartModelBuilder.h"
#include "application/ActivityAnalyticsService.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {

    using ssa::application::ActivityAnalyticsChartModelBuilder;
    using ssa::application::AnalyticsChartMode;
    using ssa::application::AnalyticsChartScale;
    using ssa::domain::AnalyticsMetric;
    using ssa::domain::AnalyticsPoint;
    using ssa::domain::AnalyticsRequest;
    using ssa::domain::AnalyticsSeriesResult;
    using ssa::domain::Breakdown;
    using ssa::domain::DeadlineClass;
    using ssa::domain::PersonRole;
    using ssa::domain::RegistrationCohort;
    using ssa::domain::TimeGrain;

    AnalyticsRequest request(const AnalyticsMetric metric, const TimeGrain grain,
                             const Breakdown breakdown = Breakdown::Division) {
        AnalyticsRequest value{.metric = metric,
                               .period = {{2026, 1}, {2026, 13}},
                               .grain = grain,
                               .breakdown = breakdown,
                               .personRole = PersonRole::Executor};
        if (ssa::domain::breakdownHasPerson(breakdown)) {
            value.people = {"Ana"};
        }
        if (metric == AnalyticsMetric::PendingDeadline) {
            value.warningWindowDays = 7;
        }
        return value;
    }

    AnalyticsPoint point(const std::string_view bucket, const std::string_view division,
                         const std::string_view sector, const std::string_view person,
                         const std::int64_t count) {
        return {.bucketKey = std::string{bucket},
                .division = std::string{division},
                .sector = std::string{sector},
                .person = std::string{person},
                .count = count};
    }

    std::vector<std::optional<double>> valuesOf(const ssa::application::AnalyticsChartModel& model,
                                                const std::string& seriesName) {
        for (const auto& series : model.series) {
            if (series.name == seriesName) {
                return series.values;
            }
        }
        FAIL("series was not found: " << seriesName);
        return {};
    }

} // namespace

// Owner 2026-12-08 (questionnaire item 5, three check boxes): the names these tests expect, sector
// and person without the division, are the boxes Sector and Person; the value was called
// DivisionSectorPerson (and DivisionSector for the sector alone) before. Expected values unchanged.
TEST_CASE("simple bars sort dimension categories and reconcile duplicate values") {
    auto analyticsRequest =
        request(AnalyticsMetric::Registered, TimeGrain::WholePeriod, Breakdown::SectorPerson);
    AnalyticsSeriesResult result{.points = {point("", "SMI", "B", "", 3),
                                            point("", "SMI", "A", "Ana", 4),
                                            point("", "SMI", "A", "Ana", 2)}};

    const auto model = ActivityAnalyticsChartModelBuilder::build(analyticsRequest, result,
                                                                 AnalyticsChartMode::SimpleBar);

    CHECK(model.categories == std::vector<std::string>{"A / Ana", "B / Nao atribuido"});
    REQUIRE(model.series.size() == 1);
    CHECK(model.series.front().name == "total");
    CHECK(model.series.front().values == std::vector<std::optional<double>>{6.0, 3.0});
    CHECK(model.series.front().total == std::optional<double>{9.0});
    CHECK(model.total == model.series.front().total);
}

TEST_CASE("cohort stacks use stable keys and reconcile every component") {
    auto analyticsRequest =
        request(AnalyticsMetric::Executed, TimeGrain::WholePeriod, Breakdown::DivisionSector);
    auto inPeriod = point("", "SMI", "SMIN", "Ana", 3);
    inPeriod.cohort = RegistrationCohort::RegisteredInPeriod;
    auto before = point("", "SMI", "SMIN", "Ana", 5);
    before.cohort = RegistrationCohort::RegisteredBeforePeriod;
    auto unknown = point("", "SMI", "SMIN", "Ana", 2);
    unknown.cohort = RegistrationCohort::RegistrationUnknown;

    const auto model = ActivityAnalyticsChartModelBuilder::build(
        analyticsRequest, {.points = {before, unknown, inPeriod}},
        AnalyticsChartMode::CohortStacked);

    REQUIRE(model.series.size() == 3);
    CHECK(model.series[0].name == "registered_in_period");
    CHECK(model.series[1].name == "registered_before_period");
    CHECK(model.series[2].name == "registration_unknown");
    CHECK(model.series[0].values == std::vector<std::optional<double>>{3.0});
    CHECK(model.series[1].values == std::vector<std::optional<double>>{5.0});
    CHECK(model.series[2].values == std::vector<std::optional<double>>{2.0});
    CHECK(model.series[0].total == std::optional<double>{3.0});
    CHECK(model.series[1].total == std::optional<double>{5.0});
    CHECK(model.series[2].total == std::optional<double>{2.0});
    CHECK(model.total == std::optional<double>{10.0});
}

TEST_CASE("deadline chart adds the on time by status series only when it has SSAs") {
    auto analyticsRequest = request(AnalyticsMetric::PendingDeadline, TimeGrain::IsoWeek);
    auto onTime = point("202601", "SMI", "SMIN", "Ana", 4);
    onTime.deadlineClass = DeadlineClass::OnTime;
    auto byStatus = point("202601", "SMI", "SMIN", "Ana", 6);
    byStatus.deadlineClass = DeadlineClass::OnTimeByStatus;

    const auto without = ActivityAnalyticsChartModelBuilder::build(
        analyticsRequest, AnalyticsSeriesResult{.points = {onTime}},
        AnalyticsChartMode::DeadlineStacked, AnalyticsChartScale::Quantity);
    CHECK(without.series.size() == 3);

    const auto with = ActivityAnalyticsChartModelBuilder::build(
        analyticsRequest, AnalyticsSeriesResult{.points = {onTime, byStatus}},
        AnalyticsChartMode::DeadlineStacked, AnalyticsChartScale::Percentage);
    REQUIRE(with.series.size() == 4);
    CHECK(valuesOf(with, "on_time_status").front() == Catch::Approx(60.0));
    CHECK(valuesOf(with, "on_time").front() == Catch::Approx(40.0));
}

TEST_CASE("deadline percentage is normalized in the worker and quantity remains raw") {
    auto analyticsRequest = request(AnalyticsMetric::PendingDeadline, TimeGrain::IsoWeek);
    auto onTime = point("202601", "SMI", "SMIN", "Ana", 4);
    onTime.deadlineClass = DeadlineClass::OnTime;
    auto warning = point("202601", "SMI", "SMIN", "Ana", 1);
    warning.deadlineClass = DeadlineClass::Warning;
    auto overdue = point("202601", "SMI", "SMIN", "Ana", 2);
    overdue.deadlineClass = DeadlineClass::Overdue;
    auto excluded = point("202601", "SMI", "SMIN", "Ana", 3);
    excluded.deadlineClass = DeadlineClass::NotApplicableOrUnknown;
    const AnalyticsSeriesResult result{.points = {excluded, overdue, onTime, warning},
                                       .excludedForDataQuality = 3};

    const auto quantity = ActivityAnalyticsChartModelBuilder::build(
        analyticsRequest, result, AnalyticsChartMode::DeadlineStacked,
        AnalyticsChartScale::Quantity);
    const auto percentage = ActivityAnalyticsChartModelBuilder::build(
        analyticsRequest, result, AnalyticsChartMode::DeadlineStacked,
        AnalyticsChartScale::Percentage);

    CHECK(quantity.categories == std::vector<std::string>{"202601", "202602", "202603", "202604",
                                                          "202605", "202606", "202607", "202608",
                                                          "202609", "202610", "202611", "202612",
                                                          "202613"});
    CHECK(valuesOf(quantity, "on_time").front() == std::optional<double>{4.0});
    CHECK(valuesOf(quantity, "warning").front() == std::optional<double>{1.0});
    CHECK(valuesOf(quantity, "overdue").front() == std::optional<double>{2.0});
    CHECK(valuesOf(percentage, "on_time").front() == Catch::Approx(400.0 / 7.0));
    CHECK(valuesOf(percentage, "warning").front() == Catch::Approx(100.0 / 7.0));
    CHECK(valuesOf(percentage, "overdue").front() == Catch::Approx(200.0 / 7.0));
    CHECK(valuesOf(percentage, "on_time").front().value() +
              valuesOf(percentage, "warning").front().value() +
              valuesOf(percentage, "overdue").front().value() ==
          Catch::Approx(100.0));
    CHECK_FALSE(quantity.percentage);
    CHECK(percentage.percentage);
    CHECK(quantity.total == std::optional<double>{7.0});
    CHECK(percentage.total == quantity.total);
    CHECK(quantity.qualityNote == "excluded_for_data_quality=3");
}

TEST_CASE("monthly stock line keeps a real gap and fits OLS on observed positions") {
    auto analyticsRequest = request(AnalyticsMetric::Pending, TimeGrain::IsoReferenceMonth);
    const AnalyticsSeriesResult result{
        .points = {point("2026-03", "SMI", "SMIN", "Ana", 30),
                   point("2026-01", "SMI", "SMIN", "Ana", 10)},
        .observedIsoYearWeek = 202613,
        .observations = {{.bucketKey = "2026-01", .observedIsoYearWeek = 202605},
                         {.bucketKey = "2026-03", .observedIsoYearWeek = 202613}}};

    const auto model = ActivityAnalyticsChartModelBuilder::build(analyticsRequest, result,
                                                                 AnalyticsChartMode::LineTotal);

    CHECK(model.categories == std::vector<std::string>{"2026-01", "2026-02", "2026-03"});
    REQUIRE(model.series.size() == 1);
    CHECK(model.series.front().values ==
          std::vector<std::optional<double>>{10.0, std::nullopt, 30.0});
    REQUIRE(model.series.front().trendValues.size() == 3);
    CHECK(model.series.front().trendValues[0] == Catch::Approx(10.0));
    CHECK(model.series.front().trendValues[1] == Catch::Approx(20.0));
    CHECK(model.series.front().trendValues[2] == Catch::Approx(30.0));
    CHECK(model.subtitle == "Semana observada: 202613");
}

TEST_CASE("custom whole-period sector-person breakdown groups people as series") {
    auto analyticsRequest =
        request(AnalyticsMetric::Registered, TimeGrain::WholePeriod, Breakdown::SectorPerson);
    analyticsRequest.sectors = {"IEE2", "IEE3"};
    analyticsRequest.people = {"Ana", "Bia"};
    const AnalyticsSeriesResult result{
        .points = {point("", "IEE", "IEE2", "Ana", 2), point("", "IEE", "IEE2", "Ana", 1),
                   point("", "IEE", "IEE3", "Ana", 4), point("", "IEE", "IEE3", "Bia", 5)}};

    const auto model = ActivityAnalyticsChartModelBuilder::build(analyticsRequest, result,
                                                                 AnalyticsChartMode::Custom);

    CHECK(model.categories == std::vector<std::string>{"IEE2", "IEE3"});
    REQUIRE(model.series.size() == 2);
    CHECK(model.series[0].name == "Ana");
    CHECK(model.series[0].values == std::vector<std::optional<double>>{3.0, 4.0});
    CHECK(model.series[0].total == std::optional<double>{7.0});
    CHECK(model.series[1].name == "Bia");
    // P154 6 (symptom from owner 2026-12-07; the scope is a Claude choice 2026-12-07, not asked
    // to the owner; the owner answered P154 (d) on 2026-12-08, item 24): Bia has no SSA in IEE2,
    // so a gap there, not a zero (was 0.0).
    CHECK(model.series[1].values == std::vector<std::optional<double>>{std::nullopt, 5.0});
    CHECK(model.series[1].total == std::optional<double>{5.0});
    CHECK(model.total == std::optional<double>{12.0});
}

TEST_CASE("custom temporal charts sort combinations and distinguish event zeros from stock gaps") {
    auto eventRequest = request(AnalyticsMetric::Registered, TimeGrain::IsoWeek, Breakdown::Sector);
    eventRequest.period = {{2020, 53}, {2021, 2}};
    const AnalyticsSeriesResult result{
        .points = {point("202053", "SMI", "B", "Ana", 2), point("202101", "SMI", "A", "Ana", 3)},
        .observations = {{.bucketKey = "202053", .observedIsoYearWeek = 202053},
                         {.bucketKey = "202101", .observedIsoYearWeek = 202101}}};

    const auto events =
        ActivityAnalyticsChartModelBuilder::build(eventRequest, result, AnalyticsChartMode::Custom);
    auto stockRequest = eventRequest;
    stockRequest.metric = AnalyticsMetric::Pending;
    const auto stocks =
        ActivityAnalyticsChartModelBuilder::build(stockRequest, result, AnalyticsChartMode::Custom);

    CHECK(events.categories == std::vector<std::string>{"202053", "202101", "202102"});
    REQUIRE(events.series.size() == 2);
    CHECK(events.series[0].name == "A");
    CHECK(events.series[0].values == std::vector<std::optional<double>>{0.0, 3.0, 0.0});
    CHECK(events.series[1].name == "B");
    CHECK(events.series[1].values == std::vector<std::optional<double>>{2.0, 0.0, 0.0});
    CHECK(stocks.series[0].values == std::vector<std::optional<double>>{0.0, 3.0, std::nullopt});
    CHECK(stocks.series[1].values == std::vector<std::optional<double>>{2.0, 0.0, std::nullopt});
}

TEST_CASE("stock observation metadata distinguishes an observed zero from a missing month") {
    auto analyticsRequest = request(AnalyticsMetric::Pending, TimeGrain::IsoReferenceMonth);
    const AnalyticsSeriesResult result{
        .points = {point("2026-01", "SMI", "SMIN", "Ana", 5)},
        .observedIsoYearWeek = 202613,
        .observations = {{.bucketKey = "2026-01", .observedIsoYearWeek = 202605},
                         {.bucketKey = "2026-03", .observedIsoYearWeek = 202613}}};

    const auto model = ActivityAnalyticsChartModelBuilder::build(analyticsRequest, result,
                                                                 AnalyticsChartMode::LineTotal);

    CHECK(model.series.front().values ==
          std::vector<std::optional<double>>{5.0, std::nullopt, 0.0});
}

TEST_CASE("custom charts preserve explicitly selected zero-value combinations") {
    auto eventRequest =
        request(AnalyticsMetric::Registered, TimeGrain::IsoWeek, Breakdown::DivisionPerson);
    eventRequest.period = {{2026, 1}, {2026, 2}};
    eventRequest.divisions = {"SMI"};
    eventRequest.people = {"Ana", "Bia"};
    const AnalyticsSeriesResult result{
        .points = {point("202601", "SMI", "", "Ana", 3)},
        .observations = {{.bucketKey = "202601", .observedIsoYearWeek = 202601}}};
    // P154 6 (symptom from owner 2026-12-07; the scope is a Claude choice 2026-12-07, not asked
    // to the owner; the owner answered P154 (d) on 2026-12-08, item 24): both are in SMI by the
    // person list; before, every selected person was seeded in every selected division.
    const std::vector<AnalyticsPoint> areas{point("", "SMI", "", "Ana", 0),
                                            point("", "SMI", "", "Bia", 0)};
    const auto build = [&areas](const AnalyticsRequest& chartRequest,
                                const AnalyticsSeriesResult& data) {
        return ActivityAnalyticsChartModelBuilder::build(
            chartRequest, data, AnalyticsChartMode::Custom, AnalyticsChartScale::Quantity, true,
            areas);
    };

    const auto events = build(eventRequest, result);
    auto stockRequest = eventRequest;
    stockRequest.metric = AnalyticsMetric::Pending;
    const auto stocks = build(stockRequest, result);
    auto wholeRequest = eventRequest;
    wholeRequest.grain = TimeGrain::WholePeriod;
    const auto whole = build(wholeRequest, AnalyticsSeriesResult{});

    REQUIRE(events.series.size() == 2);
    CHECK(events.series[0].name == "SMI / Ana");
    CHECK(events.series[1].name == "SMI / Bia");
    CHECK(events.series[1].values == std::vector<std::optional<double>>{0.0, 0.0});
    CHECK(stocks.series[1].values == std::vector<std::optional<double>>{0.0, std::nullopt});
    CHECK(whole.categories == std::vector<std::string>{"SMI / Ana", "SMI / Bia"});
    REQUIRE(whole.series.size() == 1);
    CHECK(whole.series.front().values == std::vector<std::optional<double>>{0.0, 0.0});
}

TEST_CASE("selected unassigned sector keeps the full sentinel division") {
    auto analyticsRequest =
        request(AnalyticsMetric::Registered, TimeGrain::WholePeriod, Breakdown::SectorPerson);
    analyticsRequest.sectors = {"Nao atribuido"};
    analyticsRequest.people = {"Nao atribuido"};
    // P154 6 (symptom from owner 2026-12-07; the scope is a Claude choice 2026-12-07, not asked
    // to the owner; the owner answered P154 (d) on 2026-12-08, item 24): the person is seeded only
    // in the area the person list found.
    const std::vector<AnalyticsPoint> areas{point("", "", "", "", 0)};

    const auto model = ActivityAnalyticsChartModelBuilder::build(
        analyticsRequest, AnalyticsSeriesResult{}, AnalyticsChartMode::Custom,
        AnalyticsChartScale::Quantity, true, areas);

    CHECK(model.categories == std::vector<std::string>{"Nao atribuido"});
    CHECK(model.series.front().name == "Nao atribuido");
    CHECK(model.series.front().values == std::vector<std::optional<double>>{0.0});
}

TEST_CASE("custom sector-person chart leaves a person out of the sectors where they have no SSA") {
    auto analyticsRequest =
        request(AnalyticsMetric::Registered, TimeGrain::WholePeriod, Breakdown::SectorPerson);
    analyticsRequest.sectors = {"IEE2", "IEE3", "IEE4"};
    analyticsRequest.people = {"Ana", "Bia", "Caio"};
    const AnalyticsSeriesResult result{.points = {point("", "IEE", "IEE2", "Ana", 3),
                                                  point("", "IEE", "IEE3", "Ana", 4),
                                                  point("", "IEE", "IEE3", "Bia", 5)}};

    const auto model = ActivityAnalyticsChartModelBuilder::build(
        analyticsRequest, result, AnalyticsChartMode::Custom, AnalyticsChartScale::Quantity, false);

    CHECK(model.categories == std::vector<std::string>{"IEE2", "IEE3"});
    REQUIRE(model.series.size() == 2);
    CHECK(model.series[0].name == "Ana");
    CHECK(model.series[0].values == std::vector<std::optional<double>>{3.0, 4.0});
    CHECK(model.series[1].name == "Bia");
    CHECK(model.series[1].values == std::vector<std::optional<double>>{std::nullopt, 5.0});
    CHECK(model.series[1].total == std::optional<double>{5.0});
    CHECK(model.total == std::optional<double>{12.0});
}

// P154 6 (symptom from owner 2026-12-07; the same-period/metric/role scope was a Claude choice
// 2026-12-07, not asked to the owner; the owner answered P154 (d) on 2026-12-08, item 24): people
// of the division showed as zeros in sectors where they never worked.
TEST_CASE("people without occurrences are zeros only in the sectors where they work") {
    auto wholeRequest =
        request(AnalyticsMetric::Executed, TimeGrain::WholePeriod, Breakdown::SectorPerson);
    wholeRequest.sectors = {"IEE1", "IEE2", "IEE3", "IEE4"};
    wholeRequest.people = {"Ana", "Bia"};
    // Ana works in IEE3 and Bia in IEE1; a state filter left only rows of Ana.
    const std::vector<AnalyticsPoint> areas{point("", "IEE", "IEE3", "Ana", 0),
                                            point("", "IEE", "IEE1", "Bia", 0)};
    const AnalyticsSeriesResult wholeResult{.points = {point("", "IEE", "IEE3", "Ana", 4)}};
    const auto build = [&areas](const AnalyticsRequest& chartRequest,
                                const AnalyticsSeriesResult& data) {
        return ActivityAnalyticsChartModelBuilder::build(
            chartRequest, data, AnalyticsChartMode::Custom, AnalyticsChartScale::Quantity, true,
            areas);
    };

    const auto whole = build(wholeRequest, wholeResult);
    auto monthlyRequest = wholeRequest;
    monthlyRequest.grain = TimeGrain::IsoReferenceMonth;
    const auto monthly =
        build(monthlyRequest, {.points = {point("2026-02", "IEE", "IEE3", "Ana", 4)}});

    CHECK(whole.categories == std::vector<std::string>{"IEE1", "IEE2", "IEE3", "IEE4"});
    CHECK(valuesOf(whole, "Ana") ==
          std::vector<std::optional<double>>{std::nullopt, std::nullopt, 4.0, std::nullopt});
    CHECK(valuesOf(whole, "Bia") ==
          std::vector<std::optional<double>>{0.0, std::nullopt, std::nullopt, std::nullopt});
    // An event total is known: these gaps are people outside the sector, for "Ocultar categorias".
    CHECK(whole.gapsAreNoOccurrence);
    CHECK_FALSE(monthly.gapsAreNoOccurrence);
    std::vector<std::string> names;
    for (const auto& series : monthly.series) {
        names.push_back(series.name);
    }
    CHECK(names == std::vector<std::string>{"IEE1 / Bia", "IEE3 / Ana"});
    CHECK(valuesOf(monthly, "IEE1 / Bia") == std::vector<std::optional<double>>{0.0, 0.0, 0.0});
}

// AI review 2026-12-07 (agy, omp, opencode, pi); fix applied by Claude, not asked to the owner:
// with no sector chosen, the sector of a person without occurrences is a category of its own;
// before, that person had only gaps and left the chart.
TEST_CASE("a person without occurrences brings the sector of their area with no sector chosen") {
    auto wholeRequest =
        request(AnalyticsMetric::Executed, TimeGrain::WholePeriod, Breakdown::SectorPerson);
    wholeRequest.people = {"Ana", "Bia"};
    const std::vector<AnalyticsPoint> areas{point("", "IEE", "IEE3", "Ana", 0),
                                            point("", "IEE", "IEE4", "Bia", 0)};
    const AnalyticsSeriesResult wholeResult{.points = {point("", "IEE", "IEE3", "Ana", 4)}};

    const auto whole = ActivityAnalyticsChartModelBuilder::build(
        wholeRequest, wholeResult, AnalyticsChartMode::Custom, AnalyticsChartScale::Quantity, true,
        areas);

    CHECK(whole.categories == std::vector<std::string>{"IEE3", "IEE4"});
    CHECK(valuesOf(whole, "Ana") == std::vector<std::optional<double>>{4.0, std::nullopt});
    CHECK(valuesOf(whole, "Bia") == std::vector<std::optional<double>>{std::nullopt, 0.0});
}

TEST_CASE("custom person charts omit selected people and combinations without occurrences") {
    auto wholeRequest =
        request(AnalyticsMetric::Registered, TimeGrain::WholePeriod, Breakdown::DivisionPerson);
    wholeRequest.period = {{2026, 1}, {2026, 2}};
    wholeRequest.divisions = {"SMI", "SMM"};
    wholeRequest.people = {"Ana", "Bia", "Caio"};
    const auto build = [](const AnalyticsRequest& chartRequest, const AnalyticsSeriesResult& data,
                          const AnalyticsChartMode mode) {
        return ActivityAnalyticsChartModelBuilder::build(chartRequest, data, mode,
                                                         AnalyticsChartScale::Quantity, false);
    };

    const auto whole = build(
        wholeRequest, {.points = {point("", "SMI", "", "Ana", 3), point("", "SMM", "", "Bia", 2)}},
        AnalyticsChartMode::Custom);
    auto weeklyRequest = wholeRequest;
    weeklyRequest.grain = TimeGrain::IsoWeek;
    const AnalyticsSeriesResult weeklyResult{
        .points = {point("202601", "SMI", "", "Ana", 3), point("202602", "SMM", "", "Bia", 2)},
        .observations = {{.bucketKey = "202601", .observedIsoYearWeek = 202601}}};
    const auto weekly = build(weeklyRequest, weeklyResult, AnalyticsChartMode::Custom);
    auto deadlineRequest = wholeRequest;
    deadlineRequest.metric = AnalyticsMetric::PendingDeadline;
    deadlineRequest.warningWindowDays = 7;
    auto overdue = point("", "SMI", "", "Ana", 4);
    overdue.deadlineClass = DeadlineClass::Overdue;
    const auto deadline =
        build(deadlineRequest, {.points = {overdue}}, AnalyticsChartMode::DeadlineStacked);
    auto sectorRequest = wholeRequest;
    sectorRequest.breakdown = Breakdown::Sector;
    sectorRequest.sectors = {"SMIN", "SMIT"};
    const auto sectors = build(sectorRequest, {.points = {point("", "SMI", "SMIN", "", 1)}},
                               AnalyticsChartMode::Custom);

    CHECK(whole.categories == std::vector<std::string>{"SMI / Ana", "SMM / Bia"});
    REQUIRE(whole.series.size() == 1);
    CHECK(whole.series.front().values == std::vector<std::optional<double>>{3.0, 2.0});
    REQUIRE(weekly.series.size() == 2);
    CHECK(weekly.series[0].name == "SMI / Ana");
    CHECK(weekly.series[0].values == std::vector<std::optional<double>>{3.0, 0.0});
    CHECK(weekly.series[1].name == "SMM / Bia");
    CHECK(weekly.series[1].values == std::vector<std::optional<double>>{0.0, 2.0});
    CHECK(deadline.categories == std::vector<std::string>{"SMI / Ana"});
    // Only person breakdowns change: a selected sector without rows stays as a zero.
    CHECK(sectors.categories == std::vector<std::string>{"SMIN", "SMIT"});
    CHECK(sectors.series.front().values == std::vector<std::optional<double>>{1.0, 0.0});
}

TEST_CASE("custom temporal person chart adds the new sector series when a person changes sector") {
    auto analyticsRequest =
        request(AnalyticsMetric::Executed, TimeGrain::IsoReferenceMonth, Breakdown::SectorPerson);
    analyticsRequest.sectors = {"SMIN", "SMIT", "SMIE"};
    analyticsRequest.people = {"Ana"};
    const AnalyticsSeriesResult result{.points = {point("2026-01", "SMI", "SMIN", "Ana", 2),
                                                  point("2026-02", "SMI", "SMIN", "Ana", 1),
                                                  point("2026-03", "SMI", "SMIT", "Ana", 4)}};

    const auto model = ActivityAnalyticsChartModelBuilder::build(
        analyticsRequest, result, AnalyticsChartMode::Custom, AnalyticsChartScale::Quantity, false);

    CHECK(model.categories == std::vector<std::string>{"2026-01", "2026-02", "2026-03"});
    REQUIRE(model.series.size() == 2);
    CHECK(model.series[0].name == "SMIN / Ana");
    CHECK(model.series[0].values == std::vector<std::optional<double>>{2.0, 1.0, 0.0});
    CHECK(model.series[1].name == "SMIT / Ana");
    CHECK(model.series[1].values == std::vector<std::optional<double>>{0.0, 0.0, 4.0});
    CHECK(model.total == std::optional<double>{7.0});
}

TEST_CASE("stock charts warn only when the latest capture is more than one week stale") {
    auto wholeRequest = request(AnalyticsMetric::Pending, TimeGrain::WholePeriod);
    AnalyticsSeriesResult stale{.points = {point("", "SMI", "SMIN", "", 4)},
                                .observedIsoYearWeek = 202610,
                                .observations = {{.bucketKey = "", .observedIsoYearWeek = 202610}}};

    const auto whole = ActivityAnalyticsChartModelBuilder::build(wholeRequest, stale,
                                                                 AnalyticsChartMode::SimpleBar);
    auto monthlyRequest = wholeRequest;
    monthlyRequest.grain = TimeGrain::IsoReferenceMonth;
    stale.points.front().bucketKey = "2026-03";
    stale.observations.front().bucketKey = "2026-03";
    const auto monthly = ActivityAnalyticsChartModelBuilder::build(monthlyRequest, stale,
                                                                   AnalyticsChartMode::LineTotal);
    stale.observedIsoYearWeek = 202612;
    stale.observations.front().observedIsoYearWeek = 202612;
    const auto oneWeekOld = ActivityAnalyticsChartModelBuilder::build(
        monthlyRequest, stale, AnalyticsChartMode::LineTotal);
    auto eventRequest = monthlyRequest;
    eventRequest.metric = AnalyticsMetric::Executed;
    stale.observedIsoYearWeek = 202601;
    const auto event = ActivityAnalyticsChartModelBuilder::build(eventRequest, stale,
                                                                 AnalyticsChartMode::LineTotal);

    CHECK(whole.qualityNote == "snapshot_stale_by_weeks=3");
    CHECK(monthly.qualityNote == "snapshot_stale_by_weeks=3");
    CHECK(oneWeekOld.qualityNote.empty());
    CHECK(event.qualityNote.empty());
}

// Owner 2026-12-08 (questionnaire item 5): three check boxes, one bit each; a name lists the
// checked parts in the order division, sector, person. The name with division and sector together
// and the total with no box are Claude recommendations, pending owner questionnaire B-Q1 and B-Q2.
TEST_CASE("breakdown flags compose the series name") {
    struct Case final {
        bool division;
        bool sector;
        bool person;
        Breakdown breakdown;
        std::string name;
    };
    const std::array<Case, 8> cases{{
        {false, false, false, Breakdown::Total, "Total"},
        {true, false, false, Breakdown::Division, "SMIN"},
        {false, true, false, Breakdown::Sector, "IEE3"},
        {false, false, true, Breakdown::Person, "Ana"},
        {true, true, false, Breakdown::DivisionSector, "SMIN / IEE3"},
        {true, false, true, Breakdown::DivisionPerson, "SMIN / Ana"},
        {false, true, true, Breakdown::SectorPerson, "IEE3 / Ana"},
        {true, true, true, Breakdown::DivisionSectorPerson, "SMIN / IEE3 / Ana"},
    }};
    // Every part is filled: a part outside the breakdown is ignored, not shown.
    const AnalyticsSeriesResult result{.points = {point("202601", "SMIN", "IEE3", "Ana", 2)}};

    for (const auto& expected : cases) {
        INFO(expected.name);
        const auto breakdown =
            ssa::domain::breakdownFromFlags(expected.division, expected.sector, expected.person);
        REQUIRE(breakdown == expected.breakdown);
        const auto model = ActivityAnalyticsChartModelBuilder::build(
            request(AnalyticsMetric::Registered, TimeGrain::IsoWeek, breakdown), result,
            AnalyticsChartMode::Custom);
        REQUIRE(model.series.size() == 1);
        CHECK(model.series.front().name == expected.name);
        CHECK(model.series.front().total == std::optional<double>{2.0});
    }
}

// Claude recommendation, pending owner questionnaire B-Q1: with division, sector and person the
// whole-period axis is "division / sector" and each person is a series.
TEST_CASE("division-sector-person whole-period chart puts the division on the sector axis") {
    auto analyticsRequest = request(AnalyticsMetric::Registered, TimeGrain::WholePeriod,
                                    Breakdown::DivisionSectorPerson);
    analyticsRequest.sectors = {"IEE1", "IEE3", "MEL1"};
    analyticsRequest.people = {"Ana", "Bia"};
    const AnalyticsSeriesResult result{.points = {point("", "SMIN", "IEE1", "Ana", 2),
                                                  point("", "SMIN", "IEE3", "Ana", 4),
                                                  point("", "SMIN", "IEE3", "Bia", 5)}};
    // An area given without a row is a zero, found by its three-part name.
    const std::vector<AnalyticsPoint> areas{point("", "SMME", "MEL1", "Bia", 0)};

    const auto model = ActivityAnalyticsChartModelBuilder::build(
        analyticsRequest, result, AnalyticsChartMode::Custom, AnalyticsChartScale::Quantity, true,
        areas);

    // MEL1 is chosen and has no row: its division is the one of the prefix table (SMME), not the
    // three letters of the sector (MEL).
    CHECK(model.categories ==
          std::vector<std::string>{"SMIN / IEE1", "SMIN / IEE3", "SMME / MEL1"});
    REQUIRE(model.series.size() == 2);
    CHECK(model.series[0].name == "Ana");
    CHECK(model.series[0].values == std::vector<std::optional<double>>{2.0, 4.0, std::nullopt});
    CHECK(model.series[1].name == "Bia");
    CHECK(model.series[1].values == std::vector<std::optional<double>>{std::nullopt, 5.0, 0.0});
    CHECK(model.total == std::optional<double>{11.0});
    CHECK(model.gapsAreNoOccurrence);
}

// The dashboard SQL still groups by division and sector; its "by sector" bars keep the sector
// alone, as before the three check boxes.
TEST_CASE("dashboard sector charts name the bars by sector alone") {
    const ssa::domain::AnalyticsPeriod period{{2026, 1}, {2026, 2}};
    ssa::application::ActivityAnalyticsDashboard dashboard;
    dashboard.registeredBySector.points = {point("", "SMIN", "IEE3", "", 2)};
    dashboard.executedBySector.points = {point("", "SMIN", "IEE3", "", 3)};
    dashboard.pendingBySector.points = {point("", "SMME", "MEL1", "", 4)};

    const auto charts =
        ActivityAnalyticsChartModelBuilder::buildDashboard(period, period, dashboard);

    CHECK(charts.registeredBySector.categories == std::vector<std::string>{"IEE3"});
    CHECK(charts.executedBySector.categories == std::vector<std::string>{"IEE3"});
    CHECK(charts.pendingBySector.categories == std::vector<std::string>{"MEL1"});
}

TEST_CASE("dashboard charts keep their series names") {
    const ssa::domain::AnalyticsPeriod period{{2026, 1}, {2026, 2}};
    ssa::application::ActivityAnalyticsDashboard dashboard;
    dashboard.registeredBySector.points = {point("", "SMIN", "IEE3", "", 2)};
    dashboard.executedBySector.points = {point("", "SMIN", "IEE3", "", 3)};
    auto overdue = point("202601", "SMIN", "IEE3", "", 1);
    overdue.deadlineClass = DeadlineClass::Overdue;
    dashboard.pendingDeadlineWeekly.points = {overdue};

    const auto charts =
        ActivityAnalyticsChartModelBuilder::buildDashboard(period, period, dashboard);
    const auto names = [](const ssa::application::AnalyticsChartModel& model) {
        std::vector<std::string> seriesNames;
        for (const auto& series : model.series) {
            seriesNames.push_back(series.name);
        }
        return seriesNames;
    };

    CHECK(names(charts.registeredBySector) == std::vector<std::string>{"total"});
    CHECK(names(charts.registeredMonthly) == std::vector<std::string>{"total"});
    CHECK(names(charts.executedBySector) == std::vector<std::string>{"registered_in_period",
                                                                     "registered_before_period",
                                                                     "registration_unknown"});
    CHECK(names(charts.pendingDeadlineQuantity) ==
          std::vector<std::string>{"on_time", "warning", "overdue"});
    CHECK(names(charts.pendingDeadlinePercentage) == names(charts.pendingDeadlineQuantity));
}
