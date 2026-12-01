// Implementation of the SQL text helpers; an identifier is checked before it is quoted.
#include "query/SqlQueryText.h"

#include "domain/AsciiText.h"

#include "domain/ColumnCatalog.h"

#include <algorithm>
#include <ranges>
#include <sstream>
#include <stdexcept>

namespace ssa::query {

    std::string quoteColumnIdentifier(const std::string& key) {
        if (!ssa::domain::ColumnCatalog::contains(key) &&
            !ssa::domain::ColumnCatalog::isFieldRanksColumn(key)) {
            throw std::invalid_argument("unknown column: " + key);
        }
        return "\"" + key + "\"";
    }

    std::string quoteTableIdentifier(const std::string& name) {
        const auto valid = !name.empty() && std::ranges::all_of(name, [](const char ch) {
            return domain::ascii::isAlnum(ch) || ch == '_';
        });
        if (!valid) {
            throw std::invalid_argument("invalid SQL table identifier: " + name);
        }
        return "\"" + name + "\"";
    }

    std::string uppercaseCopy(const std::string_view value) {
        std::string upper;
        upper.resize(value.size());
        std::ranges::transform(value, upper.begin(), domain::ascii::toUpper);
        return upper;
    }

    std::string closedStatusSqlList() {
        std::string closedCodes;
        for (const auto code : domain::ColumnCatalog::closedStatusCodes()) {
            closedCodes += (closedCodes.empty() ? "'" : ", '") + std::string{code} + "'";
        }
        return closedCodes;
    }

    std::string statusLastSortExpression() {
        const auto statusColumn =
            quoteColumnIdentifier(std::string{domain::ColumnCatalog::statusColumnKey()});
        // Closed SSAs go last, as in the Python GUI; the text must match the index in schema.sql.
        return "CASE WHEN UPPER(COALESCE(" + statusColumn + ", '')) NOT IN (" +
               closedStatusSqlList() + ") THEN 0 ELSE 1 END";
    }

    void appendSqlAndSeparator(std::ostringstream& stream, const bool hasCondition) {
        stream << (hasCondition ? " AND " : "");
    }

} // namespace ssa::query
