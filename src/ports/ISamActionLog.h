// Port for the record of the actions that reach the SAM (an API round, a spreadsheet extraction),
// and the codes of an action that HoldTheDoor held. No other function of the program uses it.
#pragma once

#include <charconv>
#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ssa::ports {

    using SamActionTime = std::chrono::sys_seconds;

    enum class SamActionSource { Api, Spreadsheet };

    // NotSent: refused by the checks of this computer, before any request.
    enum class SamActionOutcome { Running, Succeeded, Failed, Canceled, NotSent };

    struct SamAction {
        SamActionSource source = SamActionSource::Api;
        SamActionTime startedAt;
        SamActionTime endedAt; // startedAt while it runs
        SamActionOutcome outcome = SamActionOutcome::Running;
    };

    class ISamActionLog {
      public:
        using MayStart = std::function<bool(const std::vector<SamAction>& recent)>;

        virtual ~ISamActionLog() = default;

        // Gives mayStart the actions started after `since`, oldest first, and records the start
        // when it answers true; empty when it answers false. One transaction does both, so two
        // windows never start together. Throws when the record cannot be read or written.
        [[nodiscard]] virtual std::optional<std::int64_t> start(SamActionSource source,
                                                                SamActionTime now,
                                                                SamActionTime since,
                                                                const MayStart& mayStart) = 0;

        // Never throws: an end that cannot be written goes to the log of the program.
        virtual void finish(std::int64_t id, SamActionTime now, SamActionOutcome outcome) = 0;
    };

    // Codes at the start of SamFetchResult::message, as lock_failure in WorkflowCodes.h: the
    // presentation gives the text of the screen.
    namespace sam_hold {

        inline constexpr std::string_view kAnotherRunning = "sam_held_another_running";
        inline constexpr std::string_view kTooSoon = "sam_held_too_soon";
        inline constexpr std::string_view kAfterFailure = "sam_held_after_failure";
        inline constexpr std::string_view kDailyLimit = "sam_held_daily_limit";

        inline constexpr std::string_view kNextKey = " next_at=";

        [[nodiscard]] inline std::string message(const std::string_view code,
                                                 const SamActionTime nextAt) {
            return std::string{code} + std::string{kNextKey} +
                   std::to_string(nextAt.time_since_epoch().count());
        }

        // When the next action may start, as message() wrote it; empty for any other text.
        [[nodiscard]] inline std::optional<SamActionTime> nextAt(std::string_view text) {
            const auto key = text.find(kNextKey);
            if (key == std::string_view::npos) {
                return std::nullopt;
            }
            text.remove_prefix(key + kNextKey.size());
            std::int64_t seconds = 0;
            const auto parsed = std::from_chars(text.data(), text.data() + text.size(), seconds);
            return parsed.ec == std::errc{}
                       ? std::optional{SamActionTime{std::chrono::seconds{seconds}}}
                       : std::nullopt;
        }

    } // namespace sam_hold

} // namespace ssa::ports
