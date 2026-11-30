// Implementation of SearchParser: splits the search text and parses each non-empty term.
#include "query/SearchParser.h"

#include "domain/TextFilterToken.h"

#include <utility>

namespace ssa::query {

    SearchExpression SearchParser::parse(const std::string_view input) const {
        SearchExpression expression;
        expression.requiredTerms = parseTerms(input);
        return expression;
    }

    std::vector<domain::FilterTerm> SearchParser::parseTerms(const std::string_view input) const {
        std::vector<domain::FilterTerm> terms;
        for (const auto part : domain::splitTextFilterList(input)) {
            auto term = domain::parseSearchTerm(part);
            if (!term.text.empty()) {
                terms.push_back(std::move(term));
            }
        }
        return terms;
    }

} // namespace ssa::query
