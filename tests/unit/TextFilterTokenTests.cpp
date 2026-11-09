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
