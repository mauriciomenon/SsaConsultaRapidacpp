// SQL text helpers of the query layer: validated quoting of column and table identifiers,
// uppercase copy, the status-last sort expression and the AND separator.
#pragma once

#include <iosfwd>
#include <string>
#include <string_view>

namespace ssa::query {

    [[nodiscard]] std::string quoteColumnIdentifier(const std::string& key);
    [[nodiscard]] std::string quoteTableIdentifier(const std::string& name);
    [[nodiscard]] std::string uppercaseCopy(std::string_view value);
    // The domain's closed status codes as an SQL list: 'SCA', 'SCC', 'SES', 'STE'.
    [[nodiscard]] std::string closedStatusSqlList();
    [[nodiscard]] std::string statusLastSortExpression();
    void appendSqlAndSeparator(std::ostringstream& stream, bool hasCondition);

} // namespace ssa::query
