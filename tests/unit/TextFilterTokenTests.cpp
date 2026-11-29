// Catch2 tests of text filter tokens: trim, prefixes, dedupe and comma round trip.
#include "domain/TextFilterToken.h"

#include <catch2/catch_test_macros.hpp>

TEST_CASE("text filter tokens are trimmed prefixed and deduplicated") {
    auto tokens = ssa::domain::parseTextFilterTokens(" =ASE, !ADI,=ASE,  ,");

    REQUIRE(tokens.ordered.size() == 2);
    CHECK(tokens.ordered[0].filterOperator == ssa::domain::TextFilterOperator::Equals);
    CHECK(tokens.ordered[0].value == "ASE");
    CHECK(tokens.ordered[1].filterOperator == ssa::domain::TextFilterOperator::Different);
    CHECK(tokens.ordered[1].value == "ADI");
    CHECK(ssa::domain::joinTextFilterTokens(tokens) == "=ASE,!=ADI");
    CHECK(tokens.indexByValue.contains("ASE"));
    CHECK(tokens.indexByValue.contains("ADI"));
}

TEST_CASE("text filter tokens accept legacy and canonical different prefixes") {
    const auto legacy = ssa::domain::parseTextFilterTokens("!ADM");
    const auto canonical = ssa::domain::parseTextFilterTokens("!=ADM");

    REQUIRE(legacy.ordered.size() == 1);
    REQUIRE(canonical.ordered.size() == 1);
    CHECK(legacy.ordered[0].filterOperator == ssa::domain::TextFilterOperator::Different);
    CHECK(canonical.ordered[0].filterOperator == ssa::domain::TextFilterOperator::Different);
    CHECK(legacy.ordered[0].value == "ADM");
    CHECK(canonical.ordered[0].value == "ADM");
    CHECK(ssa::domain::joinTextFilterTokens(legacy) == "!=ADM");
    CHECK(ssa::domain::joinTextFilterTokens(canonical) == "!=ADM");
}

TEST_CASE("a picked value with a comma stays one value through serialize and parse") {
    // Scan 2026-11-11: real solicitantes and anomalias hold commas ("LEIVA CASCO, SEVERIANO").
    using ssa::domain::TextFilterOperator;
    const auto picked = ssa::domain::makeTextFilterTokenSet(
        {"LEIVA CASCO, SEVERIANO", R"(C:\temp)"}, TextFilterOperator::Equals);
    const auto expression = ssa::domain::joinTextFilterTokens(picked);
    CHECK(expression == R"(=LEIVA CASCO\, SEVERIANO,=C:\\temp)");

    const auto parsed = ssa::domain::parseTextFilterTokens(expression);
    REQUIRE(parsed.ordered.size() == 2);
    CHECK(parsed.ordered[0].value == "LEIVA CASCO, SEVERIANO");
    CHECK(parsed.ordered[1].value == R"(C:\temp)");
    CHECK(ssa::domain::sameTextFilterTokens(picked, parsed));

    const auto excluded = ssa::domain::parseTextFilterTokens(ssa::domain::makeTextFilterToken(
        "79 - RISCO IMINENTE, PARADA", TextFilterOperator::Different));
    REQUIRE(excluded.ordered.size() == 1);
    CHECK(excluded.ordered[0].filterOperator == TextFilterOperator::Different);
    CHECK(excluded.ordered[0].value == "79 - RISCO IMINENTE, PARADA");

    // A typed backslash that escapes nothing stays literal.
    const auto typed = ssa::domain::parseTextFilterTokens(R"(=C:\temp)");
    REQUIRE(typed.ordered.size() == 1);
    CHECK(typed.ordered[0].value == R"(C:\temp)");
}
