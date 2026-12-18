// The pending action of an SSA (owner 2026-12-17, P195 "1. b"): the first category whose rule its
// row meets, in the order below; none when no rule applies. Each category is a report of
// docs/contracts/sam-ssa-analytics.md (4.2, 7 and 9.7) with the P196 split of the waiting states;
// plan: docs/plans/2026-12-17-p195-acao-pendente.md. Read from the row, never stored.
#pragma once

#include "domain/StageIndicators.h"

#include <array>
#include <cstdint>
#include <span>
#include <string_view>

namespace ssa::domain {

    inline constexpr std::string_view kPendingActionColumnKey = "acao_pendente";

    enum class PendingActionRule : std::uint8_t {
        // The situation is one of the codes.
        Codes,
        // One of the codes and SAM's programming deviation mark (kDeviationMarkColumnKey).
        DeviationMarked,
        // One of the codes, no deviation mark, and the partial execution mark.
        PartialOnly,
        // One of the codes and the "Status prazo" rule (classifyDeadline, 9.7, no warning window,
        // to today) calls it overdue.
        Overdue,
    };

    struct PendingActionCategory final {
        // The text of the column, as the user reads and filters it.
        std::string_view label;
        std::span<const std::string_view> codes;
        PendingActionRule rule{PendingActionRule::Codes};
    };

    inline constexpr std::array<std::string_view, 1> kReprogrammingCodes{"SRP"};            // R04
    inline constexpr std::array<std::string_view, 2> kExecutionApprovalCodes{"SAS", "SAD"}; // 4.3
    inline constexpr std::array<std::string_view, 2> kCancellationApprovalCodes{"SCS",
                                                                                "SCD"}; // R12

    inline constexpr std::array kPendingActionCategories{
        PendingActionCategory{"Aprova\xC3\xA7\xC3\xA3o da emiss\xC3\xA3o", kEmissionApprovalCodes,
                              PendingActionRule::Codes},                                 // R06
        PendingActionCategory{"Planejamento", kPlanningCodes, PendingActionRule::Codes}, // R05
        PendingActionCategory{"Programa\xC3\xA7\xC3\xA3o", kProgrammingCodes,
                              PendingActionRule::Codes}, // R01
        PendingActionCategory{"Desvio de programa\xC3\xA7\xC3\xA3o", kDeviationCodes,
                              PendingActionRule::DeviationMarked}, // R02
        PendingActionCategory{"Execu\xC3\xA7\xC3\xA3o parcial", kDeviationCodes,
                              PendingActionRule::PartialOnly}, // R07
        PendingActionCategory{"Reprograma\xC3\xA7\xC3\xA3o", kReprogrammingCodes,
                              PendingActionRule::Codes}, // R04
        PendingActionCategory{"Execu\xC3\xA7\xC3\xA3o atrasada", kExecutionCodes,
                              PendingActionRule::Overdue}, // R09 with 9.7
        PendingActionCategory{"Aprova\xC3\xA7\xC3\xA3o da execu\xC3\xA7\xC3\xA3o",
                              kExecutionApprovalCodes, PendingActionRule::Codes},
        PendingActionCategory{"Cancelamento", kCancellationApprovalCodes,
                              PendingActionRule::Codes}, // R12
    };

} // namespace ssa::domain
