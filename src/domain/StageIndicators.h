// Indicators per stage of the SSA over the rows of the current search: the SAM report families
// Emissao, Planejamento, Programacao and Execucao (owner 2026-12-03). Every number follows a rule
// of docs/contracts/sam-ssa-analytics.md: 4.2 (states), 6.3 (missing is never zero), 7.1 R01,
// 7.2 R02, 7.5 R05, 7.6 R06, 7.9 R09 and 9.7 (deadline classes).
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace ssa::domain {

    enum class SsaStage : std::uint8_t {
        Emission,
        Planning,
        Programming,
        Execution,
    };

    // The second line of a stage card and the rule that gives it.
    enum class StageLateRule : std::uint8_t {
        // The contract has no rule for the line: the card has none.
        None,
        // R02: the SSAs now in a waiting/deviation state of the section 4.2 table.
        Deviation,
        // The stage's SSAs that the "Status prazo" rule (classifyDeadline, 9.7) calls overdue.
        Overdue,
    };

    // Situation codes each stage counts (section 4.2).
    inline constexpr std::array<std::string_view, 2> kEmissionApprovalCodes{"ASE", "ADI"}; // R06
    inline constexpr std::array<std::string_view, 1> kPlanningCodes{"APL"};                // R05
    inline constexpr std::array<std::string_view, 1> kProgrammingCodes{"APG"};             // R01
    inline constexpr std::array<std::string_view, 1> kExecutionCodes{"SPG"};               // R09
    // Waiting/deviation states of the section 4.2 table (relevant to R02, R03 and R07).
    inline constexpr std::array<std::string_view, 11> kDeviationCodes{
        "AAD", "AAT", "ACC", "ACS", "ADM", "AIM", "ALE", "AMP", "APV", "ASL", "ASO"};

    struct StageDefinition final {
        SsaStage stage{SsaStage::Emission};
        std::span<const std::string_view> codes;
        StageLateRule lateRule{StageLateRule::None};
    };

    // The cards, in the order they are shown.
    inline constexpr std::array kStageDefinitions{
        StageDefinition{SsaStage::Emission, kEmissionApprovalCodes, StageLateRule::None},
        StageDefinition{SsaStage::Planning, kPlanningCodes, StageLateRule::None},
        StageDefinition{SsaStage::Programming, kProgrammingCodes, StageLateRule::Deviation},
        StageDefinition{SsaStage::Execution, kExecutionCodes, StageLateRule::Overdue},
    };

    // ISO weeks of a stage trend, oldest first (the approved drawing).
    inline constexpr std::size_t kStageTrendWeeks = 6;

    struct StageIndicator final {
        SsaStage stage{SsaStage::Emission};
        // Empty when the search has no row: there is nothing to count, and it is never zero.
        std::optional<std::int64_t> value;
        // By the stage's late rule. Empty with StageLateRule::None, without a value, or when no
        // row of an Overdue stage has a known deadline class.
        std::optional<std::int64_t> late;
        // Stored weekly counts, oldest first; empty when no written rule gives the past weeks.
        std::vector<std::int64_t> trend;
    };

} // namespace ssa::domain
