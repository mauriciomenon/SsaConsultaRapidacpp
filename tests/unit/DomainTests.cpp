// Catch2 tests of domain catalogs: columns, details field order, value priority, status, relations.
#include "domain/ColumnCatalog.h"
#include "domain/ColumnValuePriorityPolicy.h"
#include "domain/SamDuration.h"
#include "domain/SsaDerivationMode.h"
#include "domain/SsaRelationGraph.h"
#include "domain/SsaTypes.h"
#include "domain/StageIndicators.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <iterator>
#include <limits>
#include <memory>
#include <ranges>
#include <stdexcept>
#include <string>
#include <vector>

TEST_CASE("column catalog exposes visible and general-search contracts") {
    const auto visible = ssa::domain::ColumnCatalog::defaultVisibleKeys();
    const auto search = ssa::domain::ColumnCatalog::generalSearchKeys();

    REQUIRE_FALSE(visible.empty());
    REQUIRE_FALSE(search.empty());
    REQUIRE(ssa::domain::ColumnCatalog::orderedFilterColumnKeys().front() == "situacao");
    REQUIRE(ssa::domain::ColumnCatalog::defaultFilterColumnKey() == "situacao");
    REQUIRE(ssa::domain::ColumnCatalog::contains("numero_ssa"));
    REQUIRE(ssa::domain::ColumnCatalog::contains("situacao"));
    REQUIRE(ssa::domain::ColumnCatalog::contains("qtd_derivadas"));
    REQUIRE_FALSE(ssa::domain::ColumnCatalog::contains("unknown_column"));

    REQUIRE(std::ranges::find(visible, "qtd_derivadas") != visible.end());
    REQUIRE(visible == std::vector<std::string>{"numero_ssa", "situacao", "localizacao_codigo",
                                                "setor_emissor", "setor_executor", "qtd_derivadas",
                                                "descricao_ssa", "semana_cadastro", "solicitante",
                                                "derivada_de", "responsavel_programacao",
                                                "responsavel_execucao", "semana_programada",
                                                "semana_executada", "descricao_execucao"});
    REQUIRE(std::ranges::find(visible, "equipamento") == visible.end());
    REQUIRE(std::ranges::find(visible, "descricao_localizacao") == visible.end());
    REQUIRE(std::ranges::find(visible, "grau_prioridade_emissao") == visible.end());
    REQUIRE(std::ranges::find(visible, "grau_prioridade_planejamento") == visible.end());
    REQUIRE(std::ranges::find(search, "qtd_derivadas") == search.end());
    // Python GUI parity (general_search_columns.py): technical columns stay out of the general
    // search, and the source spreadsheet name is searchable.
    for (const auto* technical :
         {"execucao_parcial", "numero_desvios", "parciais", "situacao_da_parcial",
          "equipamento_retirado", "equipamento_instalado", "desativacao_da_localizacao",
          "instalacao_estimada", "executado", "concluido"}) {
        INFO(technical);
        REQUIRE(std::ranges::find(search, technical) == search.end());
    }
    REQUIRE(std::ranges::find(search, "arquivo_origem") != search.end());
    REQUIRE(
        std::ranges::find(ssa::domain::ColumnCatalog::orderedFilterColumnKeys(), "qtd_derivadas") ==
        ssa::domain::ColumnCatalog::orderedFilterColumnKeys().end());
    const auto* derivedCount = ssa::domain::ColumnCatalog::find("qtd_derivadas");
    REQUIRE(derivedCount != nullptr);

    const auto storage = ssa::domain::ColumnCatalog::storageColumns();
    REQUIRE(std::ranges::none_of(storage, [](const ssa::domain::ColumnDef& column) {
        return column.key == "qtd_derivadas";
    }));
}

TEST_CASE("original values belong to storage only") {
    using Catalog = ssa::domain::ColumnCatalog;
    const auto* original = Catalog::find("valores_originais");
    REQUIRE(original != nullptr);
    REQUIRE(original->type == ssa::domain::ColumnType::Text);
    REQUIRE_FALSE(original->generalSearch);
    REQUIRE(std::ranges::none_of(
        Catalog::all(), [](const auto& column) { return column.key == "valores_originais"; }));
    REQUIRE(std::ranges::any_of(Catalog::schemaColumns(), [](const auto& column) {
        return column.key == "valores_originais";
    }));
    const auto& filters = Catalog::orderedFilterColumnKeys();
    REQUIRE(std::ranges::find(filters, "valores_originais") == filters.end());
    REQUIRE(Catalog::visibleKeysOrDefault({"valores_originais", "numero_ssa"}) ==
            std::vector<std::string>{"numero_ssa"});
    REQUIRE(Catalog::visibleKeysOrDefault({"valores_originais"}) == Catalog::defaultVisibleKeys());
}

TEST_CASE("details field order keeps the default and reconciles a saved list") {
    using Catalog = ssa::domain::ColumnCatalog;
    const auto defaults = Catalog::defaultDetailsFieldKeys();

    // Owner 2026-11-20: execution description after its responsible, sheet date and file last.
    REQUIRE(defaults == std::vector<std::string>{"numero_ssa",
                                                 "situacao",
                                                 "localizacao_codigo",
                                                 "setor_emissor",
                                                 "setor_executor",
                                                 "qtd_derivadas",
                                                 "derivada_de",
                                                 "data_cadastro",
                                                 "semana_cadastro",
                                                 "descricao_ssa",
                                                 "grau_prioridade_emissao",
                                                 "grau_prioridade_planejamento",
                                                 "solicitante",
                                                 "responsavel_programacao",
                                                 "responsavel_execucao",
                                                 "descricao_execucao",
                                                 "descricao_localizacao",
                                                 "equipamento",
                                                 "servico_origem",
                                                 "sistema_origem",
                                                 "execucao_simples",
                                                 "semana_programada",
                                                 "semana_executada",
                                                 "status_execucao_prazo",
                                                 "num_reprogramacoes",
                                                 "total_de_reprogramacoes",
                                                 "execucao_parcial",
                                                 "justificativa",
                                                 "parciais",
                                                 "data_planilha",
                                                 "arquivo_origem"});
    REQUIRE(std::ranges::all_of(defaults,
                                [](const std::string& key) { return Catalog::contains(key); }));
    REQUIRE(Catalog::normalizedDetailsFieldKeys({}) == defaults);
    REQUIRE(Catalog::normalizedDetailsFieldKeys(defaults) == defaults);

    // Unknown, internal and repeated keys are dropped; the saved positions are kept, a display
    // column outside the default list may be given a position, and the default fields the
    // saved list lacks follow in default order.
    const auto merged =
        Catalog::normalizedDetailsFieldKeys({"situacao", "removed_field", "anomalia", "id",
                                             "valores_originais", "situacao", "numero_ssa"});
    REQUIRE(merged.size() == defaults.size() + 1);
    REQUIRE(merged.at(0) == "situacao");
    REQUIRE(merged.at(1) == "anomalia");
    REQUIRE(merged.at(2) == "numero_ssa");
    std::vector<std::string> expectedTail;
    std::ranges::copy_if(defaults, std::back_inserter(expectedTail), [](const std::string& key) {
        return key != "situacao" && key != "numero_ssa";
    });
    REQUIRE(std::vector<std::string>(merged.begin() + 3, merged.end()) == expectedTail);
}

// Owner 2026-12-09 (P181 (3)): a saved order of the filter cards or lines keeps its known keys
// first, once each, and the others follow in default order, so a new card always shows.
TEST_CASE("filter order normalization keeps the saved keys first and appends the rest") {
    using Catalog = ssa::domain::ColumnCatalog;
    const auto cards = Catalog::advancedFilterCardKeys();
    const auto defaultCards = Catalog::normalizedAdvancedFilterCardOrder({});
    REQUIRE(std::ranges::equal(defaultCards, cards));

    const auto saved = Catalog::normalizedAdvancedFilterCardOrder(
        {"week_execution", "removed_card", "macro", "week_execution", "Macro"});
    REQUIRE(saved.size() == cards.size());
    REQUIRE(saved.at(0) == "week_execution");
    REQUIRE(saved.at(1) == "macro");
    std::vector<std::string> expectedTail;
    for (const auto key : cards) {
        if (key != "week_execution" && key != "macro") {
            expectedTail.emplace_back(key);
        }
    }
    REQUIRE(std::vector<std::string>(saved.begin() + 2, saved.end()) == expectedTail);

    // The per-column lines: the row id and the derived counts never get a line.
    const auto& lines = Catalog::orderedFilterColumnKeys();
    REQUIRE(Catalog::normalizedColumnFilterOrder({}) == lines);
    const auto savedLines = Catalog::normalizedColumnFilterOrder({"id", "anomalia"});
    REQUIRE(savedLines.size() == lines.size());
    REQUIRE(savedLines.front() == "anomalia");
    REQUIRE(std::ranges::find(savedLines, "id") == savedLines.end());
}

// P197 (owner 2026-12-17): the durations SAM writes as text sort by their minutes; a year is 365
// days and a month 30; any other text has no value.
TEST_CASE("SAM duration text gives minutes in both of its formats") {
    using ssa::domain::samDurationMinutes;
    constexpr double day = 24.0 * 60.0;
    CHECK(samDurationMinutes("0mi") == 0.0);
    CHECK(samDurationMinutes("19.5mi") == 19.5);
    CHECK(samDurationMinutes("6m, 22h : 2mi") == 6 * 30 * day + 22 * 60 + 2);
    CHECK(samDurationMinutes(" 2a, 10m, 24d 7h : 28mi ") ==
          2 * 365 * day + 10 * 30 * day + 24 * day + 7 * 60 + 28);
    CHECK(samDurationMinutes("P25DT1H9M") == 25 * day + 60 + 9);
    CHECK(samDurationMinutes("P7M8DT10H58M") == 7 * 30 * day + 8 * day + 10 * 60 + 58);
    CHECK(samDurationMinutes("PT30S") == 0.5);
    for (const auto* other : {"", "Fora de Prazo", "P", "PT", "12", "3x", "P1X"}) {
        INFO(other);
        CHECK_FALSE(samDurationMinutes(other).has_value());
    }
}

// P197: the number of a duration is read without std::from_chars(double), which Apple libc++ only
// ships from macOS 26. Up to 15 digits it is one division of two whole numbers; a longer one (SAM
// writes minutes with up to 28 decimals) goes to SsaImportPolicy::parseDouble. Either way it is
// the double the compiler gives the same literal. A sign, an exponent, "inf" and "nan" are not
// part of a duration.
TEST_CASE("SAM duration number is the double of the same literal at any length") {
    using ssa::domain::samDurationMinutes;
    CHECK(samDurationMinutes("19.3mi") == 19.3);
    CHECK(samDurationMinutes("0.1mi") == 0.1);
    CHECK(samDurationMinutes(".5mi") == 0.5);
    CHECK(samDurationMinutes("5.mi") == 5.0);
    CHECK(samDurationMinutes("PT1.5H") == 90.0);
    // 15 digits, the most the division takes; 16 and 29 go to parseDouble.
    CHECK(samDurationMinutes("1234567.89012345mi") == 1234567.89012345);
    CHECK(samDurationMinutes("1234567.890123456mi") == 1234567.890123456);
    CHECK(samDurationMinutes("0.3666666666666666666666666667mi") == 0.3666666666666666666666666667);
    CHECK(samDurationMinutes("1h : 12.066666666666666666666666667mi") ==
          60 + 12.066666666666666666666666667);
    for (const auto* other : {"-3d", "1e2mi", "infh", "nand", "1.5.2mi", ".mi"}) {
        INFO(other);
        CHECK_FALSE(samDurationMinutes(other).has_value());
    }
}

// Owner 2026-12-04 (item 8): none late green, up to 5% yellow, up to 15% orange, above red; the
// exact boundary takes the milder color.
TEST_CASE("stage late level follows the owner's thresholds with milder boundaries") {
    using ssa::domain::StageLateLevel;
    using ssa::domain::stageLateLevel;
    CHECK(stageLateLevel(0, 120) == StageLateLevel::Ok);
    CHECK(stageLateLevel(0, 0) == StageLateLevel::Ok);
    CHECK(stageLateLevel(1, 120) == StageLateLevel::Warning);
    CHECK(stageLateLevel(5, 100) == StageLateLevel::Warning);
    CHECK(stageLateLevel(6, 100) == StageLateLevel::Alert);
    CHECK(stageLateLevel(15, 100) == StageLateLevel::Alert);
    CHECK(stageLateLevel(16, 100) == StageLateLevel::Late);
    CHECK(stageLateLevel(7, 1) == StageLateLevel::Late);
    CHECK(stageLateLevel(3, 0) == StageLateLevel::Late);
}

TEST_CASE("column value priority policy recognizes SMIN and SMME prefixes") {
    CHECK(ssa::domain::isPriorityColumnValue("IEE3"));
    CHECK(ssa::domain::isPriorityColumnValue("MEL4"));
    CHECK(ssa::domain::isPriorityColumnValue("SMIN.DT"));
    CHECK(ssa::domain::isPriorityColumnValue("smme"));
    CHECK_FALSE(ssa::domain::isPriorityColumnValue("SMINX"));
    CHECK_FALSE(ssa::domain::isPriorityColumnValue("MEG2"));
}

TEST_CASE("P114 excluded status code match ignores case like the SQL filter") {
    using ssa::domain::ColumnCatalog;
    CHECK(ColumnCatalog::containsExcludedStatusCode("=STE"));
    CHECK(ColumnCatalog::containsExcludedStatusCode("=ste"));
    CHECK(ColumnCatalog::containsExcludedStatusCode("=Sca"));
    CHECK(ColumnCatalog::containsExcludedStatusCode("ste"));
    CHECK_FALSE(ColumnCatalog::containsExcludedStatusCode("=stex"));
    CHECK_FALSE(ColumnCatalog::containsExcludedStatusCode("=see"));
}

TEST_CASE("ssa relation graph exposes current and linked SSAs only when links exist") {
    const ssa::domain::SsaRecord root{{{"numero_ssa", "202600001"}}};
    const auto rootRelations = ssa::domain::SsaRelationGraph::fromRecord(root);
    REQUIRE(rootRelations.size() == 1);
    CHECK(rootRelations[0].kind == ssa::domain::SsaRelationKind::Current);
    CHECK(rootRelations[0].number == "202600001");

    const ssa::domain::SsaRecord linked{{{"numero_ssa", "202600002"},
                                         {"derivada_de", "202600001"},
                                         {"numero_ssa_relacionada_1", "202600003"}}};
    const auto relations = ssa::domain::SsaRelationGraph::fromRecord(linked);

    REQUIRE(relations.size() == 3);
    CHECK(relations[0].kind == ssa::domain::SsaRelationKind::Current);
    CHECK(relations[0].number == "202600002");
    CHECK(relations[1].kind == ssa::domain::SsaRelationKind::DerivedFrom);
    CHECK(relations[1].number == "202600001");
    CHECK(relations[2].kind == ssa::domain::SsaRelationKind::Related);
    CHECK(relations[2].number == "202600003");
}
