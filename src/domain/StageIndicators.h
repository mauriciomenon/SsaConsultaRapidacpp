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
#include <string>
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
    // Owner 2026-12-17 (P196, "sim"): of the SSAs in those states, the deviation line counts only
    // the ones SAM marks as in programming deviation (this column filled, R02); the ones waiting
    // after a partial execution (kPartialMarkColumnKey filled and no deviation mark, R07) get a
    // line of their own. On the owner's base (2026-12-17) the 3977 rows split 1917 / 2020, 40
    // with neither mark.
    inline constexpr std::string_view kDeviationMarkColumnKey = "situacao_de_desvio";
    inline constexpr std::string_view kPartialMarkColumnKey = "situacao_da_parcial";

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

    // Owner 2026-12-04 (item 8; contract sam-ssa-analytics.md 10.7): the state of a card by the
    // share of its late line in its number. None late, up to 5%, up to 15%, above 15%; an exact
    // boundary takes the milder level (as in 5.1). A late line over a number of 0 is above 15%.
    enum class StageLateLevel : std::uint8_t {
        Ok,
        Warning,
        Alert,
        Late,
    };

    [[nodiscard]] constexpr StageLateLevel stageLateLevel(const std::int64_t late,
                                                          const std::int64_t value) {
        // Whole numbers: no rounding at the boundaries.
        if (late <= 0) {
            return StageLateLevel::Ok;
        }
        if (late * 100 <= value * 5) {
            return StageLateLevel::Warning;
        }
        if (late * 100 <= value * 15) {
            return StageLateLevel::Alert;
        }
        return StageLateLevel::Late;
    }

    struct StageIndicator final {
        SsaStage stage{SsaStage::Emission};
        // Empty when the search has no row: there is nothing to count, and it is never zero.
        std::optional<std::int64_t> value;
        // By the stage's late rule. Empty with StageLateRule::None, without a value, or when no
        // row of an Overdue stage has a known deadline class.
        std::optional<std::int64_t> late;
        // R07: the SSAs waiting after a partial execution (P196). Only on the stage with the
        // Deviation rule; empty elsewhere and without a value.
        std::optional<std::int64_t> partial;
        // Stored weekly counts, oldest first; empty when no written rule gives the past weeks.
        std::vector<std::int64_t> trend;
    };

    // Owner 2026-12-16: a click on a card lists the SSAs it counts. The size of the list is a
    // design choice ("uma largura maxima definida agora aleatoria podemos refinar").
    inline constexpr std::size_t kStageSsaListLimit = 500;

    // Owner 2026-12-17 (P182 (3), "de acordo" with the design recommendation): the order of a
    // card's list. WorstCase is the order the list opens with: Execucao by the oldest data_limite
    // first, the others by the oldest data_cadastro first, rows without the date last, then the
    // SSA number. The SSA and Localizacao headers sort A-Z and Z-A.
    enum class StageSsaOrder : std::uint8_t {
        WorstCase,
        NumberAscending,
        NumberDescending,
        LocationAscending,
        LocationDescending,
    };

    // One SSA of a card's list, as stored: numero_ssa, localizacao_codigo (the "Localizacao" of
    // the details) and descricao_ssa. `overdue` (owner 2026-12-17, P182 (2)): the "Status prazo"
    // rule calls it overdue (classifyDeadline, 9.7), as the "atrasadas" line of the Execucao card
    // counts it; always false in the stages without that rule.
    struct StageSsa final {
        std::string number;
        std::string location;
        std::string description;
        bool overdue = false;
    };

    struct StageSsaList final {
        // In the order asked for, at most the limit asked for.
        std::vector<StageSsa> rows;
        // Every SSA the card counts: above rows.size() when the limit cut the list.
        std::int64_t total = 0;
    };

} // namespace ssa::domain
