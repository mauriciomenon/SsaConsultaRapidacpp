// SqlQueryBuilder: compiles browse requests into SQL with bindings - page, count, snapshot rows,
// record by number, direct derivations, distinct values and the Executadas report.
#pragma once

#include "domain/SsaTypes.h"
#include "query/SearchParser.h"
#include "query/SqlPredicateBuilder.h"

#include <string>
#include <string_view>
#include <vector>

namespace ssa::query {

    struct SqlQuery {
        std::string sql;
        std::vector<std::string> bindings;
    };

    struct SqlPageQueries {
        SqlQuery page;
        SqlQuery count;
    };

    struct SqlRecordQuery {
        SqlQuery record;
    };

    class SqlQueryBuilder final {
      public:
        explicit SqlQueryBuilder(std::string tableName = "ssa_table",
                                 bool searchIndexAvailable = false,
                                 std::string relationTableName = {});

        // Every matching row without paging; projection defaults to all stored columns.
        [[nodiscard]] SqlQuery buildSnapshotRows(const domain::SsaPageRequest& request,
                                                 std::string_view projection = "*") const;

        [[nodiscard]] SqlPageQueries build(const domain::SsaPageRequest& request) const;
        [[nodiscard]] SqlPageQueries build(const domain::SsaPageRequest& request,
                                           bool useDerivedCountSummary) const;
        [[nodiscard]] SqlQuery buildRows(const domain::SsaPageRequest& request) const;
        [[nodiscard]] SqlQuery buildRows(const domain::SsaPageRequest& request,
                                         bool useDerivedCountSummary) const;
        [[nodiscard]] SqlQuery buildCount(const domain::SsaPageRequest& request) const;
        [[nodiscard]] SqlQuery buildExecutadasReport(const domain::SsaPageRequest& request,
                                                     bool byDivision) const;
        [[nodiscard]] SqlRecordQuery buildRecordBySsaNumber(const domain::SsaNumber& number) const;
        [[nodiscard]] SqlQuery buildDirectDerivations(const domain::SsaNumber& number) const;
        [[nodiscard]] SqlQuery
        buildDistinctValues(const domain::DistinctValuesRequest& request) const;
        [[nodiscard]] SqlQuery buildMaxValueLength(std::string_view columnKey) const;
        [[nodiscard]] std::string tableName() const;
        [[nodiscard]] const std::string& rawTableName() const noexcept;
        [[nodiscard]] std::string derivedCountSummaryTableName() const;

      private:
        SearchParser parser_;
        std::string tableName_;
        SqlPredicateBuilder predicateBuilder_;
    };

} // namespace ssa::query
