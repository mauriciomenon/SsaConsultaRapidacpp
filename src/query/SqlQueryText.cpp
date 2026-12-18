// Implementation of the SQL text helpers; an identifier is checked before it is quoted.
#include "query/SqlQueryText.h"

#include "domain/AsciiText.h"

#include "domain/ActivityAnalyticsTypes.h"
#include "domain/ColumnCatalog.h"
#include "domain/PendingAction.h"

#include <algorithm>
#include <array>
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

    // One ASCII rule for the whole program (PR #19 review, cubic): domain::ascii::uppercase.
    std::string uppercaseCopy(const std::string_view value) {
        return domain::ascii::uppercase(std::string{value});
    }

    std::string quotedSqlList(const std::span<const std::string_view> values) {
        std::string list;
        for (const auto value : values) {
            std::string literal;
            for (const char ch : value) {
                literal += ch == '\'' ? std::string{"''"} : std::string{ch};
            }
            list += (list.empty() ? "'" : ", '") + literal + "'";
        }
        return list;
    }

    std::string closedStatusSqlList() {
        return quotedSqlList(domain::ColumnCatalog::closedStatusCodes());
    }

    namespace {

        std::string filledSql(const std::string_view key) {
            return "TRIM(COALESCE(" + quoteColumnIdentifier(std::string{key}) + ", '')) <> ''";
        }

        // domain::classifyDeadline (contract 9.7) with no warning window, measured to today in
        // local time (the plant's time, as the Execucao card measures it): the offset is whole
        // days of data_limite minus today, cut toward zero as SqliteStageIndicatorPort cuts it.
        std::string overdueDeadlineSql() {
            const auto state =
                "UPPER(TRIM(COALESCE(" + quoteColumnIdentifier("status_execucao_prazo") + ", '')))";
            const auto limit = quoteColumnIdentifier("data_limite");
            return "(" + state + " IN (" + quotedSqlList(domain::kOverdueDeadlineStates) +
                   ") OR (" + state + " NOT IN (" +
                   quotedSqlList(domain::kNotApplicableDeadlineStates) +
                   ") AND CAST(julianday(NULLIF(TRIM(COALESCE(" + limit +
                   ", '')), '')) - julianday(date('now', 'localtime')) AS INTEGER) < 0))";
        }

        std::string pendingActionExpression() {
            const auto state =
                "UPPER(TRIM(COALESCE(" + quoteColumnIdentifier("situacao") + ", '')))";
            const auto deviationMarked = filledSql(domain::kDeviationMarkColumnKey);
            std::string sql = "CASE";
            for (const auto& category : domain::kPendingActionCategories) {
                sql += " WHEN " + state + " IN (" + quotedSqlList(category.codes) + ")";
                switch (category.rule) {
                case domain::PendingActionRule::Codes:
                    break;
                case domain::PendingActionRule::DeviationMarked:
                    sql += " AND " + deviationMarked;
                    break;
                case domain::PendingActionRule::PartialOnly:
                    sql += " AND NOT " + deviationMarked + " AND " +
                           filledSql(domain::kPartialMarkColumnKey);
                    break;
                case domain::PendingActionRule::Overdue:
                    sql += " AND " + overdueDeadlineSql();
                    break;
                }
                sql += " THEN " + quotedSqlList(std::array{category.label});
            }
            return sql + " END";
        }

    } // namespace

    std::string columnValueExpression(const std::string& key) {
        if (key == domain::kPendingActionColumnKey) {
            static const std::string expression = "(" + pendingActionExpression() + ")";
            return expression;
        }
        return quoteColumnIdentifier(key);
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
