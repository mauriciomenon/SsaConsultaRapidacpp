// Implementation of HoldTheDoor: the rules, and the record of each action around the fetch.
#include "application/HoldTheDoor.h"

#include "ports/OperationError.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <exception>
#include <string>
#include <utility>

namespace ssa::application {

    namespace {

        using namespace std::chrono_literals;
        using ports::SamActionOutcome;
        using ports::SamActionSource;
        using ports::SamActionTime;
        namespace codes = ports::sam_hold;

        // The limits of this program (design choice), not those of any network or server.
        constexpr std::chrono::seconds kPauseBetweenApiRounds = 5min;
        constexpr std::chrono::seconds kPauseBetweenSpreadsheets = 1min;
        constexpr std::size_t kActionsPerDay = 60;
        constexpr std::array<std::chrono::seconds, 3> kPauseAfterFailures{15min, 30min, 60min};
        // An action with no end after this was cut short (the program or the computer stopped).
        constexpr std::chrono::seconds kLongestAction = 10min;
        constexpr std::chrono::seconds kDay = 24h;
        // A rejection within this time comes from the checks of the options: starting the
        // collector and reading one page of the SAM takes longer.
        constexpr auto kLocalCheck = 1s;

        constexpr std::chrono::seconds pauseBetween(const SamActionSource source) {
            return source == SamActionSource::Api ? kPauseBetweenApiRounds
                                                  : kPauseBetweenSpreadsheets;
        }

        SamActionOutcome outcomeOf(const ports::SamFetchResult& result,
                                   const std::chrono::system_clock::duration elapsed) {
            switch (result.status) {
            case ports::WorkflowStatus::Canceled:
                return SamActionOutcome::Canceled;
            case ports::WorkflowStatus::Failed:
                return SamActionOutcome::Failed;
            case ports::WorkflowStatus::Rejected:
                return elapsed >= 0s && elapsed < kLocalCheck ? SamActionOutcome::NotSent
                                                              : SamActionOutcome::Succeeded;
            default:
                return SamActionOutcome::Succeeded;
            }
        }

        // Without the record there is no limit, so nothing goes out.
        ports::SamFetchResult notRecorded(std::string diagnostic) {
            return {ports::WorkflowStatus::Failed,
                    "SAM action could not be recorded",
                    {},
                    std::move(diagnostic)};
        }

    } // namespace

    std::optional<SamHold> samHold(const SamActionSource source, const SamActionTime now,
                                   const std::vector<ports::SamAction>& recent) {
        std::optional<SamHold> hold;
        // Of the rules that hold, the last one to open gives the time.
        const auto holdUntil = [&](const std::string_view code, const SamActionTime nextAt) {
            if (nextAt > now && (!hold || nextAt > hold->nextAt)) {
                hold = SamHold{code, nextAt};
            }
        };
        std::vector<SamActionTime> starts;
        std::size_t failures = 0;
        SamActionTime lastFailure;
        for (const auto& action : recent) {
            // A start far ahead comes from a clock that was set back.
            if (action.outcome == SamActionOutcome::NotSent ||
                action.startedAt > now + kLongestAction) {
                continue;
            }
            starts.push_back(action.startedAt);
            if (action.outcome == SamActionOutcome::Running) {
                holdUntil(codes::kAnotherRunning, action.startedAt + kLongestAction);
                continue;
            }
            const auto endedAt = std::min(action.endedAt, now);
            if (action.source == source) {
                holdUntil(codes::kTooSoon, endedAt + pauseBetween(source));
            }
            if (action.outcome == SamActionOutcome::Failed) {
                ++failures;
                lastFailure = endedAt;
            } else if (action.outcome == SamActionOutcome::Succeeded) {
                failures = 0;
            }
        }
        if (failures > 0) {
            holdUntil(codes::kAfterFailure,
                      lastFailure +
                          kPauseAfterFailures[std::min(failures, kPauseAfterFailures.size()) - 1]);
        }
        if (starts.size() >= kActionsPerDay) {
            holdUntil(codes::kDailyLimit, starts[starts.size() - kActionsPerDay] + kDay);
        }
        return hold;
    }

    HoldTheDoor::HoldTheDoor(std::shared_ptr<ports::ISamRefreshPort> api,
                             std::shared_ptr<ports::ISamActionLog> log, Clock clock)
        : api_(std::move(api)), log_(std::move(log)), clock_(std::move(clock)) {}

    ports::SamFetchResult HoldTheDoor::fetch(const ports::SamRefreshRequest& request,
                                             const std::stop_token stopToken) {
        if (stopToken.stop_requested()) {
            return {ports::WorkflowStatus::Canceled, "SAM refresh was canceled", {}};
        }
        const auto startedAt = clock_();
        const auto now = std::chrono::floor<std::chrono::seconds>(startedAt);
        std::optional<SamHold> hold;
        std::optional<std::int64_t> action;
        try {
            action = log_->start(SamActionSource::Api, now, now - kDay, [&](const auto& recent) {
                hold = samHold(SamActionSource::Api, now, recent);
                return !hold;
            });
        } catch (const ports::OperationError& error) {
            return notRecorded(error.diagnostic());
        } catch (const std::exception& error) {
            return notRecorded(error.what());
        }
        if (hold) {
            return {ports::WorkflowStatus::Rejected, codes::message(hold->code, hold->nextAt), {}};
        }
        if (!action) {
            return notRecorded("the record gave no answer");
        }
        const auto finish = [&](const SamActionOutcome outcome) {
            log_->finish(*action, std::chrono::floor<std::chrono::seconds>(clock_()), outcome);
        };
        try {
            auto result = api_->fetch(request, stopToken);
            finish(outcomeOf(result, clock_() - startedAt));
            return result;
        } catch (...) {
            // Counted as a failure, never left open; the caller reports the error.
            finish(SamActionOutcome::Failed);
            throw;
        }
    }

    bool HoldTheDoor::discardArtifacts() {
        return api_->discardArtifacts();
    }

} // namespace ssa::application
