// Catch2 tests of HoldTheDoor: each rule, and what it records around the fetch.
#include "application/HoldTheDoor.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <memory>
#include <optional>
#include <stdexcept>
#include <stop_token>
#include <utility>
#include <vector>

namespace {

    using namespace std::chrono_literals;
    using ssa::application::HoldTheDoor;
    using ssa::application::samHold;
    using ssa::ports::SamAction;
    using ssa::ports::SamActionOutcome;
    using ssa::ports::SamActionSource;
    using ssa::ports::SamActionTime;
    using ssa::ports::WorkflowStatus;
    namespace codes = ssa::ports::sam_hold;

    constexpr SamActionTime kNow{std::chrono::sys_days{std::chrono::year{2027} / 1 / 4} + 12h};

    SamAction ended(const std::chrono::seconds ago, const SamActionOutcome outcome,
                    const SamActionSource source = SamActionSource::Api) {
        return {source, kNow - ago, kNow - ago, outcome};
    }

    void requireHold(const std::vector<SamAction>& recent, const std::string_view code,
                     const std::chrono::seconds wait,
                     const SamActionSource source = SamActionSource::Api) {
        const auto hold = samHold(source, kNow, recent);
        REQUIRE(hold);
        CHECK(hold->code == code);
        CHECK(hold->nextAt == kNow + wait);
    }

    class FakeApi final : public ssa::ports::ISamRefreshPort {
      public:
        ssa::ports::SamFetchResult fetch(const ssa::ports::SamRefreshRequest&,
                                         std::stop_token = {}) override {
            ++calls;
            clock += takes;
            if (throws) {
                throw std::runtime_error("collector broke");
            }
            return {status, "answer of the api", {}};
        }

        bool discardArtifacts() override {
            ++discards;
            return true;
        }

        WorkflowStatus status = WorkflowStatus::Succeeded;
        std::chrono::milliseconds takes = 40s;
        std::chrono::system_clock::time_point clock{kNow};
        bool throws = false;
        int calls = 0;
        int discards = 0;
    };

    class MemoryLog final : public ssa::ports::ISamActionLog {
      public:
        std::optional<std::int64_t> start(const SamActionSource source, const SamActionTime now,
                                          const SamActionTime since,
                                          const MayStart& mayStart) override {
            if (broken) {
                throw std::runtime_error("disk full");
            }
            CHECK(since == now - 24h);
            if (!mayStart(actions)) {
                return std::nullopt;
            }
            actions.push_back({source, now, now, SamActionOutcome::Running});
            return static_cast<std::int64_t>(actions.size()) - 1;
        }

        void finish(const std::int64_t id, const SamActionTime now,
                    const SamActionOutcome outcome) override {
            auto& action = actions.at(static_cast<std::size_t>(id));
            action.endedAt = now;
            action.outcome = outcome;
        }

        std::vector<SamAction> actions;
        bool broken = false;
    };

    struct Door {
        std::shared_ptr<FakeApi> api = std::make_shared<FakeApi>();
        std::shared_ptr<MemoryLog> log = std::make_shared<MemoryLog>();
        HoldTheDoor door{api, log, [api = api] { return api->clock; }};
    };

} // namespace

TEST_CASE("the first SAM action of the day is free") {
    CHECK_FALSE(samHold(SamActionSource::Api, kNow, {}));
    CHECK_FALSE(samHold(SamActionSource::Spreadsheet, kNow, {}));
}

TEST_CASE("one SAM action at a time, and a cut one frees the door after ten minutes") {
    const auto running = [](const std::chrono::seconds ago) {
        return std::vector{ended(ago, SamActionOutcome::Running)};
    };
    requireHold(running(2min), codes::kAnotherRunning, 8min);
    requireHold(running(2min), codes::kAnotherRunning, 8min, SamActionSource::Spreadsheet);
    // The clock went back two seconds under a running action.
    requireHold(running(-2s), codes::kAnotherRunning, 10min + 2s);
    CHECK_FALSE(samHold(SamActionSource::Api, kNow, running(10min)));
}

TEST_CASE("the pause between SAM actions follows the source") {
    requireHold({ended(1min, SamActionOutcome::Succeeded)}, codes::kTooSoon, 4min);
    requireHold({ended(1min, SamActionOutcome::Canceled)}, codes::kTooSoon, 4min);
    CHECK_FALSE(samHold(SamActionSource::Api, kNow, {ended(5min, SamActionOutcome::Succeeded)}));

    const std::vector sheet{ended(20s, SamActionOutcome::Succeeded, SamActionSource::Spreadsheet)};
    requireHold(sheet, codes::kTooSoon, 40s, SamActionSource::Spreadsheet);
    CHECK_FALSE(samHold(SamActionSource::Api, kNow, sheet));
}

TEST_CASE("SAM failures in a row wait 15, 30 and 60 minutes and a success clears them") {
    std::vector actions{ended(5min, SamActionOutcome::Failed)};
    requireHold(actions, codes::kAfterFailure, 10min);
    actions.insert(actions.begin(), ended(30min, SamActionOutcome::Failed));
    requireHold(actions, codes::kAfterFailure, 25min);
    actions.insert(actions.begin(), ended(90min, SamActionOutcome::Failed));
    requireHold(actions, codes::kAfterFailure, 55min);
    actions.insert(actions.begin(), ended(180min, SamActionOutcome::Failed));
    requireHold(actions, codes::kAfterFailure, 55min);
    // A failure of one source holds the other: the SAM behind them is the same.
    requireHold(actions, codes::kAfterFailure, 55min, SamActionSource::Spreadsheet);

    CHECK_FALSE(samHold(
        SamActionSource::Api, kNow,
        {ended(20min, SamActionOutcome::Failed), ended(6min, SamActionOutcome::Succeeded)}));
}

TEST_CASE("sixty SAM actions in 24 hours close the door until the oldest leaves") {
    std::vector<SamAction> actions;
    for (int index = 0; index < 59; ++index) {
        actions.push_back(ended(23h - index * 20min, SamActionOutcome::Succeeded));
    }
    CHECK_FALSE(samHold(SamActionSource::Api, kNow, actions));
    actions.push_back(ended(10min, SamActionOutcome::Succeeded, SamActionSource::Spreadsheet));
    requireHold(actions, codes::kDailyLimit, 1h);
    // The time shown is the one of the last rule to open.
    actions.push_back(ended(1min, SamActionOutcome::Succeeded));
    requireHold(actions, codes::kDailyLimit, 1h + 20min);
}

TEST_CASE("the default refresh interval never meets the door") {
    std::vector<SamAction> recent;
    for (auto ago = 24h - 30min; ago > 0min; ago -= 30min) {
        recent.push_back(
            {SamActionSource::Api, kNow - ago, kNow - ago + 3min, SamActionOutcome::Succeeded});
    }
    CHECK(recent.size() == 47);
    CHECK_FALSE(samHold(SamActionSource::Api, kNow, recent));
}

TEST_CASE("rejected options and a clock set back do not close the door") {
    CHECK_FALSE(samHold(SamActionSource::Api, kNow, {ended(1s, SamActionOutcome::NotSent)}));
    CHECK_FALSE(samHold(SamActionSource::Api, kNow, {ended(-24h, SamActionOutcome::Running)}));
}

TEST_CASE("the door records each action and holds the next one without reaching the SAM") {
    Door test;
    CHECK(test.door.fetch({}).ok());
    REQUIRE(test.log->actions.size() == 1);
    CHECK(test.log->actions.front().outcome == SamActionOutcome::Succeeded);
    CHECK(test.log->actions.front().startedAt == kNow);
    CHECK(test.log->actions.front().endedAt == kNow + 40s);

    const auto held = test.door.fetch({});
    CHECK(held.status == WorkflowStatus::Rejected);
    CHECK(held.message.starts_with(codes::kTooSoon));
    CHECK(codes::nextAt(held.message) == kNow + 40s + 5min);
    CHECK(test.api->calls == 1);
    CHECK(test.log->actions.size() == 1);

    test.api->clock += 5min;
    CHECK(test.door.fetch({}).ok());
    CHECK(test.api->calls == 2);

    CHECK(test.door.discardArtifacts());
    CHECK(test.api->discards == 1);
}

TEST_CASE("only a rejection of the options on this computer is not counted") {
    const auto outcome = [](const WorkflowStatus status, const std::chrono::milliseconds takes) {
        Door test;
        test.api->status = status;
        test.api->takes = takes;
        CHECK(test.door.fetch({}).status == status);
        REQUIRE(test.log->actions.size() == 1);
        return test.log->actions.front().outcome;
    };
    CHECK(outcome(WorkflowStatus::Rejected, 20ms) == SamActionOutcome::NotSent);
    // The result with too many rows is rejected after the SAM answered.
    CHECK(outcome(WorkflowStatus::Rejected, 30s) == SamActionOutcome::Succeeded);
    CHECK(outcome(WorkflowStatus::Failed, 20ms) == SamActionOutcome::Failed);
    CHECK(outcome(WorkflowStatus::Canceled, 20ms) == SamActionOutcome::Canceled);
}

TEST_CASE("a SAM action that ends in an exception counts as a failure") {
    Door test;
    test.api->throws = true;
    CHECK_THROWS(test.door.fetch({}));
    REQUIRE(test.log->actions.size() == 1);
    CHECK(test.log->actions.front().outcome == SamActionOutcome::Failed);
}

TEST_CASE("without the record nothing reaches the SAM") {
    Door test;
    test.log->broken = true;
    const auto result = test.door.fetch({});
    CHECK(result.status == WorkflowStatus::Failed);
    CHECK(result.diagnostic == "disk full");
    CHECK(test.api->calls == 0);
}

TEST_CASE("a canceled refresh neither reaches the SAM nor counts") {
    Door test;
    std::stop_source stop;
    stop.request_stop();
    CHECK(test.door.fetch({}, stop.get_token()).status == WorkflowStatus::Canceled);
    CHECK(test.api->calls == 0);
    CHECK(test.log->actions.empty());
}
