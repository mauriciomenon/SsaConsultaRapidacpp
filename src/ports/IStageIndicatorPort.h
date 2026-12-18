// Port for the indicators per stage of the SSA over the rows of a browse request, and for the
// SSAs each stage card counts.
#pragma once

#include "domain/SsaTypes.h"
#include "domain/StageIndicators.h"

#include <cstddef>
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

        // The SSAs that the card of `stage` counts in stageIndicators for the same `request`,
        // in `order`, at most `rowLimit` of them; `total` counts them all. The default order is
        // the one before 2026-12-17 (newest SSA number first); the screen asks for WorstCase.
        // `observedDate` (YYYY-MM-DD) is the day the overdue mark is measured to, as in
        // stageIndicators; empty, only the "Status prazo" text decides.
        [[nodiscard]] virtual domain::StageSsaList
        stageSsas(const domain::SsaPageRequest& request, domain::SsaStage stage,
                  std::size_t rowLimit,
                  domain::StageSsaOrder order = domain::StageSsaOrder::NumberDescending,
                  const std::string& observedDate = {}, std::stop_token stopToken = {}) const = 0;
    };

} // namespace ssa::ports
