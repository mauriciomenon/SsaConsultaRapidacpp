// Port for the startup step of activity analytics: brings the stored history up to the current
// week before the first read. Runs off the GUI thread (owner 2026-12-04, P148 o7).
#pragma once

#include <stop_token>

namespace ssa::ports {

    class IActivityAnalyticsPreparationPort {
      public:
        virtual ~IActivityAnalyticsPreparationPort() = default;

        virtual void prepare(const std::stop_token& stopToken) const = 0;
    };

} // namespace ssa::ports
