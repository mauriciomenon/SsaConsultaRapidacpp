// SQL text helpers of the query layer: validated quoting of column and table identifiers,
// uppercase copy, the status-last sort expression and the AND separator.
#pragma once

#include <iosfwd>
#include <span>
#include <string>
#include <string_view>

namespace ssa::query {

    [[nodiscard]] std::string quoteColumnIdentifier(const std::string& key);
    [[nodiscard]] std::string quoteTableIdentifier(const std::string& name);
    [[nodiscard]] std::string uppercaseCopy(std::string_view value);
    // Text literals for an SQL IN list: 'A', 'B' (a quote inside a value is doubled).
    [[nodiscard]] std::string quotedSqlList(std::span<const std::string_view> values);
    // The domain's closed status codes as an SQL list: 'SCA', 'SCC', 'SES', 'STE'.
    [[nodiscard]] std::string closedStatusSqlList();
    // The value of a column as SQL: the quoted column, or the expression of a column read from
    // the row and never stored (domain::kPendingActionColumnKey, P195). The derived count needs
    // its join and stays with SqlQueryBuilder.
    [[nodiscard]] std::string columnValueExpression(const std::string& key);
    [[nodiscard]] std::string statusLastSortExpression();
    void appendSqlAndSeparator(std::ostringstream& stream, bool hasCondition);

} // namespace ssa::query
