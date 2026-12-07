// Catch2 tests of the analytics service: deadline without configuration and cancellation.
#include "application/ActivityAnalyticsService.h"
#include "ports/IActivityAnalyticsSettingsPort.h"

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <optional>
#include <stop_token>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace {

    using ssa::domain::AnalyticsMetric;
    using ssa::domain::AnalyticsMetricAvailability;
    using ssa::domain::AnalyticsPeriod;
    using ssa::domain::AnalyticsRequest;
    using ssa::domain::AnalyticsSeriesResult;

    class RecordingAnalyticsPort final : public ssa::ports::IActivityAnalyticsPort {
      public:
        [[nodiscard]] AnalyticsSeriesResult series(const AnalyticsRequest& request,
                                                   std::stop_token stopToken) const override {
            static_cast<void>(stopToken);
            requests.push_back(request);
            if (cancelSource != nullptr && cancelAfterCalls.has_value() &&
                requests.size() == *cancelAfterCalls) {
                cancelSource->request_stop();
            }
            return {.sourceRevision = "series-" + std::to_string(requests.size())};
        }

        [[nodiscard]] ssa::domain::AnalyticsDimensionValues
        dimensionValues(const AnalyticsRequest& request, std::stop_token stopToken) const override {
            static_cast<void>(stopToken);
            dimensionRequests.push_back(request);
            return {.divisions = {"SMI"}, .sectors = {"SMIN-A"}, .people = {"Exec A"}};
        }

        [[nodiscard]] std::vector<ssa::domain::AnalyticsPoint>
        personAreas(const AnalyticsRequest&, std::stop_token) const override {
            return {};
        }

        [[nodiscard]] std::vector<AnalyticsMetricAvailability>
        availability(std::stop_token stopToken) const override {
            static_cast<void>(stopToken);
            ++availabilityCalls;
            return {{.metric = AnalyticsMetric::Registered, .available = true}};
        }

        mutable std::vector<AnalyticsRequest> requests;
        mutable std::vector<AnalyticsRequest> dimensionRequests;
        mutable int availabilityCalls{0};
        std::stop_source* cancelSource{nullptr};
        std::optional<std::size_t> cancelAfterCalls;
    };

    class RecordingAnalyticsSettingsPort final : public ssa::ports::IActivityAnalyticsSettingsPort {
      public:
        [[nodiscard]] std::optional<int>
        warningWindowDays(const std::stop_token stopToken) const override {
            if (stopToken.stop_requested()) {
                throw std::system_error(std::make_error_code(std::errc::operation_canceled));
            }
            ++readCalls;
            return value;
        }

        void setWarningWindowDays(const int days, const std::stop_token stopToken) override {
            if (stopToken.stop_requested()) {
                throw std::system_error(std::make_error_code(std::errc::operation_canceled));
            }
            ++writeCalls;
            value = days;
            if (cancelAfterCommit != nullptr) {
                cancelAfterCommit->request_stop();
            }
        }

        mutable int readCalls{0};
        int writeCalls{0};
        std::optional<int> value;
        std::stop_source* cancelAfterCommit{nullptr};
    };

    AnalyticsPeriod period() {
        return {{2026, 1}, {2026, 13}};
    }

    AnalyticsPeriod historyPeriod() {
        return {{2025, 14}, {2026, 13}};
    }

} // namespace

TEST_CASE("activity analytics service marks deadline unavailable without configuration") {
    auto port = std::make_shared<RecordingAnalyticsPort>();
    const ssa::application::ActivityAnalyticsService service(port);

    const auto dashboard = service.loadDashboard(period(), historyPeriod(), std::nullopt);

    REQUIRE(port->requests.size() == 12);
    CHECK(dashboard.pendingDeadlineWeekly.complete == false);
    CHECK_FALSE(dashboard.pendingDeadlineWeekly.available());
    CHECK(dashboard.pendingDeadlineWeekly.unavailableReason ==
          "warning window is required for deadline analytics");
}

TEST_CASE("activity analytics service cancels between dashboard requests") {
    auto port = std::make_shared<RecordingAnalyticsPort>();
    std::stop_source stopSource;
    port->cancelSource = &stopSource;
    port->cancelAfterCalls = 3;
    const ssa::application::ActivityAnalyticsService service(port);

    REQUIRE_THROWS_AS(service.loadDashboard(period(), historyPeriod(), 7, stopSource.get_token()),
                      std::system_error);
    CHECK(port->requests.size() == 3);
}

TEST_CASE("activity analytics service reports a warning setting committed before a late cancel") {
    auto port = std::make_shared<RecordingAnalyticsPort>();
    auto settings = std::make_shared<RecordingAnalyticsSettingsPort>();
    const ssa::application::ActivityAnalyticsService service(port, settings);
    std::stop_source stopSource;
    settings->cancelAfterCommit = &stopSource;

    CHECK_NOTHROW(service.setWarningWindowDays(7, stopSource.get_token()));

    CHECK(stopSource.stop_requested());
    CHECK(settings->writeCalls == 1);
    CHECK(settings->value == std::optional<int>{7});
}
