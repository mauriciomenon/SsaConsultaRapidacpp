// HoldTheDoor: the limit on how often this program reaches the SAM. It is an ISamRefreshPort in
// front of the real one, so it acts only on what goes through that port; the rest of the program
// never meets it.
#pragma once

#include "ports/ISamActionLog.h"
#include "ports/IWorkflowPorts.h"

#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <stop_token>
#include <string_view>
#include <vector>

namespace ssa::application {

    struct SamHold {
        std::string_view code; // one of ports::sam_hold
        ports::SamActionTime nextAt;
    };

    // The rules, without a clock or a database: empty when an action of `source` may start at
    // `now`. `recent` are the actions of the last 24 hours, oldest first.
    [[nodiscard]] std::optional<SamHold> samHold(ports::SamActionSource source,
                                                 ports::SamActionTime now,
                                                 const std::vector<ports::SamAction>& recent);

    class HoldTheDoor final : public ports::ISamRefreshPort {
      public:
        using Clock = std::function<std::chrono::system_clock::time_point()>;

        HoldTheDoor(std::shared_ptr<ports::ISamRefreshPort> api,
                    std::shared_ptr<ports::ISamActionLog> log,
                    Clock clock = std::chrono::system_clock::now);

        [[nodiscard]] ports::SamFetchResult fetch(const ports::SamRefreshRequest& request,
                                                  std::stop_token stopToken = {}) override;
        bool discardArtifacts() override;

      private:
        std::shared_ptr<ports::ISamRefreshPort> api_;
        std::shared_ptr<ports::ISamActionLog> log_;
        Clock clock_;
    };

} // namespace ssa::application
