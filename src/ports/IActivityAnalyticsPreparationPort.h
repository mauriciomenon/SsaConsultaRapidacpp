// Port for the startup step of activity analytics: brings the stored history up to the current
// week before the first read. Runs off the GUI thread (owner 2026-12-04, P148 o7).
#pragma once

#include <stop_token>

namespace ssa::ports {

    class IActivityAnalyticsPreparationPort {
      public:
        virtual ~IActivityAnalyticsPreparationPort() = default;

        // False when another reader or writer of the database kept it from finishing (stress
        // test 2026-12-10): nothing was written and it can run again later. Any other failure
        // throws. True also when only the check row of a valid history could not be stored.
        [[nodiscard]] virtual bool prepare(const std::stop_token& stopToken) const = 0;
    };

} // namespace ssa::ports
