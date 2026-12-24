// Implementation of ActivityAnalyticsService: request validation, cancellation and dashboard load.
#include "application/ActivityAnalyticsService.h"

#include "domain/ActivityAnalyticsTypes.h"

#include <stdexcept>
#include <system_error>
#include <utility>

namespace ssa::application {

    namespace {

        void throwIfCanceled(const std::stop_token& stopToken) {
            if (stopToken.stop_requested()) {
                throw std::system_error(std::make_error_code(std::errc::operation_canceled),
                                        "activity analytics service canceled");
            }
        }

        void validateRequest(const domain::AnalyticsRequest& request) {
            if (const auto error = domain::validateAnalyticsRequest(request)) {
                throw std::invalid_argument(*error);
            }
        }

        void validatePeriodAndWarning(const domain::AnalyticsPeriod& period,
                                      const std::optional<int> warningWindowDays) {
            if (!domain::isValidPeriod(period)) {
                throw std::invalid_argument(domain::analytics_reason::kPeriodInvalid);
            }
            if (warningWindowDays.has_value() &&
                !domain::isValidWarningWindowDays(*warningWindowDays)) {
                throw std::invalid_argument(domain::kWarningWindowRangeError);
            }
        }

    } // namespace

    domain::AnalyticsRequest dashboardRequest(const domain::AnalyticsMetric metric,
                                              const domain::AnalyticsPeriod& period,
                                              const domain::TimeGrain grain,
                                              const domain::Breakdown breakdown,
                                              const std::optional<int> warningWindowDays) {
        return {.metric = metric,
                .period = period,
                .grain = grain,
                .breakdown = breakdown,
                .personRole = domain::PersonRole::Executor,
                .warningWindowDays = warningWindowDays};
    }

    const domain::AnalyticsSeriesResult&
    ActivityAnalyticsDashboard::pendingDeadlinePercentage() const noexcept {
        return pendingDeadlineWeekly;
    }

    const domain::AnalyticsSeriesResult&
    ActivityAnalyticsDashboard::pendingDeadlineQuantity() const noexcept {
        return pendingDeadlineWeekly;
    }

    ActivityAnalyticsService::ActivityAnalyticsService(
        std::shared_ptr<const ports::IActivityAnalyticsPort> port,
        std::shared_ptr<ports::IActivityAnalyticsSettingsPort> settingsPort,
        std::shared_ptr<const ports::IActivityAnalyticsPreparationPort> preparationPort)
        : port_(std::move(port)), settingsPort_(std::move(settingsPort)),
          preparationPort_(std::move(preparationPort)) {
        if (!port_) {
            throw std::invalid_argument("activity analytics port is required");
        }
    }

    bool ActivityAnalyticsService::needsPreparation() const noexcept {
        return preparationPort_ != nullptr;
    }

    bool ActivityAnalyticsService::prepare(const std::stop_token& stopToken) const {
        return !preparationPort_ || preparationPort_->prepare(stopToken);
    }

    domain::AnalyticsSeriesResult
    ActivityAnalyticsService::series(const domain::AnalyticsRequest& request,
                                     const std::stop_token& stopToken) const {
        validateRequest(request);
        throwIfCanceled(stopToken);
        auto result = port_->series(request, stopToken);
        throwIfCanceled(stopToken);
        return result;
    }

    domain::AnalyticsDimensionValues
    ActivityAnalyticsService::dimensionValues(const domain::AnalyticsRequest& request,
                                              const std::stop_token& stopToken) const {
        validatePeriodAndWarning(request.period, request.warningWindowDays);
        throwIfCanceled(stopToken);
        auto result = port_->dimensionValues(request, stopToken);
        throwIfCanceled(stopToken);
        return result;
    }

    std::vector<domain::AnalyticsPoint>
    ActivityAnalyticsService::personAreas(const domain::AnalyticsRequest& request,
                                          const std::stop_token& stopToken) const {
        validatePeriodAndWarning(request.period, request.warningWindowDays);
        throwIfCanceled(stopToken);
        auto result = port_->personAreas(request, stopToken);
        throwIfCanceled(stopToken);
        return result;
    }

    std::vector<domain::AnalyticsMetricAvailability>
    ActivityAnalyticsService::availability(const std::stop_token& stopToken) const {
        throwIfCanceled(stopToken);
        auto result = port_->availability(stopToken);
        throwIfCanceled(stopToken);
        return result;
    }

    std::optional<int>
    ActivityAnalyticsService::warningWindowDays(const std::stop_token& stopToken) const {
        throwIfCanceled(stopToken);
        if (!settingsPort_) {
            return std::nullopt;
        }
        auto result = settingsPort_->warningWindowDays(stopToken);
        throwIfCanceled(stopToken);
        return result;
    }

    void ActivityAnalyticsService::setWarningWindowDays(const int days,
                                                        const std::stop_token& stopToken) const {
        if (!domain::isValidWarningWindowDays(days)) {
            throw std::invalid_argument(domain::kWarningWindowRangeError);
        }
        throwIfCanceled(stopToken);
        if (!settingsPort_) {
            throw std::logic_error("activity analytics settings port is unavailable");
        }
        // The port returns only after its commit; a cancel arriving later must not
        // hide a value that is already persisted.
        settingsPort_->setWarningWindowDays(days, stopToken);
    }

    ActivityAnalyticsDashboard ActivityAnalyticsService::loadDashboard(
        const domain::AnalyticsPeriod& reportPeriod, const domain::AnalyticsPeriod& historyPeriod,
        const std::optional<int> warningWindowDays, const std::stop_token& stopToken) const {
        validatePeriodAndWarning(reportPeriod, warningWindowDays);
        validatePeriodAndWarning(historyPeriod, std::nullopt);

        ActivityAnalyticsDashboard dashboard;
        dashboard.registeredBySector = series(
            dashboardRequest(domain::AnalyticsMetric::Registered, reportPeriod,
                             domain::TimeGrain::WholePeriod, domain::Breakdown::DivisionSector),
            stopToken);
        dashboard.registeredMonthly = series(
            dashboardRequest(domain::AnalyticsMetric::Registered, historyPeriod,
                             domain::TimeGrain::IsoReferenceMonth, domain::Breakdown::Division),
            stopToken);
        dashboard.executedBySector = series(
            dashboardRequest(domain::AnalyticsMetric::Executed, reportPeriod,
                             domain::TimeGrain::WholePeriod, domain::Breakdown::DivisionSector),
            stopToken);
        dashboard.executedMonthly = series(
            dashboardRequest(domain::AnalyticsMetric::Executed, historyPeriod,
                             domain::TimeGrain::IsoReferenceMonth, domain::Breakdown::Division),
            stopToken);
        dashboard.partialAttentionBySector = series(
            dashboardRequest(domain::AnalyticsMetric::PartialAttention, reportPeriod,
                             domain::TimeGrain::WholePeriod, domain::Breakdown::DivisionSector),
            stopToken);
        dashboard.spgBySector = series(dashboardRequest(domain::AnalyticsMetric::Spg, reportPeriod,
                                                        domain::TimeGrain::WholePeriod,
                                                        domain::Breakdown::DivisionSector),
                                       stopToken);
        dashboard.apgBySector = series(dashboardRequest(domain::AnalyticsMetric::Apg, reportPeriod,
                                                        domain::TimeGrain::WholePeriod,
                                                        domain::Breakdown::DivisionSector),
                                       stopToken);
        dashboard.aplBySector = series(dashboardRequest(domain::AnalyticsMetric::Apl, reportPeriod,
                                                        domain::TimeGrain::WholePeriod,
                                                        domain::Breakdown::DivisionSector),
                                       stopToken);
        dashboard.pendingBySector = series(
            dashboardRequest(domain::AnalyticsMetric::Pending, reportPeriod,
                             domain::TimeGrain::WholePeriod, domain::Breakdown::DivisionSector),
            stopToken);
        dashboard.pendingMonthly = series(
            dashboardRequest(domain::AnalyticsMetric::Pending, historyPeriod,
                             domain::TimeGrain::IsoReferenceMonth, domain::Breakdown::Division),
            stopToken);
        dashboard.issuedByDivision =
            series(dashboardRequest(domain::AnalyticsMetric::Issued, reportPeriod,
                                    domain::TimeGrain::WholePeriod, domain::Breakdown::Division),
                   stopToken);
        dashboard.issuedMonthly = series(
            dashboardRequest(domain::AnalyticsMetric::Issued, historyPeriod,
                             domain::TimeGrain::IsoReferenceMonth, domain::Breakdown::Division),
            stopToken);
        if (warningWindowDays.has_value()) {
            dashboard.pendingDeadlineWeekly =
                series(dashboardRequest(domain::AnalyticsMetric::PendingDeadline, reportPeriod,
                                        domain::TimeGrain::IsoWeek,
                                        domain::Breakdown::DivisionSector, warningWindowDays),
                       stopToken);
        } else {
            dashboard.pendingDeadlineWeekly.complete = false;
            dashboard.pendingDeadlineWeekly.unavailableReason =
                domain::analytics_reason::kWarningWindowMissing;
        }
        throwIfCanceled(stopToken);
        return dashboard;
    }

} // namespace ssa::application
