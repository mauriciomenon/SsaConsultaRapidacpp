#include "query/SearchParser.h"

#include <catch2/catch_test_macros.hpp>

TEST_CASE("search parser supports modes and negation") {
    const auto expression = ssa::query::SearchParser{}.parse("!^adm,=STE,foo$,~a.*b");

    REQUIRE(expression.requiredTerms.size() == 4);
    REQUIRE(expression.requiredTerms[0].negated);
    REQUIRE(expression.requiredTerms[0].mode == ssa::domain::MatchMode::StartsWith);
    REQUIRE(expression.requiredTerms[1].mode == ssa::domain::MatchMode::Equals);
    REQUIRE(expression.requiredTerms[2].mode == ssa::domain::MatchMode::EndsWith);
    REQUIRE(expression.requiredTerms[3].mode == ssa::domain::MatchMode::SafePattern);
}

TEST_CASE("search parser negates with leading hyphen like the Python GUI") {
    // Python _parse_search_chunk: a leading '!' or '-' negates when more text follows.
    const auto expression = ssa::query::SearchParser{}.parse("-valor,-=STE,-,!-x");

    REQUIRE(expression.requiredTerms.size() == 4);
    REQUIRE(expression.requiredTerms[0].text == "valor");
    REQUIRE(expression.requiredTerms[0].negated);
    REQUIRE(expression.requiredTerms[0].mode == ssa::domain::MatchMode::Contains);
    REQUIRE(expression.requiredTerms[1].text == "STE");
    REQUIRE(expression.requiredTerms[1].negated);
    REQUIRE(expression.requiredTerms[1].mode == ssa::domain::MatchMode::Equals);
    REQUIRE(expression.requiredTerms[2].text == "-");
    REQUIRE_FALSE(expression.requiredTerms[2].negated);
    REQUIRE(expression.requiredTerms[3].text == "-x");
    REQUIRE(expression.requiredTerms[3].negated);
}

TEST_CASE("search parser keeps an escaped comma inside one term") {
    // Scan 2026-11-11: "\," is a comma inside a value and "\\" a backslash.
    const auto expression =
        ssa::query::SearchParser{}.parse(R"(=LEIVA CASCO\, SEVERIANO,!=A\, B,C:\\x\,y,C:\temp)");

    REQUIRE(expression.requiredTerms.size() == 4);
    CHECK(expression.requiredTerms[0].text == "LEIVA CASCO, SEVERIANO");
    CHECK(expression.requiredTerms[0].mode == ssa::domain::MatchMode::Equals);
    CHECK_FALSE(expression.requiredTerms[0].negated);
    CHECK(expression.requiredTerms[1].text == "A, B");
    CHECK(expression.requiredTerms[1].negated);
    CHECK(expression.requiredTerms[2].text == R"(C:\x,y)");
    CHECK(expression.requiredTerms[3].text == R"(C:\temp)");
}
