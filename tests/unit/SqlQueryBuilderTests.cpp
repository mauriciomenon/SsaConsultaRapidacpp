// Catch2 tests of the SQL query builder: bound parameters, column and filter checks, UTF-8 text.
#include "query/SqlQueryBuilder.h"

#include "domain/WhitespaceTrim.h"
#include "query/SqlQueryText.h"

#include <catch2/catch_test_macros.hpp>

#include <clocale>
#include <limits>
#include <stdexcept>
#include <string>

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

TEST_CASE("sql query builder rejects overflowing page offsets") {
    ssa::domain::SsaPageRequest request;
    request.pageSize = 500;
    request.pageIndex = std::numeric_limits<std::size_t>::max();

    REQUIRE_THROWS_AS(ssa::query::SqlQueryBuilder{}.build(request), std::overflow_error);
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
