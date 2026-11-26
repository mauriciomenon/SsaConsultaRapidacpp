// Implementation of SqlPredicateBuilder: joins the text and advanced filter compilers and adds the
// search index condition when the index is available.
#include "query/SqlPredicateBuilder.h"

#include "query/AdvancedFilterSqlCompiler.h"
#include "query/SqlQueryText.h"
#include "query/TextFilterSqlCompiler.h"

#include <algorithm>
#include <sstream>
#include <utility>

namespace ssa::query {

    SqlPredicateBuilder::SqlPredicateBuilder(std::string tableName, const bool searchIndexAvailable,
                                             std::string relationTableName)
        : tableName_(std::move(tableName)),
          relationTableName_(relationTableName.empty() ? tableName_ : std::move(relationTableName)),
          searchIndexAvailable_(searchIndexAvailable) {}

    SqlWhereClause SqlPredicateBuilder::build(const SearchExpression& expression,
                                              const domain::SsaFilterExpression& filter) const {
        SqlWhereClause clause;
        std::ostringstream where;
        bool hasCondition = false;
        const TextFilterSqlCompiler textFilters;
        const AdvancedFilterSqlCompiler advancedFilters{relationTableName_};

        if (searchIndexAvailable_) {
            for (const auto& term : expression.requiredTerms) {
                if (term.negated || term.mode != domain::MatchMode::Contains ||
                    term.text.size() < 3 || !std::ranges::all_of(term.text, [](unsigned char ch) {
                        return ch > 0 && ch < 0x80;
                    })) {
                    continue;
                }
                std::string phrase = "\"";
                for (const char ch : term.text) {
                    phrase += ch;
                    if (ch == '"') {
                        phrase += '"';
                    }
                }
                phrase += '"';
                appendSqlAndSeparator(where, hasCondition);
                where << quoteTableIdentifier(tableName_) << ".\"id\" IN "
                      << "(SELECT rowid FROM search.ssa_fts WHERE ssa_fts MATCH ?)";
                clause.bindings.push_back(std::move(phrase));
                hasCondition = true;
            }
        }
        textFilters.appendGeneralSearch(where, clause.bindings, expression, hasCondition);
        textFilters.appendColumnSearch(where, clause.bindings, filter, hasCondition);
        textFilters.appendQuickSector(where, clause.bindings, filter, hasCondition);
        textFilters.appendStatusFilters(where, clause.bindings, filter, hasCondition);
        advancedFilters.appendAdvancedFilters(where, clause.bindings, filter.advanced,
                                              hasCondition);

        clause.sql = where.str();
        return clause;
    }

} // namespace ssa::query
