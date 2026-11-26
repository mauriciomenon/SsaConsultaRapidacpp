// Implementation of the derived-count summary: table, initial fill and trigger SQL.

#include "infra/sqlite/SqliteDerivedCountSummary.h"

#include "domain/SsaTypes.h"
#include "infra/sqlite/SqliteConnection.h"
#include "ports/OperationError.h"
#include "query/SqlQueryText.h"

#include <sqlite3.h>

#include <stdexcept>
#include <string_view>
#include <system_error>

namespace ssa::infra::sqlite {

    namespace {

        std::string summaryTableName(const std::string& tableName) {
            return tableName + "_derived_counts";
        }

        std::string summaryMetaTableName(const std::string& tableName) {
            return tableName + "_derived_counts_meta";
        }

        void executeSql(sqlite3* db, const std::string& sql,
                        const std::atomic_bool* busyCancellationObserved) {
            executeSqlScript(db, sql, busyCancellationObserved, "sqlite derived count summary",
                             "Falha ao atualizar resumo de derivadas");
        }

        bool supportsSummary(const std::vector<domain::ColumnDef>& columns) {
            bool hasNumber = false;
            bool hasDerivation = false;
            for (const auto& column : columns) {
                hasNumber = hasNumber || column.key == domain::kSsaNumberColumnKey;
                hasDerivation = hasDerivation || column.key == "derivada_de";
            }
            return hasNumber && hasDerivation;
        }

        std::string triggerName(const std::string& tableName, const std::string_view event) {
            return "trg_" + tableName + "_derived_count_" + std::string{event};
        }

    } // namespace

    bool derivedCountSummaryReady(sqlite3* db, const std::string& tableName,
                                  const std::atomic_bool* busyCancellationObserved) {
        SqliteStatement objects(
            db,
            "SELECT COUNT(*) FROM sqlite_schema WHERE (type = 'table' AND name IN (?, ?)) OR "
            "(type = 'trigger' AND name IN (?, ?, ?))",
            busyCancellationObserved);
        objects.bindTextOneBased(1, summaryTableName(tableName));
        objects.bindTextOneBased(2, summaryMetaTableName(tableName));
        objects.bindTextOneBased(3, triggerName(tableName, "insert"));
        objects.bindTextOneBased(4, triggerName(tableName, "delete"));
        objects.bindTextOneBased(5, triggerName(tableName, "update"));
        if (!objects.step() || objects.columnInt64(0) != 5) {
            return false;
        }
        SqliteStatement initialized(
            db,
            "SELECT COUNT(*) FROM " + query::quoteTableIdentifier(summaryMetaTableName(tableName)),
            busyCancellationObserved);
        return initialized.step() && initialized.columnInt64(0) != 0;
    }

    void ensureDerivedCountSummary(sqlite3* db, const std::string& tableName,
                                   const std::vector<domain::ColumnDef>& columns,
                                   const std::atomic_bool* busyCancellationObserved) {
        if (!supportsSummary(columns)) {
            return;
        }
        const auto table = query::quoteTableIdentifier(tableName);
        const auto summaryTable = query::quoteTableIdentifier(summaryTableName(tableName));
        const auto metaTable = query::quoteTableIdentifier(summaryMetaTableName(tableName));
        const auto derivationColumn = query::quoteColumnIdentifier("derivada_de");
        const std::string parentColumn = "\"parent_ssa\"";
        const auto countColumn = query::quoteColumnIdentifier(
            std::string{domain::ColumnCatalog::derivedCountColumnKey()});
        const auto normalizedDerivation = "TRIM(COALESCE(" + derivationColumn + ", ''))";

        executeSql(db,
                   "CREATE TABLE IF NOT EXISTS " + summaryTable + " (" + parentColumn +
                       " TEXT PRIMARY KEY NOT NULL, " + countColumn + " INTEGER NOT NULL)",
                   busyCancellationObserved);
        executeSql(db,
                   "CREATE TABLE IF NOT EXISTS " + metaTable +
                       " (initialized INTEGER PRIMARY KEY NOT NULL CHECK(initialized = 1))",
                   busyCancellationObserved);

        SqliteStatement initializedQuery(db, "SELECT COUNT(*) FROM " + metaTable,
                                         busyCancellationObserved);
        const bool initialized = initializedQuery.step() && initializedQuery.columnInt64(0) != 0;
        if (!initialized) {
            executeSql(db, "DELETE FROM " + summaryTable, busyCancellationObserved);
            executeSql(db,
                       "INSERT INTO " + summaryTable + " (" + parentColumn + ", " + countColumn +
                           ") SELECT " + normalizedDerivation + ", COUNT(*) FROM " + table +
                           " WHERE " + normalizedDerivation + " <> '' GROUP BY " +
                           normalizedDerivation,
                       busyCancellationObserved);
            executeSql(db, "INSERT INTO " + metaTable + " (initialized) VALUES (1)",
                       busyCancellationObserved);
        }

        const auto addParent = [&](const std::string& value) {
            const auto normalizedValue = "TRIM(COALESCE(" + value + ", ''))";
            return "INSERT INTO " + summaryTable + " (" + parentColumn + ", " + countColumn +
                   ") SELECT " + normalizedValue + ", 1 WHERE " + normalizedValue +
                   " <> '' ON CONFLICT(" + parentColumn + ") DO UPDATE SET " + countColumn + " = " +
                   countColumn + " + 1";
        };
        const auto removeParent = [&](const std::string& value) {
            const auto normalizedValue = "TRIM(COALESCE(" + value + ", ''))";
            return "UPDATE " + summaryTable + " SET " + countColumn + " = " + countColumn +
                   " - 1 WHERE " + parentColumn + " = " + normalizedValue + "; DELETE FROM " +
                   summaryTable + " WHERE " + parentColumn + " = " + normalizedValue + " AND " +
                   countColumn + " <= 0";
        };
        const auto oldParent = "OLD." + derivationColumn;
        const auto newParent = "NEW." + derivationColumn;
        executeSql(db,
                   "CREATE TRIGGER IF NOT EXISTS " +
                       query::quoteTableIdentifier(triggerName(tableName, "insert")) +
                       " AFTER INSERT ON " + table + " WHEN TRIM(COALESCE(" + newParent +
                       ", '')) <> '' BEGIN " + addParent(newParent) + "; END",
                   busyCancellationObserved);
        executeSql(db,
                   "CREATE TRIGGER IF NOT EXISTS " +
                       query::quoteTableIdentifier(triggerName(tableName, "delete")) +
                       " AFTER DELETE ON " + table + " WHEN TRIM(COALESCE(" + oldParent +
                       ", '')) <> '' BEGIN " + removeParent(oldParent) + "; END",
                   busyCancellationObserved);
        executeSql(db,
                   "CREATE TRIGGER IF NOT EXISTS " +
                       query::quoteTableIdentifier(triggerName(tableName, "update")) +
                       " AFTER UPDATE OF " + derivationColumn + " ON " + table +
                       " WHEN TRIM(COALESCE(" + oldParent + ", '')) <> TRIM(COALESCE(" + newParent +
                       ", '')) BEGIN " + removeParent(oldParent) + "; " + addParent(newParent) +
                       "; END",
                   busyCancellationObserved);
    }

} // namespace ssa::infra::sqlite
