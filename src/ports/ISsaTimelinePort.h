// Port for reading the stored situation and event observations of one SSA (its timeline data).
#pragma once

#include "domain/SsaTimeline.h"

#include <stop_token>
#include <string>
#include <vector>

namespace ssa::ports {

    // The stored observations of one SSA, as written by the import (P102).
    struct SsaTimelineData {
        std::vector<domain::SsaSituationObservation> situations;
        std::vector<domain::SsaEventObservation> events;
    };

    class ISsaTimelinePort {
      public:
        virtual ~ISsaTimelinePort() = default;
        [[nodiscard]] virtual SsaTimelineData timeline(const std::string& numeroSsa,
                                                       std::stop_token stopToken) const = 0;
    };

} // namespace ssa::ports
