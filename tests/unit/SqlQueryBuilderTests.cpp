#include "query/SqlQueryBuilder.h"

#include "domain/ColumnCatalog.h"
#include "domain/ColumnValuePriorityPolicy.h"
#include "domain/SafePattern.h"
#include "domain/WhitespaceTrim.h"
#include "query/SqlQueryText.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <clocale>
#include <limits>
#include <ranges>
#include <stdexcept>
#include <string_view>
#include <utility>

TEST_CASE("P10 query builders opt into FTS candidates and preserve every LIKE predicate") {
    ssa::domain::SsaPageRequest request;
    request.searchText = "bomba";
    request.pageSize = 17;
    request.pageIndex = 2;
    ssa::domain::DistinctValuesRequest distinct;
    distinct.columnKey = "setor_executor";
    distinct.filter.generalTerms = {{"bomba"}};
    const ssa::query::SqlQueryBuilder plain{"ssa_table", false};
    const ssa::query::SqlQueryBuilder indexed{"ssa_table", true};
    const auto plainPage = plain.build(request);
    const auto indexedPage = indexed.build(request);
    const std::array plainQueries{plainPage.page,
                                  plainPage.count,
                                  plain.buildRows(request),
                                  plain.buildCount(request),
                                  plain.buildDistinctValues(distinct),
                                  plain.buildExecutadasReport(request, false)};
    const std::array indexedQueries{indexedPage.page,
                                    indexedPage.count,
                                    indexed.buildRows(request),
                                    indexed.buildCount(request),
                                    indexed.buildDistinctValues(distinct),
                                    indexed.buildExecutadasReport(request, false)};
    const std::string candidate =
        R"("ssa_table"."id" IN (SELECT rowid FROM search.ssa_fts WHERE ssa_fts MATCH ?) AND )";
    for (std::size_t index = 0; index < plainQueries.size(); ++index) {
        CAPTURE(index);
        const auto& baseline = plainQueries[index];
        auto accelerated = indexedQueries[index];
        REQUIRE(baseline.sql.find(" MATCH ") == std::string::npos);
        const auto position = accelerated.sql.find(candidate);
        REQUIRE(position != std::string::npos);
        REQUIRE(accelerated.sql.find(" LIKE ") != std::string::npos);
        REQUIRE(accelerated.bindings.front() == "\"bomba\"");
        accelerated.sql.erase(position, candidate.size());
        accelerated.bindings.erase(accelerated.bindings.begin());
        REQUIRE(accelerated.sql == baseline.sql);
        REQUIRE(accelerated.bindings == baseline.bindings);
    }
}

TEST_CASE("P10 FTS phrases bind ASCII contains literals and escape embedded quotes") {
    const std::array<std::pair<std::string, std::string>, 8> cases{{
        {"abc", "\"abc\""},
        {"BOMBA", "\"BOMBA\""},
        {"a%b", "\"a%b\""},
        {"a_b", "\"a_b\""},
        {"a\"b", "\"a\"\"b\""},
        {"a\\b", "\"a\\b\""},
        {"%_\"", "\"%_\"\"\""},
        {"abc' OR 1=1 --", "\"abc' OR 1=1 --\""},
    }};
    for (const auto& [text, phrase] : cases) {
        CAPTURE(text);
        const ssa::query::SearchExpression expression{{{text}}};
        const auto baseline = ssa::query::SqlPredicateBuilder{"ssa_table"}.build(expression, {});
        const auto indexed =
            ssa::query::SqlPredicateBuilder{"ssa_table", true}.build(expression, {});
        REQUIRE(indexed.sql.find("ssa_fts MATCH ?") != std::string::npos);
        REQUIRE(indexed.sql.find(text) == std::string::npos);
        REQUIRE(indexed.bindings.front() == phrase);
        REQUIRE(indexed.sql.ends_with(baseline.sql));
        REQUIRE(std::vector<std::string>(indexed.bindings.begin() + 1, indexed.bindings.end()) ==
                baseline.bindings);
    }
}

TEST_CASE("P10 FTS eligibility excludes short Unicode negative and non-contains terms") {
    using ssa::domain::FilterTerm;
    using ssa::domain::MatchMode;
    const std::array<FilterTerm, 9> cases{{
        {""},
        {"a"},
        {"ab"},
        {"a\xC3\xA7o"},
        {"bomba", MatchMode::Contains, true},
        {"bomba", MatchMode::StartsWith},
        {"bomba", MatchMode::EndsWith},
        {"bomba", MatchMode::Equals},
        {"bom.a", MatchMode::SafePattern},
    }};
    for (const auto& term : cases) {
        CAPTURE(term.text, term.negated, static_cast<int>(term.mode));
        const ssa::query::SearchExpression expression{{term}};
        const auto baseline = ssa::query::SqlPredicateBuilder{"ssa_table"}.build(expression, {});
        const auto indexed =
            ssa::query::SqlPredicateBuilder{"ssa_table", true}.build(expression, {});
        REQUIRE(indexed.sql.find(" MATCH ") == std::string::npos);
        REQUIRE(indexed.sql == baseline.sql);
        REQUIRE(indexed.bindings == baseline.bindings);
    }
}

TEST_CASE("P10 FTS does not accelerate per-column filters") {
    ssa::domain::SsaPageRequest request;
    request.columnFilters["descricao_ssa"] = "bomba";
    const auto baseline = ssa::query::SqlQueryBuilder{"ssa_table"}.build(request);
    const auto indexed = ssa::query::SqlQueryBuilder{"ssa_table", true}.build(request);
    REQUIRE(indexed.page.sql.find(" MATCH ") == std::string::npos);
    REQUIRE(indexed.page.sql.find(" LIKE ") != std::string::npos);
    REQUIRE(indexed.page.sql == baseline.page.sql);
    REQUIRE(indexed.count.sql == baseline.count.sql);
    REQUIRE(indexed.page.bindings == baseline.page.bindings);
    REQUIRE(indexed.count.bindings == baseline.count.bindings);
}

TEST_CASE("sql query builder uses bound parameters for search text") {
    ssa::domain::SsaPageRequest request;
    request.searchText = "abc' OR 1=1 --";
    request.pageSize = 50;

    const auto queries = ssa::query::SqlQueryBuilder{}.build(request);

    const std::string expectedPageSize = "50";
    const std::string expectedOffset = "0";
    REQUIRE(queries.page.sql.find("abc") == std::string::npos);
    REQUIRE(queries.page.bindings.size() > 2);
    REQUIRE(queries.page.bindings.back() == expectedOffset);
    REQUIRE(queries.page.bindings[queries.page.bindings.size() - 2] == expectedPageSize);
}

TEST_CASE("sql query builder rejects unknown visible columns") {
    ssa::domain::SsaPageRequest request;
    request.visibleColumns = {"numero_ssa", "not_real"};

    REQUIRE_THROWS_AS(ssa::query::SqlQueryBuilder{}.build(request), std::invalid_argument);
}

TEST_CASE("sql query builder builds direct derivation lookup") {
    const auto query = ssa::query::SqlQueryBuilder{"custom_table"}.buildDirectDerivations(
        ssa::domain::SsaNumber{"202500002"});

    REQUIRE(
        query.sql ==
        R"(SELECT "numero_ssa", "situacao" FROM "custom_table" WHERE "derivada_de" = ? AND "numero_ssa" IS NOT NULL ORDER BY "numero_ssa")");
    REQUIRE(query.bindings == std::vector<std::string>{"202500002"});
}

TEST_CASE("sql query builder selects and orders derived count column as expression") {
    ssa::domain::SsaPageRequest request;
    request.visibleColumns = {"numero_ssa",
                              std::string{ssa::domain::ColumnCatalog::derivedCountColumnKey()}};
    request.sort.columnKey = std::string{ssa::domain::ColumnCatalog::derivedCountColumnKey()};
    request.sort.ascending = false;

    const auto queries = ssa::query::SqlQueryBuilder{}.build(request);

    REQUIRE(queries.page.sql.find("\"qtd_derivadas\"") != std::string::npos);
    REQUIRE(queries.page.sql.find("COUNT(*)") != std::string::npos);
    REQUIRE(queries.page.sql.find("LEFT JOIN") != std::string::npos);
    REQUIRE(queries.page.sql.find("GROUP BY TRIM(COALESCE(\"derivada_de\", ''))") !=
            std::string::npos);
    const auto orderBy = queries.page.sql.find(" ORDER BY ");
    REQUIRE(orderBy != std::string::npos);
    REQUIRE(queries.page.sql.find("COALESCE(\"derived_counts\".\"qtd_derivadas\", 0)", orderBy) !=
            std::string::npos);
}

TEST_CASE("sql query builder uses the indexed derived count summary when available") {
    ssa::domain::SsaPageRequest request;
    request.visibleColumns = {"numero_ssa", "qtd_derivadas"};

    const auto queries = ssa::query::SqlQueryBuilder{}.build(request, true);

    REQUIRE(queries.page.sql.find("LEFT JOIN \"ssa_table_derived_counts\"") != std::string::npos);
    REQUIRE(queries.page.sql.find("GROUP BY TRIM(COALESCE(\"derivada_de\", ''))") ==
            std::string::npos);
}

TEST_CASE("sql query builder compiles the executadas report in SQLite") {
    ssa::domain::SsaPageRequest request;
    request.advancedFilters.executionWeekStart = 202503;
    request.advancedFilters.executionWeekEnd = 202503;

    const auto query = ssa::query::SqlQueryBuilder{}.buildExecutadasReport(request, true);

    REQUIRE(query.sql.find("WITH event_rows AS") != std::string::npos);
    REQUIRE(query.sql.find("COUNT(DISTINCT \"ssa_number\")") != std::string::npos);
    REQUIRE(query.sql.find("AS \"group\"") != std::string::npos);
    REQUIRE(query.sql.find("AS \"week\"") != std::string::npos);
    REQUIRE(query.sql.find("AS \"person\"") != std::string::npos);
    REQUIRE(query.sql.find("IN ('STE', 'SES')") != std::string::npos);
    // Slice 5 (owner rule): was REQUIRE(find("semana_programada") != npos), the old week fallback.
    // The report counts an execution only by semana_executada; the programmed week is a plan.
    REQUIRE(query.sql.find("semana_executada") != std::string::npos);
    REQUIRE(query.sql.find("semana_programada") == std::string::npos);
    REQUIRE(query.sql.find("SELECT *") == std::string::npos);
    // collapseRegistrationCohorts collapses cohort bindings; only period bounds remain.
    REQUIRE(query.bindings == std::vector<std::string>{"202503", "202503"});
}

TEST_CASE("executadas report forwards the complete compiled SSA filter to analytics") {
    ssa::domain::SsaPageRequest request;
    request.searchText = "motor";
    request.quickSector = "SMM2";
    request.excludeScaSesSte = true;
    request.columnFilters["responsavel_execucao"] = "=Caio";
    request.advancedFilters.textFilters["descricao_ssa"] = "=Inspecao";
    request.advancedFilters.executionWeekStart = 202503;
    request.advancedFilters.executionWeekEnd = 202504;

    const auto query = ssa::query::SqlQueryBuilder{}.buildExecutadasReport(request, false);

    REQUIRE(query.sql.find("WITH event_rows AS") != std::string::npos);
    REQUIRE(query.sql.find("setor_executor") != std::string::npos);
    REQUIRE(query.sql.find("responsavel_execucao") != std::string::npos);
    REQUIRE(query.sql.find("descricao_ssa") != std::string::npos);
    const auto hasBinding = [&query](const std::string_view expected) {
        return std::ranges::any_of(query.bindings, [expected](const auto& binding) {
            return binding.find(expected) != std::string::npos;
        });
    };
    REQUIRE(hasBinding("MOTOR"));
    REQUIRE(hasBinding("SMM2"));
    REQUIRE(hasBinding("CAIO"));
    REQUIRE(hasBinding("INSPECAO"));
}

TEST_CASE("sql query builder rejects distinct values for derived count column") {
    ssa::domain::DistinctValuesRequest request;
    request.columnKey = std::string{ssa::domain::ColumnCatalog::derivedCountColumnKey()};

    REQUIRE_THROWS_AS(ssa::query::SqlQueryBuilder{}.buildDistinctValues(request),
                      std::invalid_argument);
}

TEST_CASE("sql query builder rejects unsafe table identifiers") {
    ssa::domain::SsaPageRequest request;

    REQUIRE_THROWS_AS(
        ssa::query::SqlQueryBuilder{R"(ssa"; DROP TABLE ssa_table; --)"}.build(request),
        std::invalid_argument);
}

TEST_CASE("sql query builder status-last sort uses a catalog-backed column") {
    REQUIRE(ssa::domain::ColumnCatalog::contains(ssa::domain::ColumnCatalog::statusColumnKey()));

    ssa::domain::SsaPageRequest request;
    request.sort.statusLast = true;

    const auto queries = ssa::query::SqlQueryBuilder{}.build(request);

    REQUIRE(queries.page.sql.find("\"situacao\"") != std::string::npos);
}

TEST_CASE("sql query builder uses SSA number descending as default order") {
    ssa::domain::SsaPageRequest request;

    const auto queries = ssa::query::SqlQueryBuilder{}.build(request);

    REQUIRE(queries.page.sql.find("\"numero_ssa\" DESC") != std::string::npos);
}

TEST_CASE("sql query builder uses binary equality for canonical SSA number filters") {
    ssa::domain::SsaPageRequest request;
    request.excludeScaSesSte = false;
    request.columnFilters = {{"numero_ssa", "=202500003"}};

    const auto queries = ssa::query::SqlQueryBuilder{}.build(request);

    const std::string binaryPredicate = R"("numero_ssa" = ?)";
    const std::string nocasePredicate = R"("numero_ssa" = ? COLLATE NOCASE)";
    REQUIRE(queries.page.sql.find(binaryPredicate) != std::string::npos);
    REQUIRE(queries.count.sql.find(binaryPredicate) != std::string::npos);
    REQUIRE(queries.page.sql.find(nocasePredicate) == std::string::npos);
    REQUIRE(queries.count.sql.find(nocasePredicate) == std::string::npos);
}

TEST_CASE("sql query builder keeps nocase equality for noncanonical text filters") {
    const auto requireNocase = [](const std::string& key, const std::string& value) {
        CAPTURE(key, value);
        ssa::domain::SsaPageRequest request;
        request.excludeScaSesSte = false;
        request.columnFilters = {{key, "=" + value}};

        const auto queries = ssa::query::SqlQueryBuilder{}.build(request);
        const std::string predicate = "\"" + key + "\" = ? COLLATE NOCASE";
        REQUIRE(queries.page.sql.find(predicate) != std::string::npos);
        REQUIRE(queries.count.sql.find(predicate) != std::string::npos);
    };

    requireNocase("situacao", "APV");
    requireNocase("numero_ssa", "20250003");
    requireNocase("numero_ssa", "20250000A");
}

TEST_CASE("sql query builder orders requested text columns in both directions") {
    ssa::domain::SsaPageRequest request;
    request.sort.columnKey = "situacao";
    request.sort.ascending = true;
    request.sort.statusLast = ssa::domain::shouldApplyStatusLastTieBreaker(request.sort.columnKey);

    auto queries = ssa::query::SqlQueryBuilder{}.build(request);
    REQUIRE(queries.page.sql.find("ORDER BY \"situacao\" ASC") != std::string::npos);

    request.sort.ascending = false;
    queries = ssa::query::SqlQueryBuilder{}.build(request);
    REQUIRE(queries.page.sql.find("ORDER BY \"situacao\" DESC") != std::string::npos);
}

TEST_CASE("sql query builder preserves status-last tie breaker before SSA sort") {
    ssa::domain::SsaPageRequest request;
    request.sort.columnKey = "numero_ssa";
    request.sort.ascending = true;
    request.sort.statusLast = true;

    const auto queries = ssa::query::SqlQueryBuilder{}.build(request);
    const auto statusCase = queries.page.sql.find("CASE WHEN UPPER(COALESCE(\"situacao\"");
    const auto ssaOrder = queries.page.sql.find("\"numero_ssa\" ASC");

    REQUIRE(statusCase != std::string::npos);
    REQUIRE(ssaOrder != std::string::npos);
    REQUIRE(statusCase < ssaOrder);
}

TEST_CASE("sql query builder compiles safe pattern dot wildcard through LIKE") {
    ssa::domain::SsaPageRequest request;
    request.searchText = "~foo.bar";

    const auto queries = ssa::query::SqlQueryBuilder{}.build(request);

    REQUIRE(ssa::domain::kSafePatternWildcard == ".");
    REQUIRE(queries.page.sql.find("LIKE ? COLLATE NOCASE ESCAPE") != std::string::npos);
    REQUIRE(queries.page.bindings.front().starts_with("FOO"));
    REQUIRE(queries.page.bindings.front().at(3) == '_');
    REQUIRE(queries.page.bindings.front().ends_with("BAR"));
}

TEST_CASE("sql query builder compiles advanced week and derivation filters") {
    ssa::domain::SsaPageRequest request;
    request.advancedFilters.weekColumnKey = "semana_programada";
    request.advancedFilters.year = 2025;
    request.advancedFilters.week = 2;
    request.advancedFilters.derivationMode = ssa::domain::DerivationFilterMode::DerivedOnly;
    request.advancedFilters.onlyReprogrammed = true;

    const auto queries = ssa::query::SqlQueryBuilder{}.build(request);

    REQUIRE(queries.page.sql.find("\"semana_programada\"") != std::string::npos);
    REQUIRE(queries.page.sql.find("\"derivada_de\"") != std::string::npos);
    REQUIRE(queries.page.sql.find("\"num_reprogramacoes\"") != std::string::npos);
    REQUIRE(queries.page.bindings[queries.page.bindings.size() - 3] == "202502");
}

TEST_CASE("sql query builder compiles parent derivation filters against its own table") {
    ssa::domain::SsaPageRequest request;
    request.excludeScaSesSte = false;
    request.advancedFilters.derivationMode = ssa::domain::DerivationFilterMode::HasDerived;

    const ssa::query::SqlQueryBuilder builder{"other_table"};
    const auto has = builder.build(request);
    REQUIRE(has.count.sql.find("IN (SELECT TRIM(COALESCE(\"derivada_de\", '')) FROM "
                               "\"other_table\"") != std::string::npos);
    REQUIRE(has.count.sql.find("HAVING") == std::string::npos);
    REQUIRE(has.count.bindings.empty());

    request.advancedFilters.derivationMode = ssa::domain::DerivationFilterMode::ClosedDerived;
    const auto closed = builder.build(request);
    REQUIRE(closed.count.sql.find("HAVING SUM(CASE WHEN COALESCE(\"situacao\", '') COLLATE "
                                  "NOCASE IN (?, ?, ?, ?)") != std::string::npos);
    REQUIRE(closed.count.bindings == std::vector<std::string>{"SCA", "SCC", "SES", "STE"});

    request.advancedFilters.issueWeekStart = 202501;
    request.advancedFilters.issueWeekEnd = 202520;
    const auto combined = builder.build(request);
    REQUIRE(combined.count.bindings ==
            std::vector<std::string>{"202501", "202520", "SCA", "SCC", "SES", "STE"});
    REQUIRE(combined.count.sql.find("\"semana_cadastro\"") < combined.count.sql.find("HAVING"));
}

TEST_CASE("sql query builder compiles advanced text and range filters") {
    ssa::domain::SsaPageRequest request;
    request.advancedFilters.textFilters = {{"situacao", "=APV"}, {"setor_executor", "=SMM"}};
    request.advancedFilters.issueYear = 2025;
    request.advancedFilters.executionYear = 2025;
    request.advancedFilters.reprogrammingValues = {1};
    request.advancedFilters.reprogrammingComparison =
        ssa::domain::NumericComparisonMode::GreaterOrEqual;
    request.advancedFilters.issueWeekStart = 202501;
    request.advancedFilters.issueWeekEnd = 202520;
    request.advancedFilters.executionWeekStart = 202503;
    request.advancedFilters.executionWeekEnd = 202530;

    const auto queries = ssa::query::SqlQueryBuilder{}.build(request);

    REQUIRE(queries.page.sql.find("\"situacao\"") != std::string::npos);
    REQUIRE(queries.page.sql.find("\"setor_executor\"") != std::string::npos);
    REQUIRE(queries.page.sql.find("\"semana_cadastro\"") != std::string::npos);
    REQUIRE(queries.page.sql.find("\"semana_executada\"") != std::string::npos);
    REQUIRE(queries.page.sql.find("\"num_reprogramacoes\"") != std::string::npos);
    REQUIRE(queries.page.sql.find(">= ?") != std::string::npos);
    REQUIRE(std::ranges::find(queries.page.bindings, "APV") != queries.page.bindings.end());
    REQUIRE(std::ranges::find(queries.page.bindings, "SMM") != queries.page.bindings.end());
    REQUIRE(std::ranges::find(queries.page.bindings, "202501") != queries.page.bindings.end());
    REQUIRE(std::ranges::find(queries.page.bindings, "202530") != queries.page.bindings.end());
    REQUIRE(queries.page.sql.find("APV") == std::string::npos);
    REQUIRE(queries.page.sql.find("SMM") == std::string::npos);
}

TEST_CASE("sql query builder rejects invalid advanced date filters") {
    ssa::domain::SsaPageRequest request;

    SECTION("generic year") {
        request.advancedFilters.year = 3000;
        REQUIRE_THROWS_AS(ssa::query::SqlQueryBuilder{}.build(request), std::invalid_argument);
    }

    SECTION("generic week") {
        request.advancedFilters.week = 54;
        REQUIRE_THROWS_AS(ssa::query::SqlQueryBuilder{}.build(request), std::invalid_argument);
    }

    SECTION("generic impossible ISO week") {
        request.advancedFilters.year = 2021;
        request.advancedFilters.week = 53;
        REQUIRE_THROWS_AS(ssa::query::SqlQueryBuilder{}.build(request), std::invalid_argument);
    }

    SECTION("issue year") {
        request.advancedFilters.issueYear = 1899;
        REQUIRE_THROWS_AS(ssa::query::SqlQueryBuilder{}.build(request), std::invalid_argument);
    }

    SECTION("issue year week") {
        request.advancedFilters.issueWeekStart = 20261;
        REQUIRE_THROWS_AS(ssa::query::SqlQueryBuilder{}.build(request), std::invalid_argument);
    }

    SECTION("execution year week") {
        request.advancedFilters.executionWeekEnd = 202654;
        REQUIRE_THROWS_AS(ssa::query::SqlQueryBuilder{}.build(request), std::invalid_argument);
    }
}

TEST_CASE("sql query builder compiles reprogramming multi-select as bound values") {
    ssa::domain::SsaPageRequest request;
    request.advancedFilters.reprogrammingValues = {1, 3, 5};
    request.advancedFilters.reprogrammingComparison = ssa::domain::NumericComparisonMode::Equals;

    const auto queries = ssa::query::SqlQueryBuilder{}.build(request);

    REQUIRE(queries.page.sql.find("\"num_reprogramacoes\"") != std::string::npos);
    REQUIRE(queries.page.sql.find(" IN (?, ?, ?)") != std::string::npos);
    REQUIRE(std::ranges::find(queries.page.bindings, "1") != queries.page.bindings.end());
    REQUIRE(std::ranges::find(queries.page.bindings, "3") != queries.page.bindings.end());
    REQUIRE(std::ranges::find(queries.page.bindings, "5") != queries.page.bindings.end());
}

TEST_CASE("sql query builder combines basic and advanced filters for the same column") {
    ssa::domain::SsaPageRequest request;
    request.columnFilters = {{"situacao", "=APL"}};
    request.advancedFilters.textFilters = {{"situacao", "!SPG"}};

    const auto queries = ssa::query::SqlQueryBuilder{}.build(request);

    REQUIRE(std::ranges::find(queries.page.bindings, "APL") != queries.page.bindings.end());
    REQUIRE(std::ranges::any_of(queries.page.bindings, [](const std::string& binding) {
        return binding.find("SPG") != std::string::npos;
    }));
}

TEST_CASE("sql query builder binds distinct values limit") {
    ssa::domain::DistinctValuesRequest request;
    request.columnKey = "situacao";
    request.limit = 37;

    const auto query = ssa::query::SqlQueryBuilder{}.buildDistinctValues(request);

    REQUIRE(query.sql.find("LIMIT ?") != std::string::npos);
    REQUIRE_FALSE(query.bindings.empty());
    REQUIRE(query.bindings.back() == "37");
}

TEST_CASE("sql query builder parses raw distinct column filters in the query layer") {
    ssa::domain::DistinctValuesRequest request;
    request.columnKey = "situacao";
    request.columnFilters = {{"setor_executor", "!^IEE"}};

    const auto query = ssa::query::SqlQueryBuilder{}.buildDistinctValues(request);

    REQUIRE(query.sql.find("NOT COALESCE((\"setor_executor\" LIKE ?") != std::string::npos);
    REQUIRE(std::ranges::find(query.bindings, "IEE%") != query.bindings.end());
}

TEST_CASE("sql query builder applies remaining advanced text filters to distinct values") {
    ssa::domain::DistinctValuesRequest request;
    request.columnKey = "situacao";
    request.columnFilters = {{"setor_executor", "=IEE1"}};
    request.filter.advanced.textFilters = {{"responsavel_execucao", "=MIA"}};

    const auto query = ssa::query::SqlQueryBuilder{}.buildDistinctValues(request);

    REQUIRE(query.sql.find("\"setor_executor\"") != std::string::npos);
    REQUIRE(query.sql.find("\"responsavel_execucao\"") != std::string::npos);
    REQUIRE(std::ranges::find(query.bindings, "IEE1") != query.bindings.end());
    REQUIRE(std::ranges::find(query.bindings, "MIA") != query.bindings.end());
}

TEST_CASE("sql query builder orders distinct values by display priority before limit") {
    ssa::domain::DistinctValuesRequest request;
    request.columnKey = "responsavel_execucao";
    request.limit = 25;

    const auto query = ssa::query::SqlQueryBuilder{}.buildDistinctValues(request);

    REQUIRE(query.sql.find("SELECT TRIM") != std::string::npos);
    REQUIRE(query.sql.find("GROUP BY TRIM") != std::string::npos);
    REQUIRE(query.sql.find("LIKE 'IEE3%'") != std::string::npos);
    REQUIRE(query.sql.find("SUBSTR(UPPER(TRIM(COALESCE(\"responsavel_execucao\", ''))), 5, 1)") !=
            std::string::npos);
    REQUIRE(
        query.sql.find("MIN(CASE WHEN UPPER(TRIM(COALESCE(\"setor_executor\", ''))) = 'IEE3'") !=
        std::string::npos);
    REQUIRE(query.sql.find("THEN 0") != std::string::npos);
    REQUIRE(query.sql.find("THEN 1") != std::string::npos);
    constexpr std::array<std::string_view, 8> expectedPriorityValues{
        "IEE3", "IEE1", "IEE2", "IEE4", "MEL1", "MEL2", "MEL3", "MEL4"};
    REQUIRE(ssa::domain::kOrderedPriorityValues == expectedPriorityValues);
    auto previousPosition = query.sql.find("LIKE 'IEE3%'");
    REQUIRE(previousPosition != std::string::npos);
    for (const auto value : expectedPriorityValues | std::views::drop(1)) {
        const auto position = query.sql.find("LIKE '" + std::string{value} + "%'");
        REQUIRE(position != std::string::npos);
        REQUIRE(position > previousPosition);
        previousPosition = position;
    }
    REQUIRE(query.sql.find("COLLATE NOCASE ASC") != std::string::npos);
    REQUIRE(query.bindings.back() == "25");
}

TEST_CASE("sql query builder orders numeric distinct values numerically") {
    ssa::domain::DistinctValuesRequest request;
    request.columnKey = "num_reprogramacoes";
    request.limit = 25;

    const auto query = ssa::query::SqlQueryBuilder{}.buildDistinctValues(request);

    REQUIRE(query.sql.find("GROUP BY TRIM") != std::string::npos);
    REQUIRE(query.sql.find("CAST(TRIM(COALESCE(\"num_reprogramacoes\", '')) AS INTEGER) ASC") !=
            std::string::npos);
    REQUIRE(query.bindings.back() == "25");
}

TEST_CASE("sql query builder measures the maximum trimmed column value length") {
    const auto query = ssa::query::SqlQueryBuilder{}.buildMaxValueLength("responsavel_execucao");

    REQUIRE(query.sql ==
            R"(SELECT MAX(LENGTH(TRIM(COALESCE("responsavel_execucao", '')))) FROM "ssa_table")");
    REQUIRE(query.bindings.empty());
    REQUIRE_THROWS_AS(ssa::query::SqlQueryBuilder{}.buildMaxValueLength("unknown_column"),
                      std::invalid_argument);
    REQUIRE_THROWS_AS(ssa::query::SqlQueryBuilder{}.buildMaxValueLength("qtd_derivadas"),
                      std::invalid_argument);
}

TEST_CASE("sql query builder rejects overflowing page offsets") {
    ssa::domain::SsaPageRequest request;
    request.pageSize = 500;
    request.pageIndex = std::numeric_limits<std::size_t>::max();

    REQUIRE_THROWS_AS(ssa::query::SqlQueryBuilder{}.build(request), std::overflow_error);
}

TEST_CASE("sql query builder omits pagination when page size is zero") {
    ssa::domain::SsaPageRequest request;
    request.pageSize = 0;

    const auto queries = ssa::query::SqlQueryBuilder{}.build(request);

    REQUIRE(queries.page.sql.find(" LIMIT ? OFFSET ?") == std::string::npos);
    REQUIRE(std::ranges::find(queries.page.bindings, "0") == queries.page.bindings.end());
}

TEST_CASE("sql query builder rejects oversized safe pattern filters") {
    ssa::domain::SsaPageRequest request;
    request.searchText = "~" + std::string(129, 'a');

    REQUIRE_THROWS_AS(ssa::query::SqlQueryBuilder{}.build(request), std::invalid_argument);
}

namespace {
    // Qt switches LC_CTYPE to UTF-8 (always on macOS); <cctype> then misreads UTF-8 bytes.
    class Utf8CtypeLocale final {
      public:
        Utf8CtypeLocale() : previous_(std::setlocale(LC_CTYPE, nullptr)) {
            for (const char* name : {"C.UTF-8", "en_US.UTF-8", ".UTF-8"}) {
                if (std::setlocale(LC_CTYPE, name) != nullptr) {
                    break;
                }
            }
        }
        Utf8CtypeLocale(const Utf8CtypeLocale&) = delete;
        Utf8CtypeLocale& operator=(const Utf8CtypeLocale&) = delete;
        ~Utf8CtypeLocale() {
            std::setlocale(LC_CTYPE, previous_.c_str());
        }

      private:
        std::string previous_;
    };
} // namespace

TEST_CASE("text helpers keep UTF-8 intact under a UTF-8 LC_CTYPE") {
    const Utf8CtypeLocale locale;

    // "inspecoes" with c-cedilla and o-tilde: o-tilde is C3 B5 and toupper(0xB5) is not ASCII.
    REQUIRE(ssa::query::uppercaseCopy("inspe\xC3\xA7\xC3\xB5"
                                      "es") == "INSPE\xC3\xA7\xC3\xB5"
                                               "ES");
    // A trailing no-break space is removed whole, never leaving a lone C2 byte.
    REQUIRE(ssa::domain::trimWhitespace("texto\xC2\xA0") == "texto");
    REQUIRE(ssa::domain::trimWhitespace(" \xC2\xA0 manuten\xC3\xA7\xC3\xA3o\t") ==
            "manuten\xC3\xA7\xC3\xA3o");
}
