// Implementation of SqlQueryBuilder: the SQL text of each query (projection, order, paging).
#include "query/SqlQueryBuilder.h"

#include "domain/ActivityAnalyticsTypes.h"
#include "domain/ColumnCatalog.h"
#include "domain/ColumnValuePriorityPolicy.h"
#include "domain/PendingAction.h"
#include "query/ActivityAnalyticsSqlBuilder.h"
#include "query/SqlQueryText.h"

#include <algorithm>
#include <array>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace ssa::query {

    namespace {

        std::vector<std::string> selectColumns(const ssa::domain::SsaPageRequest& request) {
            if (!request.visibleColumns.empty()) {
                return ssa::domain::ColumnCatalog::visibleKeysOrDefault(request.visibleColumns);
            }
            return ssa::domain::ColumnCatalog::visibleKeysOrDefault({});
        }

        std::string qualifiedColumnIdentifier(const std::string& qualifier,
                                              const std::string& columnKey) {
            return quoteTableIdentifier(qualifier) + "." + quoteColumnIdentifier(columnKey);
        }

        constexpr std::string_view kDerivedCountsAlias = "derived_counts";
        constexpr std::string_view kDerivedCountsParentColumn = "parent_ssa";

        bool usesDerivedCountColumn(const std::vector<std::string>& columns,
                                    const domain::SsaPageRequest& request) {
            return std::ranges::any_of(columns, domain::ColumnCatalog::isDerivedCountColumn) ||
                   domain::ColumnCatalog::isDerivedCountColumn(request.sort.columnKey);
        }

        std::string derivedCountProjection() {
            return "COALESCE(" +
                   qualifiedColumnIdentifier(
                       std::string{kDerivedCountsAlias},
                       std::string{domain::ColumnCatalog::derivedCountColumnKey()}) +
                   ", 0)";
        }

        std::string derivedCountJoinSql(const std::string& tableName,
                                        const bool useDerivedCountSummary) {
            const auto table = quoteTableIdentifier(tableName);
            const auto derivationColumn =
                quoteColumnIdentifier(std::string{domain::ColumnCatalog::derivationColumnKey()});
            const auto parentNumber =
                table + "." + quoteColumnIdentifier(std::string{domain::kSsaNumberColumnKey});
            const auto normalizedDerivation = "TRIM(COALESCE(" + derivationColumn + ", ''))";
            const auto parentAliasColumn =
                std::string{"\""} + std::string{kDerivedCountsParentColumn} + "\"";
            if (useDerivedCountSummary) {
                return " LEFT JOIN " + quoteTableIdentifier(tableName + "_derived_counts") +
                       " AS " + quoteTableIdentifier(std::string{kDerivedCountsAlias}) + " ON " +
                       quoteTableIdentifier(std::string{kDerivedCountsAlias}) + "." +
                       parentAliasColumn + " = TRIM(COALESCE(" + parentNumber + ", ''))";
            }
            return " LEFT JOIN (SELECT " + normalizedDerivation + " AS " + parentAliasColumn +
                   ", COUNT(*) AS " +
                   quoteColumnIdentifier(
                       std::string{domain::ColumnCatalog::derivedCountColumnKey()}) +
                   " FROM " + table + " WHERE " + normalizedDerivation + " <> '' GROUP BY " +
                   normalizedDerivation + ") AS " +
                   quoteTableIdentifier(std::string{kDerivedCountsAlias}) + " ON " +
                   quoteTableIdentifier(std::string{kDerivedCountsAlias}) + "." +
                   parentAliasColumn + " = TRIM(COALESCE(" + parentNumber + ", ''))";
        }

        std::string selectExpressionForColumn(const std::string& columnKey) {
            if (domain::ColumnCatalog::isDerivedCountColumn(columnKey)) {
                return derivedCountProjection() + " AS " + quoteColumnIdentifier(columnKey);
            }
            if (domain::ColumnCatalog::isComputedColumn(columnKey)) {
                return columnValueExpression(columnKey) + " AS " + quoteColumnIdentifier(columnKey);
            }
            return quoteColumnIdentifier(columnKey);
        }

        void appendColumnFilters(ssa::domain::SsaFilterExpression& filter,
                                 const std::map<std::string, std::string>& filters,
                                 SearchParser& parser) {
            for (const auto& [key, value] : filters) {
                filter.columnTerms[key] = parser.parseTerms(value);
            }
        }

        void appendAdvancedTextFilters(ssa::domain::SsaFilterExpression& filter,
                                       const std::map<std::string, std::string>& filters,
                                       SearchParser& parser) {
            for (const auto& [key, value] : filters) {
                auto terms = parser.parseTerms(value);
                auto& columnTerms = filter.columnTerms[key];
                columnTerms.insert(columnTerms.end(), terms.begin(), terms.end());
            }
        }

        ssa::domain::SsaFilterExpression
        filterFromRequest(const ssa::domain::SsaPageRequest& request,
                          const SearchExpression& expression) {
            ssa::domain::SsaFilterExpression filter;
            filter.generalTerms = expression.requiredTerms;
            SearchParser parser;
            appendColumnFilters(filter, request.columnFilters, parser);
            appendAdvancedTextFilters(filter, request.advancedFilters.textFilters, parser);
            if (!request.quickSector.empty()) {
                filter.quickSector = request.quickSector;
            }
            filter.excludeScaSesSte = request.excludeScaSesSte;
            filter.advanced = request.advancedFilters;
            return filter;
        }

        SqlWhereClause whereClauseFromRequest(const domain::SsaPageRequest& request,
                                              const SearchParser& parser,
                                              const SqlPredicateBuilder& predicateBuilder) {
            const auto expression = parser.parse(request.searchText);
            return predicateBuilder.build(expression, filterFromRequest(request, expression));
        }

        std::string distinctValuesWhereSql(const std::string& projection,
                                           const SqlWhereClause& where) {
            std::ostringstream sql;
            sql << projection << " <> ''";
            if (!where.sql.empty()) {
                sql << " AND " << where.sql;
            }
            return sql.str();
        }

        std::string singleQuotedSqlLiteral(const std::string& value) {
            std::string literal{"'"};
            for (const char ch : value) {
                if (ch == '\'') {
                    literal += "''";
                } else {
                    literal.push_back(ch);
                }
            }
            literal.push_back('\'');
            return literal;
        }

        std::string asciiCodeSegmentCondition(const std::string& expression,
                                              const std::string_view code) {
            const auto codeLiteral = singleQuotedSqlLiteral(std::string{code});
            const auto nextChar =
                "SUBSTR(UPPER(" + expression + "), " + std::to_string(code.size() + 1) + ", 1)";
            return "UPPER(" + expression + ") = " + codeLiteral + " OR (UPPER(" + expression +
                   ") LIKE " + singleQuotedSqlLiteral(std::string{code} + "%") + " AND NOT (" +
                   nextChar + " BETWEEN 'A' AND 'Z') AND NOT (" + nextChar +
                   " BETWEEN '0' AND '9'))";
        }

        bool isNumericDistinctColumn(const std::string_view columnKey) {
            const auto* column = domain::ColumnCatalog::find(columnKey);
            return column != nullptr && (column->type == domain::ColumnType::Integer ||
                                         domain::ColumnCatalog::isNumericTextColumn(columnKey));
        }

        std::string priorityCaseSql(const std::string& expression) {
            std::ostringstream sql;
            sql << "CASE";
            for (std::size_t index = 0; index < domain::kOrderedPriorityValues.size(); ++index) {
                sql << " WHEN "
                    << asciiCodeSegmentCondition(expression, domain::kOrderedPriorityValues[index])
                    << " THEN " << index;
            }
            sql << " ELSE 100 END";
            return sql.str();
        }

        // The grid and the value lists sort by it; a text that is no duration has no minutes.
        std::string durationMinutesSql(const std::string& expression) {
            return "ssa_duration_minutes(" + expression + ")";
        }

        std::string distinctValuesOrderSql(const std::string& column,
                                           const std::string_view columnKey,
                                           const bool numericColumn) {
            std::ostringstream sql;
            if (domain::ColumnCatalog::isDurationTextColumn(columnKey)) {
                sql << " ORDER BY " << durationMinutesSql(column) << " ASC NULLS LAST";
            } else if (numericColumn) {
                // REAL: the hours kept as text have a decimal point ("0.75").
                sql << " ORDER BY CAST(" << column << " AS REAL) ASC";
            } else if (domain::usesPriorityValueOrder(columnKey)) {
                const auto executor =
                    "TRIM(COALESCE(" +
                    quoteColumnIdentifier(std::string{domain::ColumnCatalog::executorColumnKey()}) +
                    ", ''))";
                const auto issuer =
                    "TRIM(COALESCE(" + quoteColumnIdentifier("setor_emissor") + ", ''))";
                sql << " ORDER BY " << priorityCaseSql(column) << " ASC, MIN("
                    << priorityCaseSql(executor) << ") ASC, MIN(" << priorityCaseSql(issuer)
                    << ") ASC";
            } else {
                sql << " ORDER BY " << column << " COLLATE NOCASE ASC, " << column << " ASC";
                return sql.str();
            }
            sql << ", " << column << " COLLATE NOCASE ASC, " << column << " ASC";
            return sql.str();
        }

        std::string orderByExpression(const std::string& sortKey) {
            if (domain::ColumnCatalog::isDerivedCountColumn(sortKey)) {
                return derivedCountProjection();
            }
            const auto column = columnValueExpression(sortKey);
            if (domain::ColumnCatalog::isDurationTextColumn(sortKey)) {
                return durationMinutesSql(column);
            }
            return domain::ColumnCatalog::isNumericTextColumn(sortKey)
                       ? "CAST(" + column + " AS REAL)"
                       : column;
        }

        std::string orderByClause(const domain::SsaPageRequest& request) {
            std::ostringstream order;
            if (request.sort.statusLast) {
                order << statusLastSortExpression() << " ASC, ";
            }
            const auto& sortKey = request.sort.columnKey.empty()
                                      ? std::string{domain::kSsaNumberColumnKey}
                                      : request.sort.columnKey;
            const bool sortAscending =
                request.sort.columnKey.empty() ? false : request.sort.ascending;
            if (!domain::ColumnCatalog::contains(sortKey)) {
                throw std::invalid_argument("unknown sort column: " + sortKey);
            }
            const std::string_view direction = sortAscending ? " ASC" : " DESC";
            const auto ssaNumber = quoteColumnIdentifier(std::string{domain::kSsaNumberColumnKey});
            if (sortKey == domain::kSsaNumberColumnKey) {
                order << ssaNumber << direction;
                return order.str();
            }
            // Owner 2026-12-17 ("ordenar por reprogramacoes nao listou corretamente"): empty
            // values (the import stores them as NULL) go last both ways; ascending showed 7026
            // empty rows first. The SSA number orders equal values, so a page never repeats or
            // skips a row. NULLS LAST keeps the column index usable (an IS NULL term before the
            // column took a page from 1 ms to 280 ms on 105k rows).
            order << orderByExpression(sortKey) << direction << " NULLS LAST, " << ssaNumber
                  << direction;
            return order.str();
        }

        SqlQuery limitedToPage(SqlQuery query, const domain::SsaPageRequest& request) {
            if (request.pageSize == 0) {
                return query;
            }
            if (request.pageIndex > (std::numeric_limits<std::size_t>::max() / request.pageSize)) {
                throw std::overflow_error("page offset exceeds supported range");
            }
            query.sql += " LIMIT ? OFFSET ?";
            query.bindings.push_back(std::to_string(request.pageSize));
            query.bindings.push_back(std::to_string(request.pageIndex * request.pageSize));
            return query;
        }

        // The rows of a page with every column of the table and the computed ones: the details
        // panel shows the whole record of the selected row, whatever the table shows (owner
        // 2026-12-28). The rows are chosen first and read whole after it, so a sort never carries
        // the long texts (38,017 rows by "solicitante", 500 rows at 30,000: 75 ms, 1,146 ms in one
        // step).
        SqlQuery wholePageQuery(const domain::SsaPageRequest& request, const std::string& tableName,
                                const SqlWhereClause& where, const bool useDerivedCountSummary) {
            selectColumns(request); // refuses an unknown column
            const auto table = quoteTableIdentifier(tableName);
            const auto derivedCounts = derivedCountJoinSql(tableName, useDerivedCountSummary);
            const auto order = " ORDER BY " + orderByClause(request);
            const auto rowId = table + ".rowid";
            auto page = limitedToPage(
                {"SELECT " + rowId + " FROM " + table +
                     (domain::ColumnCatalog::isDerivedCountColumn(request.sort.columnKey)
                          ? derivedCounts
                          : std::string{}) +
                     (where.sql.empty() ? "" : " WHERE " + where.sql) + order,
                 where.bindings},
                request);
            page.sql = "SELECT " + table + ".*, " +
                       selectExpressionForColumn(
                           std::string{domain::ColumnCatalog::derivedCountColumnKey()}) +
                       ", " +
                       selectExpressionForColumn(std::string{domain::kPendingActionColumnKey}) +
                       " FROM " + table + derivedCounts + " WHERE " + rowId + " IN (" + page.sql +
                       ")" + order;
            return page;
        }

    } // namespace

    SqlQueryBuilder::SqlQueryBuilder(std::string tableName, const bool searchIndexAvailable,
                                     std::string relationTableName)
        : tableName_(std::move(tableName)),
          predicateBuilder_(tableName_, searchIndexAvailable, std::move(relationTableName)) {}

    SqlQuery SqlQueryBuilder::buildSnapshotRows(const domain::SsaPageRequest& request,
                                                const std::string_view projection) const {
        const auto where = whereClauseFromRequest(request, parser_, predicateBuilder_);
        return {"SELECT " + std::string{projection} + " FROM " + tableName() +
                    (where.sql.empty() ? "" : " WHERE " + where.sql),
                where.bindings};
    }

    std::string SqlQueryBuilder::tableName() const {
        return quoteTableIdentifier(tableName_);
    }

    const std::string& SqlQueryBuilder::rawTableName() const noexcept {
        return tableName_;
    }

    SqlQuery buildSelectQuery(const domain::SsaPageRequest& request, const std::string& tableName,
                              const std::string& where,
                              const std::vector<std::string>& whereBindings,
                              const bool useDerivedCountSummary) {
        const auto columns = selectColumns(request);
        std::ostringstream select;
        select << "SELECT ";
        for (std::size_t i = 0; i < columns.size(); ++i) {
            if (i > 0) {
                select << ", ";
            }
            select << selectExpressionForColumn(columns[i]);
        }
        select << " FROM " << quoteTableIdentifier(tableName);
        if (usesDerivedCountColumn(columns, request)) {
            select << derivedCountJoinSql(tableName, useDerivedCountSummary);
        }
        if (!where.empty()) {
            select << " WHERE " << where;
        }
        select << " ORDER BY " << orderByClause(request);
        return {select.str(), whereBindings};
    }

    SqlQuery buildPagedSelectQuery(const domain::SsaPageRequest& request,
                                   const std::string& tableName, const std::string& where,
                                   const std::vector<std::string>& whereBindings,
                                   const bool useDerivedCountSummary) {
        return limitedToPage(
            buildSelectQuery(request, tableName, where, whereBindings, useDerivedCountSummary),
            request);
    }

    SqlQuery SqlQueryBuilder::buildRows(const domain::SsaPageRequest& request,
                                        const bool useDerivedCountSummary) const {
        const auto where = whereClauseFromRequest(request, parser_, predicateBuilder_);
        return buildPagedSelectQuery(request, tableName_, where.sql, where.bindings,
                                     useDerivedCountSummary);
    }

    SqlPageQueries SqlQueryBuilder::build(const domain::SsaPageRequest& request) const {
        return build(request, false);
    }

    SqlPageQueries SqlQueryBuilder::build(const domain::SsaPageRequest& request,
                                          const bool useDerivedCountSummary) const {
        const auto where = whereClauseFromRequest(request, parser_, predicateBuilder_);

        SqlQuery page = wholePageQuery(request, tableName_, where, useDerivedCountSummary);

        SqlQuery count{"SELECT COUNT(*) FROM " + quoteTableIdentifier(tableName_) +
                           (where.sql.empty() ? "" : " WHERE " + where.sql),
                       where.bindings};
        return {std::move(page), std::move(count)};
    }

    SqlQuery SqlQueryBuilder::buildCount(const domain::SsaPageRequest& request) const {
        const auto where = whereClauseFromRequest(request, parser_, predicateBuilder_);
        return {"SELECT COUNT(*) FROM " + quoteTableIdentifier(tableName_) +
                    (where.sql.empty() ? "" : " WHERE " + where.sql),
                where.bindings};
    }

    SqlQuery SqlQueryBuilder::buildExecutadasReport(const domain::SsaPageRequest& request,
                                                    const bool byDivision) const {
        // Period bounds are applied by ActivityAnalytics Executed membership and the
        // semana_executada week (no fallback to the programmed or registration week), so the
        // source predicate does not repeat them.
        // An open end of the period is the first or the last ISO week the filters accept (the
        // last year, 2999, has 52 weeks).
        constexpr int kOpenPeriodFirstWeek = 190001;
        constexpr int kOpenPeriodLastWeek = 299952;
        static_assert(
            kOpenPeriodFirstWeek / domain::kYearWeekMultiplier == domain::kMinFilterYear &&
                kOpenPeriodLastWeek / domain::kYearWeekMultiplier == domain::kMaxFilterYear,
            "the open period spells the first and the last filter year");
        auto filteredRequest = request;
        const int first =
            filteredRequest.advancedFilters.executionWeekStart.value_or(kOpenPeriodFirstWeek);
        const int last =
            filteredRequest.advancedFilters.executionWeekEnd.value_or(kOpenPeriodLastWeek);
        filteredRequest.advancedFilters.executionWeekStart = std::nullopt;
        filteredRequest.advancedFilters.executionWeekEnd = std::nullopt;
        filteredRequest.advancedFilters.executionYear = std::nullopt;
        // Executed membership fixes the status (STE/SES) itself; the grid's status filters
        // ("Baixar", "Excluir SCA, SES, STE") would only empty the report. Python ignores them too.
        const std::string statusColumn{domain::ColumnCatalog::statusColumnKey()};
        filteredRequest.excludeScaSesSte = false;
        filteredRequest.columnFilters.erase(statusColumn);
        filteredRequest.advancedFilters.textFilters.erase(statusColumn);
        // "Baixar" pairs its status filter with "derivadas encerradas", a filter on the status
        // of the children; kept alone it leaves the report almost empty.
        if (filteredRequest.advancedFilters.derivationMode ==
            domain::DerivationFilterMode::ClosedDerived) {
            filteredRequest.advancedFilters.derivationMode = domain::DerivationFilterMode::All;
        }
        const auto where = whereClauseFromRequest(filteredRequest, parser_, predicateBuilder_);
        const domain::AnalyticsRequest analyticsRequest{
            .metric = domain::AnalyticsMetric::Executed,
            .period = {{first / domain::kYearWeekMultiplier, first % domain::kYearWeekMultiplier},
                       {last / domain::kYearWeekMultiplier, last % domain::kYearWeekMultiplier}},
            .grain = domain::TimeGrain::IsoWeek,
            .breakdown = byDivision ? domain::Breakdown::DivisionPerson
                                    : domain::Breakdown::DivisionSectorPerson,
            .personRole = domain::PersonRole::Executor,
        };
        const auto analytics =
            ActivityAnalyticsSqlBuilder{tableName_}.buildSeries(analyticsRequest, where);
        const std::string group = byDivision ? "\"division\"" : "\"sector\"";
        // bucket_key is already compact YYYYWW (e.g. 202503) for IsoWeek grain.
        const std::string week = "\"bucket_key\"";
        const auto unassigned = "'" + std::string{domain::kUnassignedDimension} + "'";
        const std::string person =
            "CASE WHEN \"person\" = " + unassigned + " THEN '-' ELSE \"person\" END";

        std::ostringstream sql;
        sql << "SELECT " << group << " AS \"group\", " << week << " AS \"week\", " << person
            << " AS \"person\", \"count\" AS \"count\" FROM (" << analytics.sql
            << ") AS \"analytics_rows\" WHERE " << group << " <> " << unassigned << " ORDER BY "
            << group << " COLLATE NOCASE ASC, " << group << " ASC, " << week << " ASC, " << person
            << " COLLATE NOCASE ASC, " << person << " ASC";
        return {sql.str(), analytics.bindings};
    }

    SqlRecordQuery SqlQueryBuilder::buildRecordBySsaNumber(const domain::SsaNumber& number) const {
        // The details read the pending action (P195) and the number of derived SSAs too: they are
        // not columns of the table. The count is the one of buildDirectDerivations.
        const auto table = quoteTableIdentifier(tableName_);
        return {SqlQuery{
            "SELECT *, " + selectExpressionForColumn(std::string{domain::kPendingActionColumnKey}) +
                ", (SELECT COUNT(*) FROM " + table + " AS \"child\" WHERE \"child\"." +
                quoteColumnIdentifier("derivada_de") + " = " + table + "." +
                quoteColumnIdentifier(std::string{domain::kSsaNumberColumnKey}) + ") AS " +
                quoteColumnIdentifier(std::string{domain::ColumnCatalog::derivedCountColumnKey()}) +
                " FROM " + table + " WHERE " +
                quoteColumnIdentifier(std::string{domain::kSsaNumberColumnKey}) + " = ? ORDER BY " +
                quoteColumnIdentifier("id") + " ASC LIMIT 1",
            {std::string{number.value()}}}};
    }

    SqlQuery SqlQueryBuilder::buildDirectDerivations(const domain::SsaNumber& number) const {
        return {"SELECT " + quoteColumnIdentifier("numero_ssa") + ", " +
                    quoteColumnIdentifier("situacao") + " FROM " +
                    quoteTableIdentifier(tableName_) + " WHERE " +
                    quoteColumnIdentifier("derivada_de") + " = ? AND " +
                    quoteColumnIdentifier("numero_ssa") + " IS NOT NULL ORDER BY " +
                    quoteColumnIdentifier("numero_ssa"),
                {std::string{number.value()}}};
    }

    SqlQuery
    SqlQueryBuilder::buildDistinctValues(const domain::DistinctValuesRequest& request) const {
        if (domain::ColumnCatalog::isDerivedCountColumn(request.columnKey)) {
            throw std::invalid_argument("distinct values are not supported for derived count");
        }
        const std::string column = columnValueExpression(request.columnKey);
        // Project TRIM(COALESCE(column,'')) so the result is already normalized and
        // the C++ fetcher does not need a second trim/empty-check pass. Grouping and
        // ordering use the same expression so whitespace variants collapse together.
        const std::string projection = "TRIM(COALESCE(" + column + ", ''))";
        SearchExpression expression;
        expression.requiredTerms = request.filter.generalTerms;
        auto filter = request.filter;
        SearchParser parser;
        appendColumnFilters(filter, request.columnFilters, parser);
        appendAdvancedTextFilters(filter, request.filter.advanced.textFilters, parser);
        auto where = predicateBuilder_.build(expression, filter);
        std::ostringstream sql;
        sql << "SELECT " << projection << " FROM " << quoteTableIdentifier(tableName_) << " ";
        sql << "WHERE " << distinctValuesWhereSql(projection, where);
        sql << " GROUP BY " << projection;
        sql << distinctValuesOrderSql(projection, request.columnKey,
                                      isNumericDistinctColumn(request.columnKey))
            << " LIMIT ?";
        auto bindings = std::move(where.bindings);
        bindings.push_back(std::to_string(request.limit));
        return {sql.str(), std::move(bindings)};
    }

    SqlQuery SqlQueryBuilder::buildMaxValueLength(const std::string_view columnKey) const {
        const auto* column = domain::ColumnCatalog::find(columnKey);
        if (column == nullptr || domain::ColumnCatalog::isDerivedCountColumn(columnKey)) {
            throw std::invalid_argument("maximum value length is not supported for column: " +
                                        std::string{columnKey});
        }
        const auto identifier = columnValueExpression(std::string{columnKey});
        return {"SELECT MAX(LENGTH(TRIM(COALESCE(" + identifier + ", '')))) FROM " +
                    quoteTableIdentifier(tableName_),
                {}};
    }

} // namespace ssa::query
