// Port for the indicators per stage of the SSA over the rows of a browse request.
#pragma once

#include "domain/SsaTypes.h"
#include "domain/StageIndicators.h"

#include <stop_token>
#include <string>
#include <vector>

namespace ssa::ports {

    class IStageIndicatorPort {
      public:
        virtual ~IStageIndicatorPort() = default;

        // One indicator per domain::kStageDefinitions entry, in that order, over the rows the
        // filters of `request` select (its page, sort and columns change nothing).
        // `observedDate` (YYYY-MM-DD) is the day the "Status prazo" deadline is measured to.
        [[nodiscard]] virtual std::vector<domain::StageIndicator>
        stageIndicators(const domain::SsaPageRequest& request, const std::string& observedDate,
                        std::stop_token stopToken = {}) const = 0;
    };

} // namespace ssa::ports
