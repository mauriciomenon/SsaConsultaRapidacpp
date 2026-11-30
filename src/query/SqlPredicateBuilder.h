// SqlPredicateBuilder: builds the WHERE clause and bindings of a request from the parsed search
// and the filter expression. Query layer, no database access.
#pragma once

#include "domain/SsaTypes.h"
#include "query/SearchParser.h"

#include <string>
#include <vector>

namespace ssa::query {

    struct SqlWhereClause {
        std::string sql;
        std::vector<std::string> bindings;
    };

    class SqlPredicateBuilder final {
      public:
        explicit SqlPredicateBuilder(std::string tableName, bool searchIndexAvailable = false,
                                     std::string relationTableName = {});

        [[nodiscard]] SqlWhereClause build(const SearchExpression& expression,
                                           const domain::SsaFilterExpression& filter) const;

      private:
        std::string tableName_;
        std::string relationTableName_;
        bool searchIndexAvailable_;
    };

} // namespace ssa::query
