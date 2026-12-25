// Implementation of SqliteSsaImportWriter: schema creation and upgrade, the row inserts and
// updates with their counts, the consolidation journal and the write session transaction.

#include "infra/sqlite/SqliteSsaImportWriter.h"

#include "domain/AsciiText.h"

#include "domain/SsaFieldRanks.h"
#include "domain/SsaImportPolicy.h"
#include "domain/SsaRankedMerge.h"
#include "domain/SsaTypes.h"
#include "domain/WhitespaceTrim.h"
#include "infra/import/CancelableFileCopy.h"
#include "infra/import/SsaImportConflictResolver.h"
#include "infra/sqlite/SqliteActivityAnalyticsProjection.h"
#include "infra/sqlite/SqliteConnection.h"
#include "infra/sqlite/SqliteDerivedCountSummary.h"
#include "infra/sqlite/SqliteImportRegistry.h"
#include "infra/sqlite/SqliteProgressHandler.h"
#include "infra/sqlite/SqliteSsaEventRecordWriter.h"
#include "infra/sqlite/SqliteSsaSourceValueWriter.h"
#include "ports/OperationError.h"
#include "ports/WorkflowCodes.h"
#include "qt/FilesystemPath.h"
#include "query/SqlQueryText.h"

#include <QDebug>
#include <QFile>
#include <QString>
#include <sqlite3.h>

#include <algorithm>
#include <charconv>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <vector>

namespace ssa::infra::sqlite {

    namespace {

        constexpr std::string_view kConsolidationJournalTable = "ssa_import_consolidation_journal";
        constexpr std::string_view kFileSavepoint = "ssa_import_file";
        // P180 (d): a write reports its progress at most this many times (each hundredth of its
        // rows), so a write of thousands of rows never reports once per row.
        constexpr std::size_t kWriteProgressReports = 100;

        // True when the database still carries the stamp older C++ builds wrote.
        bool usesLegacySchemaVersion(sqlite3* db,
                                     const std::atomic_bool* busyCancellationObserved = nullptr) {
            SqliteStatement version(db, "PRAGMA user_version", busyCancellationObserved);
            if (!version.step()) {
                throw ports::OperationError("Falha ao validar versao do schema SQLite",
                                            "sqlite user_version query returned no row");
            }
            const auto actualVersion = version.columnInt64(0);
            const auto legacyVersion = domain::ColumnCatalog::legacySchemaVersion();
            if (actualVersion != 0 && actualVersion != legacyVersion) {
                throw ports::OperationError(
                    "Falha ao validar versao do schema SQLite",
                    "unsupported sqlite user_version=" + std::to_string(actualVersion) +
                        " supported=0," + std::to_string(legacyVersion));
            }
            return actualVersion == legacyVersion;
        }

        // The Python app's config/schema.sql, run verbatim: sqlite_master keeps each
        // statement's text, so both apps create the same schema.
        void createCanonicalSchema(sqlite3* db, const std::atomic_bool* busyCancellationObserved) {
            QFile file(QStringLiteral(":/sql/schema.sql"));
            if (!file.open(QIODevice::ReadOnly)) {
                throw std::runtime_error("cannot read the canonical schema resource: " +
                                         file.errorString().toStdString());
            }
            // A CRLF checkout must not change the stored DDL text.
            const auto script = file.readAll().replace("\r", "");
            executeSqlScript(db, script.toStdString(), busyCancellationObserved);
            // Same statement as the Python import. valores_originais follows on the first real
            // write (here and in Python), so its ALTER comes after this one in both apps.
            executeSqlScript(db, "ALTER TABLE ssa_table ADD COLUMN \"data_arquivo_origem\" TEXT",
                             busyCancellationObserved);
        }

        // A full rescan starts from the canonical schema as the Python app starts from a new
        // file: ids and sequences restart and this run rebuilds every derived table.
        void recreateCanonicalSchema(sqlite3* db,
                                     const std::atomic_bool* busyCancellationObserved) {
            executeSqlScript(
                db,
                "DROP VIEW IF EXISTS ssas; DROP VIEW IF EXISTS ssa_chamados; "
                "DROP TABLE IF EXISTS ssa_table; DROP TABLE IF EXISTS ssa_event_records; "
                "DROP TABLE IF EXISTS ssa_table_derived_counts; "
                "DROP TABLE IF EXISTS ssa_table_derived_counts_meta; "
                "DROP TABLE IF EXISTS ssa_derivada_matrix; "
                "DROP TABLE IF EXISTS ssa_derivada_source; "
                "DROP TABLE IF EXISTS ssa_derivada_closure; "
                "DROP TABLE IF EXISTS ssa_derivada_summary; "
                "DROP TABLE IF EXISTS ssa_derivada_sync_run",
                busyCancellationObserved);
            createCanonicalSchema(db, busyCancellationObserved);
        }

        std::string createConsolidationJournalSql() {
            return "CREATE TABLE IF NOT EXISTS " + std::string{kConsolidationJournalTable} +
                   " (source TEXT PRIMARY KEY NOT NULL, destination TEXT NOT NULL, "
                   "has_valid_rows INTEGER NOT NULL CHECK(has_valid_rows IN (0, 1)), "
                   "source_identity TEXT, source_size INTEGER)";
        }

        bool
        consolidationJournalHasColumn(sqlite3* db, const std::string_view column,
                                      const std::atomic_bool* busyCancellationObserved = nullptr) {
            SqliteStatement columns(db, "PRAGMA table_info(ssa_import_consolidation_journal)",
                                    busyCancellationObserved);
            while (columns.step()) {
                if (columns.columnText(1) == column) {
                    return true;
                }
            }
            return false;
        }

        void ensureConsolidationJournalSchema(
            sqlite3* db, const std::atomic_bool* busyCancellationObserved = nullptr) {
            executeSqlScript(db, createConsolidationJournalSql(), busyCancellationObserved);
            if (!consolidationJournalHasColumn(db, "source_identity", busyCancellationObserved)) {
                executeSqlScript(db,
                                 "ALTER TABLE ssa_import_consolidation_journal "
                                 "ADD COLUMN source_identity TEXT",
                                 busyCancellationObserved);
            }
            if (!consolidationJournalHasColumn(db, "source_size", busyCancellationObserved)) {
                executeSqlScript(db,
                                 "ALTER TABLE ssa_import_consolidation_journal "
                                 "ADD COLUMN source_size INTEGER",
                                 busyCancellationObserved);
            }
        }

        // The journal exists only while a move is pending, so a settled database has the
        // same tables as one written by the Python app.
        void dropEmptyConsolidationJournal(sqlite3* db,
                                           const std::atomic_bool* busyCancellationObserved) {
            if (!tableExists(db, std::string{kConsolidationJournalTable},
                             busyCancellationObserved)) {
                return;
            }
            {
                SqliteStatement pending(
                    db, "SELECT 1 FROM " + std::string{kConsolidationJournalTable} + " LIMIT 1",
                    busyCancellationObserved);
                if (pending.step()) {
                    return;
                }
            }
            executeSqlScript(db, "DROP TABLE " + std::string{kConsolidationJournalTable},
                             busyCancellationObserved);
        }

        std::filesystem::path journalPath(const std::string& value) {
            return std::filesystem::absolute(
                       qt::toFileSystemPath(
                           QString::fromUtf8(value.c_str(), static_cast<qsizetype>(value.size()))))
                .lexically_normal();
        }

        bool isValidSqlIdentifier(const std::string_view value) {
            if (value.empty()) {
                return false;
            }
            if (!domain::ascii::isAlpha(value.front()) && value.front() != '_') {
                return false;
            }
            return std::ranges::all_of(
                value, [](const char ch) { return domain::ascii::isAlnum(ch) || ch == '_'; });
        }

        bool isIdColumnKey(const std::string& key) {
            return key.size() == 2 && domain::ascii::toLower(key[0]) == 'i' &&
                   domain::ascii::toLower(key[1]) == 'd';
        }

        std::string createTableSql(const std::string& tableName,
                                   const std::vector<domain::ColumnDef>& columns) {
            std::ostringstream sql;
            sql << "CREATE TABLE IF NOT EXISTS " << query::quoteTableIdentifier(tableName) << " (";
            bool hasIdColumn = false;
            bool hasAnyColumn = false;
            for (const auto& column : columns) {
                if (hasAnyColumn) {
                    sql << ", ";
                }
                if (isIdColumnKey(column.key)) {
                    sql << query::quoteColumnIdentifier(column.key) << " INTEGER PRIMARY KEY";
                    hasIdColumn = true;
                } else {
                    sql << query::quoteColumnIdentifier(column.key) << " "
                        << (column.type == domain::ColumnType::Integer ? "INTEGER" : "TEXT");
                }
                hasAnyColumn = true;
            }
            if (!hasIdColumn) {
                if (hasAnyColumn) {
                    sql << ", ";
                }
                sql << "id INTEGER PRIMARY KEY";
            }
            sql << ")";
            return sql.str();
        }

        std::string legacySsaNumberIndexName(const std::string& tableName) {
            const auto ssaNumberColumn = std::string{domain::kSsaNumberColumnKey};
            return "idx_" + tableName + "_" + ssaNumberColumn;
        }

        bool isSsaReferenceColumn(std::string_view key);

        std::string createUniqueSsaNumberIndexSql(const std::string& tableName) {
            const auto ssaNumberColumn = std::string{domain::kSsaNumberColumnKey};
            return "CREATE UNIQUE INDEX " +
                   query::quoteTableIdentifier("ux_" + tableName + "_" + ssaNumberColumn) + " ON " +
                   query::quoteTableIdentifier(tableName) + " (" +
                   query::quoteColumnIdentifier(ssaNumberColumn) + ")";
        }

        std::string statusLastIndexName(const std::string& tableName) {
            return "idx_" + tableName + "_status_last_numero_ssa_desc";
        }

        std::string createStatusLastIndexSql(const std::string& tableName) {
            return "CREATE INDEX " + query::quoteTableIdentifier(statusLastIndexName(tableName)) +
                   " ON " + query::quoteTableIdentifier(tableName) + " (" +
                   query::statusLastSortExpression() + " ASC, " +
                   query::quoteColumnIdentifier(std::string{domain::kSsaNumberColumnKey}) +
                   " DESC)";
        }

        std::string dirtyCanonicalLedgerIndexName(const std::string& tableName) {
            return "idx_" + tableName + "_import_dirty_canonical";
        }

        // referenceTextMustBeCanonical=false drops the 9-digit shape from a reference term: a
        // related SSA that cannot be normalized is kept as text (Python parity), so after the
        // normalization pass only a non-text value or an embedded NUL is still dirty there.
        std::string dirtyCanonicalTerm(const std::string_view columnName, const bool isIdentity,
                                       const bool referenceTextMustBeCanonical = true) {
            const auto column = query::quoteColumnIdentifier(std::string{columnName});
            const auto embeddedNul = "INSTR(" + column + ", CHAR(0)) <> 0";
            const auto notExactNumber =
                column + " NOT GLOB '[0-9][0-9][0-9][0-9][0-9][0-9][0-9][0-9][0-9]'";
            if (isIdentity) {
                return "(" + column + " IS NULL OR TYPEOF(" + column + ") <> 'text' OR " +
                       embeddedNul + " OR " + notExactNumber + ")";
            }
            if (!referenceTextMustBeCanonical) {
                return "(" + column + " IS NOT NULL AND (TYPEOF(" + column + ") <> 'text' OR " +
                       embeddedNul + "))";
            }
            return "(" + column + " IS NOT NULL AND (TYPEOF(" + column + ") <> 'text' OR " +
                   embeddedNul + " OR (" + column + " <> '' AND " + notExactNumber + ")))";
        }

        std::vector<std::string>
        ssaReferenceColumns(const std::vector<domain::ColumnDef>& columns) {
            std::vector<std::string> references;
            for (const auto& column : columns) {
                if (isSsaReferenceColumn(column.key)) {
                    references.push_back(column.key);
                }
            }
            std::ranges::sort(references);
            return references;
        }

        std::string dirtyCanonicalPredicate(const std::vector<domain::ColumnDef>& columns,
                                            const bool referenceTextMustBeCanonical = true) {
            std::string predicate = dirtyCanonicalTerm(domain::kSsaNumberColumnKey, true);
            for (const auto& reference : ssaReferenceColumns(columns)) {
                predicate +=
                    " OR " + dirtyCanonicalTerm(reference, false, referenceTextMustBeCanonical);
            }
            return predicate;
        }

        std::string createDirtyCanonicalLedgerSql(const std::string& tableName,
                                                  const std::string& predicate) {
            return "CREATE INDEX " +
                   query::quoteTableIdentifier(dirtyCanonicalLedgerIndexName(tableName)) + " ON " +
                   query::quoteTableIdentifier(tableName) + " (" +
                   query::quoteColumnIdentifier(std::string{domain::kSsaNumberColumnKey}) +
                   ") WHERE " + predicate;
        }

        bool hasExactIndexSql(sqlite3* db, const std::string& tableName,
                              const std::string& indexName, const std::string_view expectedSql,
                              const std::atomic_bool* busyCancellationObserved) {
            SqliteStatement statement(
                db, "SELECT sql FROM sqlite_master WHERE type='index' AND name=? AND tbl_name=?",
                busyCancellationObserved);
            statement.bindTextOneBased(1, indexName);
            statement.bindTextOneBased(2, tableName);
            return statement.step() && statement.columnText(0) == expectedSql;
        }

        bool hasNamedIndex(sqlite3* db, const std::string& tableName, const std::string& indexName,
                           const std::atomic_bool* busyCancellationObserved) {
            SqliteStatement statement(
                db, "SELECT 1 FROM sqlite_master WHERE type='index' AND name=? AND tbl_name=?",
                busyCancellationObserved);
            statement.bindTextOneBased(1, indexName);
            statement.bindTextOneBased(2, tableName);
            return statement.step();
        }

        void ensureExactIndex(sqlite3* db, const std::string& tableName,
                              const std::string& indexName, const std::string& createSql,
                              const std::atomic_bool* busyCancellationObserved) {
            if (hasExactIndexSql(db, tableName, indexName, createSql, busyCancellationObserved)) {
                return;
            }
            if (hasNamedIndex(db, tableName, indexName, busyCancellationObserved)) {
                executeSqlScript(db, "DROP INDEX " + query::quoteTableIdentifier(indexName),
                                 busyCancellationObserved);
            }
            executeSqlScript(db, createSql, busyCancellationObserved);
        }

        void ensureStatusLastIndex(sqlite3* db, const std::string& tableName,
                                   const std::vector<domain::ColumnDef>& columns,
                                   const std::atomic_bool* busyCancellationObserved) {
            const auto hasColumn = [&columns](const std::string_view key) {
                return std::ranges::any_of(
                    columns, [key](const domain::ColumnDef& column) { return column.key == key; });
            };
            if (!hasColumn(domain::kSsaNumberColumnKey) ||
                !hasColumn(domain::ColumnCatalog::statusColumnKey())) {
                return;
            }
            const auto indexName = statusLastIndexName(tableName);
            ensureExactIndex(db, tableName, indexName, createStatusLastIndexSql(tableName),
                             busyCancellationObserved);
        }

        bool dirtyCanonicalLedgerHasRows(sqlite3* db, const std::string& tableName,
                                         const std::string& predicate,
                                         const std::atomic_bool* busyCancellationObserved) {
            const auto indexName = dirtyCanonicalLedgerIndexName(tableName);
            const auto sql = "SELECT 1 FROM " + query::quoteTableIdentifier(tableName) +
                             " INDEXED BY " + query::quoteTableIdentifier(indexName) + " WHERE " +
                             predicate + " LIMIT 1";
            SqliteStatement statement(db, sql, busyCancellationObserved);
            return statement.step();
        }

        std::vector<std::string> legacyDirtyCanonicalIndexNames(const std::string& tableName) {
            std::vector<std::string> columns{std::string{domain::kSsaNumberColumnKey}};
            for (const auto& column : domain::ColumnCatalog::all()) {
                if (isSsaReferenceColumn(column.key)) {
                    columns.push_back(column.key);
                }
            }
            std::ranges::sort(columns);
            columns.erase(std::unique(columns.begin(), columns.end()), columns.end());
            std::vector<std::string> names;
            names.reserve(columns.size());
            for (const auto& column : columns) {
                auto& name = names.emplace_back("idx_");
                name.reserve(4 + tableName.size() + 14 + column.size());
                name += tableName;
                name += "_import_dirty_";
                name += column;
            }
            return names;
        }

        void dropLegacyDirtyCanonicalIndexes(sqlite3* db, const std::string& tableName,
                                             const std::atomic_bool* busyCancellationObserved) {
            for (const auto& indexName : legacyDirtyCanonicalIndexNames(tableName)) {
                if (hasNamedIndex(db, tableName, indexName, busyCancellationObserved)) {
                    executeSqlScript(db, "DROP INDEX " + query::quoteTableIdentifier(indexName),
                                     busyCancellationObserved);
                }
            }
        }

        void dropLegacySsaNumberIndex(sqlite3* db, const std::string& tableName,
                                      const std::atomic_bool* busyCancellationObserved) {
            const auto indexName = legacySsaNumberIndexName(tableName);
            if (hasNamedIndex(db, tableName, indexName, busyCancellationObserved)) {
                executeSqlScript(db, "DROP INDEX " + query::quoteTableIdentifier(indexName),
                                 busyCancellationObserved);
            }
        }

        void ensureDirtyCanonicalLedger(sqlite3* db, const std::string& tableName,
                                        const std::vector<domain::ColumnDef>& columns,
                                        const std::atomic_bool* busyCancellationObserved) {
            const auto predicate = dirtyCanonicalPredicate(columns);
            const auto indexName = dirtyCanonicalLedgerIndexName(tableName);
            ensureExactIndex(db, tableName, indexName,
                             createDirtyCanonicalLedgerSql(tableName, predicate),
                             busyCancellationObserved);
        }

        bool normalizeExistingSsaNumbersIfNeeded(sqlite3* db, const std::string& tableName,
                                                 const std::vector<domain::ColumnDef>& columns,
                                                 const std::atomic_bool* busyCancellationObserved) {
            const auto numberColumn = std::string{domain::kSsaNumberColumnKey};
            const auto uniqueIndexName = "ux_" + tableName + "_" + numberColumn;
            const auto uniqueIndexSql = createUniqueSsaNumberIndexSql(tableName);
            const bool hasTrustedUniqueIndex = hasExactIndexSql(
                db, tableName, uniqueIndexName, uniqueIndexSql, busyCancellationObserved);
            if (!hasTrustedUniqueIndex &&
                hasNamedIndex(db, tableName, uniqueIndexName, busyCancellationObserved)) {
                executeSqlScript(db, "DROP INDEX " + query::quoteTableIdentifier(uniqueIndexName),
                                 busyCancellationObserved);
            }
            if (!hasTrustedUniqueIndex) {
                dropLegacySsaNumberIndex(db, tableName, busyCancellationObserved);
                const auto ledgerIndexName = dirtyCanonicalLedgerIndexName(tableName);
                if (hasNamedIndex(db, tableName, ledgerIndexName, busyCancellationObserved)) {
                    executeSqlScript(db,
                                     "DROP INDEX " + query::quoteTableIdentifier(ledgerIndexName),
                                     busyCancellationObserved);
                }
                dropLegacyDirtyCanonicalIndexes(db, tableName, busyCancellationObserved);
                return true;
            }

            const auto predicate = dirtyCanonicalPredicate(columns);
            const auto ledgerIndexName = dirtyCanonicalLedgerIndexName(tableName);
            const auto ledgerSql = createDirtyCanonicalLedgerSql(tableName, predicate);
            if (!hasExactIndexSql(db, tableName, ledgerIndexName, ledgerSql,
                                  busyCancellationObserved)) {
                dropLegacyDirtyCanonicalIndexes(db, tableName, busyCancellationObserved);
                ensureExactIndex(db, tableName, ledgerIndexName, ledgerSql,
                                 busyCancellationObserved);
            }
            return dirtyCanonicalLedgerHasRows(db, tableName, predicate, busyCancellationObserved);
        }

        std::string insertSql(const std::string& tableName,
                              const std::vector<domain::ColumnDef>& columns) {
            std::ostringstream sql;
            sql << "INSERT INTO " << query::quoteTableIdentifier(tableName) << " (";
            for (std::size_t index = 0; index < columns.size(); ++index) {
                if (index > 0) {
                    sql << ", ";
                }
                sql << query::quoteColumnIdentifier(columns[index].key);
            }
            sql << ") VALUES (";
            for (std::size_t index = 0; index < columns.size(); ++index) {
                if (index > 0) {
                    sql << ", ";
                }
                sql << "?";
            }
            sql << ")";
            return sql.str();
        }

        std::string selectExistingSql(const std::string& tableName,
                                      const std::vector<domain::ColumnDef>& columns) {
            std::ostringstream sql;
            sql << "SELECT ";
            for (std::size_t index = 0; index < columns.size(); ++index) {
                if (index > 0) {
                    sql << ", ";
                }
                sql << query::quoteColumnIdentifier(columns[index].key);
            }
            sql << " FROM " << query::quoteTableIdentifier(tableName) << " WHERE "
                << query::quoteColumnIdentifier(std::string{domain::kSsaNumberColumnKey})
                << " = ? LIMIT 1";
            return sql.str();
        }

        std::string updateSql(const std::string& tableName,
                              const std::vector<domain::ColumnDef>& columns) {
            std::ostringstream sql;
            sql << "UPDATE " << query::quoteTableIdentifier(tableName) << " SET ";
            for (std::size_t index = 0; index < columns.size(); ++index) {
                if (index > 0) {
                    sql << ", ";
                }
                sql << query::quoteColumnIdentifier(columns[index].key) << " = ?";
            }
            sql << " WHERE "
                << query::quoteColumnIdentifier(std::string{domain::kSsaNumberColumnKey}) << " = ?";
            return sql.str();
        }

        const std::string* rowValuePtr(const importing::SsaImportRow& row, const std::string& key) {
            const auto found = row.find(key);
            return found == row.end() ? nullptr : &found->second;
        }

        bool containsSsaNumberColumn(const std::vector<domain::ColumnDef>& columns) {
            return std::ranges::any_of(columns, [](const domain::ColumnDef& column) {
                return column.key == domain::kSsaNumberColumnKey;
            });
        }

        // Internal metadata like valores_originais: added to the table by the first real write,
        // never part of the visual catalog or of the schema a database is validated against.
        // Who owns each field of the stored row (slice 4); only this writer writes it.
        const domain::ColumnDef kFieldRanksColumn{"campos_rank", domain::ColumnType::Text, false};

        bool isSsaReferenceColumn(const std::string_view key) {
            return key == "derivada_de" || key.starts_with("numero_ssa_relacionada_");
        }

        void validateCanonicalColumns(const std::vector<domain::ColumnDef>& columns) {
            std::unordered_set<std::string_view> keys;
            keys.reserve(columns.size());
            for (const auto& column : columns) {
                if (!domain::ColumnCatalog::isCanonicalStorageKey(column.key) ||
                    !domain::ColumnCatalog::contains(column.key)) {
                    throw std::invalid_argument(
                        "sqlite import writer received an unknown or non-canonical column");
                }
                if (!keys.insert(column.key).second) {
                    throw std::invalid_argument("sqlite import writer received duplicate columns");
                }
            }
        }

        void validateIdentityColumns(const std::vector<domain::ColumnDef>& columns) {
            int identityColumns = 0;
            for (const auto& column : columns) {
                if (!isIdColumnKey(column.key)) {
                    continue;
                }
                ++identityColumns;
                if (column.type != domain::ColumnType::Integer) {
                    throw std::invalid_argument("sqlite import writer requires integer id column");
                }
            }
            if (identityColumns > 1) {
                throw std::invalid_argument("sqlite import writer received duplicate id columns");
            }
        }

        void validateWriterConfiguration(const std::string& tableName,
                                         const std::vector<domain::ColumnDef>& columns) {
            if (!isValidSqlIdentifier(tableName)) {
                throw std::invalid_argument("invalid sqlite import table name");
            }
            if (columns.empty()) {
                throw std::invalid_argument("sqlite import writer requires columns");
            }
            validateCanonicalColumns(columns);
            validateIdentityColumns(columns);
            if (!containsSsaNumberColumn(columns)) {
                throw std::invalid_argument("sqlite import writer requires " +
                                            std::string{domain::kSsaNumberColumnKey} + " column");
            }
        }

        void ensureSchemaTables(sqlite3* db, const std::string& tableName,
                                const std::vector<domain::ColumnDef>& columns,
                                const std::atomic_bool* busyCancellationObserved) {
            dropEmptyConsolidationJournal(db, busyCancellationObserved);
            SqliteActivityAnalyticsProjection::moveTablesOutOfMain(db, busyCancellationObserved);
            if (tableName == domain::ColumnCatalog::schemaTableName() &&
                !tableExists(db, tableName, busyCancellationObserved)) {
                createCanonicalSchema(db, busyCancellationObserved);
            }
            executeSqlScript(db, createTableSql(tableName, columns), busyCancellationObserved);
            ensureDerivedCountSummary(db, tableName, columns, busyCancellationObserved);
        }

        void bootstrapSchema(sqlite3* db, const std::string& tableName,
                             const std::vector<domain::ColumnDef>& columns,
                             const std::atomic_bool* busyCancellationObserved) {
            const bool resetLegacySchemaVersion =
                usesLegacySchemaVersion(db, busyCancellationObserved);
            const auto uniqueIndexName =
                "ux_" + tableName + "_" + std::string{domain::kSsaNumberColumnKey};
            ensureExactIndex(db, tableName, uniqueIndexName,
                             createUniqueSsaNumberIndexSql(tableName), busyCancellationObserved);
            ensureDirtyCanonicalLedger(db, tableName, columns, busyCancellationObserved);
            ensureStatusLastIndex(db, tableName, columns, busyCancellationObserved);
            // Older C++ builds added these; the shared schema indexes the same columns.
            for (const auto column : {"situacao", "setor_executor", "derivada_de",
                                      "semana_programada", "semana_executada"}) {
                executeSqlScript(db,
                                 "DROP INDEX IF EXISTS " +
                                     query::quoteTableIdentifier("idx_" + tableName + "_" + column),
                                 busyCancellationObserved);
            }
            if (resetLegacySchemaVersion) {
                executeSqlScript(db, "PRAGMA user_version = 0", busyCancellationObserved);
            }
        }

        // An imported integer must parse. A stored one carried over is never revalidated (P116:
        // the Python app wrote "2.5" or "-" before da8d1ea5): kept as it is and reported.
        void bindValue(SqliteStatement& statement, const int index, const domain::ColumnDef& column,
                       const std::string* value, const std::string* stored,
                       const std::string& number) {
            if (value == nullptr) {
                statement.bindNullOneBased(index);
                return;
            }
            if (value->empty() && column.type == domain::ColumnType::Integer) {
                statement.bindNullOneBased(index);
                return;
            }
            if (column.type == domain::ColumnType::Integer) {
                long long parsed = 0;
                if (domain::SsaImportPolicy::parseInteger(*value, parsed)) {
                    statement.bindInt64OneBased(index, parsed);
                    return;
                }
                if (stored == nullptr || *stored != *value) {
                    throw ports::OperationError("Falha ao validar valor numerico importado",
                                                "invalid integer value for column " + column.key);
                }
                qWarning().noquote() << QString::fromStdString(
                    "Import kept a stored value that is not an integer: ssa=" + number +
                    " field=" + column.key + " stored=\"" + *value + "\"");
            }
            statement.bindTextOneBased(index, *value);
        }

        bool normalizeDateValues(importing::SsaImportRow& row,
                                 const std::vector<domain::ColumnDef>& columns,
                                 const bool includeMetadata = true) {
            bool changed = false;
            for (const auto& column : columns) {
                const bool upsertDate = domain::SsaImportPolicy::isUpsertDateColumn(column.key);
                if (!upsertDate && (!includeMetadata || !domain::storesIsoDate(column.type))) {
                    continue;
                }
                const auto value = row.find(column.key);
                if (value == row.end() || value->second.empty()) {
                    continue;
                }
                const auto normalized =
                    upsertDate
                        ? domain::SsaImportPolicy::normalizeUpsertDate(value->second)
                        : domain::SsaImportPolicy::normalizeDateValue(column.type, value->second);
                if (upsertDate && normalized.empty()) {
                    row.erase(value);
                    changed = true;
                } else if (!normalized.empty() && normalized != value->second) {
                    value->second = normalized;
                    changed = true;
                }
            }
            return changed;
        }

        bool normalizeExistingDeviationCount(importing::SsaImportRow& row) {
            constexpr std::string_view key = "numero_desvios";
            const auto value = row.find(std::string{key});
            if (value == row.end() || value->second.empty()) {
                return false;
            }
            const auto canonical = domain::SsaImportPolicy::normalizeIntegerCount(value->second);
            if (!canonical) {
                return false; // a stored value is never revalidated: an invalid one stays as is
            }
            if (canonical->empty()) {
                row.erase(value);
                return true;
            }
            if (value->second == *canonical) {
                return false;
            }
            value->second = *canonical;
            return true;
        }

        std::size_t normalizeExistingSsaNumbers(sqlite3* db, const std::string& tableName,
                                                const std::vector<domain::ColumnDef>& columns,
                                                const std::stop_token& stopToken,
                                                const std::atomic_bool* busyCancellationObserved) {
            const auto numberColumn =
                query::quoteColumnIdentifier(std::string{domain::kSsaNumberColumnKey});
            std::vector<std::string> referenceColumns;
            std::string selectSql = "SELECT rowid, " + numberColumn;
            for (const auto& column : columns) {
                if (!isSsaReferenceColumn(column.key)) {
                    continue;
                }
                referenceColumns.push_back(column.key);
                selectSql += ", " + query::quoteColumnIdentifier(column.key);
            }
            // ORDER BY rowid: the cursor never revisits a row whose SSA number the update moves
            // inside the ledger index (a row kept in it by an invalid related SSA).
            selectSql += " FROM " + query::quoteTableIdentifier(tableName) + " WHERE " +
                         dirtyCanonicalPredicate(columns) + " ORDER BY rowid";
            executeSqlScript(db,
                             "CREATE TEMP TABLE ssa_import_normalized_numbers (normalized TEXT "
                             "PRIMARY KEY NOT NULL)",
                             busyCancellationObserved);
            SqliteStatement seen(
                db, "INSERT OR IGNORE INTO ssa_import_normalized_numbers(normalized) VALUES(?)",
                busyCancellationObserved);
            std::string normalizationSql = "UPDATE " + query::quoteTableIdentifier(tableName) +
                                           " SET " + numberColumn + " = ?";
            for (const auto& referenceColumn : referenceColumns) {
                const auto quoted = query::quoteColumnIdentifier(referenceColumn);
                normalizationSql.append(", ")
                    .append(quoted)
                    .append(" = CASE WHEN ")
                    .append(quoted)
                    .append(" IS NOT NULL THEN ? ELSE ")
                    .append(quoted)
                    .append(" END");
            }
            normalizationSql += " WHERE rowid = ?";
            SqliteStatement update(db, normalizationSql, busyCancellationObserved);
            SqliteStatement select(db, selectSql, busyCancellationObserved);
            std::size_t changedRows = 0;
            while (select.step()) {
                throwIfCanceled(stopToken);
                const auto rowId = select.columnInt64(0);
                const int numberStorageType = sqlite3_column_type(select.handle(), 1);
                const auto rawNumber = select.columnText(1);
                const auto normalizedNumber = domain::SsaImportPolicy::normalizeNumber(rawNumber);
                if (normalizedNumber.empty()) {
                    throw ports::OperationError("Falha ao validar identificadores SSA existentes",
                                                "invalid SSA number in existing database");
                }
                seen.bindTextOneBased(1, normalizedNumber);
                seen.executeAndReset();
                if (sqlite3_changes(db) == 0) {
                    throw ports::OperationError("Falha ao validar identificadores SSA existentes",
                                                "semantic SSA collision in existing database");
                }
                std::vector<std::string> rawReferences;
                std::vector<std::string> normalizedReferences;
                rawReferences.reserve(referenceColumns.size());
                normalizedReferences.reserve(referenceColumns.size());
                bool requiresStorageNormalization = numberStorageType != SQLITE_TEXT;
                for (std::size_t index = 0; index < referenceColumns.size(); ++index) {
                    const auto columnIndex = static_cast<int>(index + 2);
                    const int storageType = sqlite3_column_type(select.handle(), columnIndex);
                    auto raw = select.columnText(columnIndex);
                    const auto trimmed = domain::trimWhitespace(raw);
                    auto normalized = trimmed.empty()
                                          ? std::string{}
                                          : domain::SsaImportPolicy::normalizeNumber(raw);
                    if (!trimmed.empty() && normalized.empty()) {
                        // Python stores an invalid related SSA as text: keep it.
                        normalized = raw;
                    }
                    requiresStorageNormalization =
                        requiresStorageNormalization ||
                        (storageType != SQLITE_NULL && storageType != SQLITE_TEXT);
                    rawReferences.push_back(std::move(raw));
                    normalizedReferences.push_back(std::move(normalized));
                }
                if (!requiresStorageNormalization && rawNumber == normalizedNumber &&
                    rawReferences == normalizedReferences) {
                    continue;
                }
                int bindIndex = 1;
                update.bindTextOneBased(bindIndex++, normalizedNumber);
                for (const auto& normalizedReference : normalizedReferences) {
                    update.bindTextOneBased(bindIndex++, normalizedReference);
                }
                update.bindInt64OneBased(bindIndex, rowId);
                update.executeAndReset();
                changedRows += static_cast<std::size_t>(sqlite3_changes(db));
            }
            return changedRows;
        }

    } // namespace

    SqliteSsaImportWriter::SqliteSsaImportWriter(SqliteSsaImportWriterAccess,
                                                 std::filesystem::path databasePath,
                                                 std::vector<domain::ColumnDef> columns,
                                                 std::string tableName,
                                                 SynchronizationSignals synchronization)
        : databasePath_(std::move(databasePath)), columns_(std::move(columns)),
          tableName_(std::move(tableName)), synchronization_(std::move(synchronization)) {
        validateWriterConfiguration(tableName_, columns_);
        if (std::ranges::none_of(columns_, [](const domain::ColumnDef& column) {
                return column.key == "valores_originais";
            })) {
            columns_.push_back(*domain::ColumnCatalog::find("valores_originais"));
        }
    }

    void SqliteSsaImportWriter::createEmpty(const std::filesystem::path& databasePath,
                                            const std::vector<domain::ColumnDef>& columns,
                                            const std::string& tableName,
                                            const std::chrono::milliseconds sqliteBusyWait) {
        validateWriterConfiguration(tableName, columns);
        const auto parentDirectory = databasePath.parent_path();
        if (!parentDirectory.empty()) {
            std::error_code error;
            std::filesystem::create_directories(parentDirectory, error);
            if (error) {
                throw std::runtime_error("cannot create sqlite database directory: " +
                                         error.message());
            }
        }
        SqliteConnection connection(databasePath, SqliteOpenMode::ReadWriteCreate, sqliteBusyWait);
        SqliteActivityAnalyticsProjection::attachSidecar(connection.handle());
        SqliteWriteTransaction transaction(connection.handle());
        ensureSchemaTables(connection.handle(), tableName, columns, nullptr);
        bootstrapSchema(connection.handle(), tableName, columns, nullptr);
        transaction.commit();
    }

    struct SqliteSsaImportWriter::WriteSession::Storage final {
        enum class State {
            Active,
            Committed,
            RolledBack,
        };

        // Session counters and cross-file duplicate ledger observed when the current
        // file savepoint opened. Restored verbatim when that file is rolled back.
        enum class RowCategory : std::uint8_t { Unchanged, Verified, Updated, Inserted };

        struct FileScopeState {
            importing::SsaImportWriteSummary summary;
            // Category of each number before this file touched it; nullopt = first touch.
            std::vector<std::pair<std::string, std::optional<RowCategory>>> touched;
        };

        Storage(const std::filesystem::path& databasePath,
                const std::vector<domain::ColumnDef>& configuredColumns, std::string tableName,
                std::shared_ptr<SqliteSynchronizationSemaphore> busyEnteredSignal,
                const bool replaceAll, std::stop_token stopToken,
                const std::chrono::milliseconds sqliteBusyWait)
            : busyEntered(std::move(busyEnteredSignal)),
              connection(databasePath, SqliteOpenMode::ReadWriteCreate, sqliteBusyWait),
              busy(connection.handle(), stopToken, sqliteBusyWait, busyEntered.get()),
              progress(connection.handle(), stopToken), stopToken(std::move(stopToken)),
              columns(configuredColumns), tableName(std::move(tableName)) {
            auto* db = connection.handle();
            SqliteActivityAnalyticsProjection::attachSidecar(db, busy.cancellationObserved());
            SqliteImportRegistry::attach(db, busy.cancellationObserved());
            transaction = std::make_unique<SqliteWriteTransaction>(db, busy.cancellationObserved());
            try {
                std::erase_if(columns, [](const domain::ColumnDef& column) {
                    return column.key == "valores_originais" || column.key == kFieldRanksColumn.key;
                });
                ensureSchemaTables(db, this->tableName, columns, busy.cancellationObserved());
                bool normalizedExistingRows = false;
                if (replaceAll && this->tableName == domain::ColumnCatalog::schemaTableName()) {
                    recreateCanonicalSchema(db, busy.cancellationObserved());
                } else if (replaceAll) {
                    dropLegacySsaNumberIndex(db, this->tableName, busy.cancellationObserved());
                    executeSqlScript(db,
                                     "DELETE FROM " + query::quoteTableIdentifier(this->tableName),
                                     busy.cancellationObserved());
                } else {
                    if (normalizeExistingSsaNumbersIfNeeded(db, this->tableName, columns,
                                                            busy.cancellationObserved())) {
                        const auto normalizedRows = normalizeExistingSsaNumbers(
                            db, this->tableName, columns, this->stopToken,
                            busy.cancellationObserved());
                        summary.rowsWritten += normalizedRows;
                        summary.rowsUpdated += normalizedRows;
                        normalizedExistingRows = true;
                    }
                }
                bootstrapSchema(db, this->tableName, columns, busy.cancellationObserved());
                importGeneration =
                    SqliteImportRegistry::prepare(db, replaceAll, busy.cancellationObserved());
                migrateSsaSourceValues(db, busy.cancellationObserved());
                if (replaceAll || normalizedExistingRows) {
                    if (replaceAll) {
                        dropLegacyDirtyCanonicalIndexes(db, this->tableName,
                                                        busy.cancellationObserved());
                    }
                }
                // A related SSA kept as invalid text legitimately stays in the ledger index; the
                // full predicate stays in the query so INDEXED BY still matches that index.
                const auto dirtyPredicate = "(" + dirtyCanonicalPredicate(columns) + ") AND (" +
                                            dirtyCanonicalPredicate(columns, false) + ")";
                if (dirtyCanonicalLedgerHasRows(db, this->tableName, dirtyPredicate,
                                                busy.cancellationObserved())) {
                    throw ports::OperationError(
                        "Falha ao validar identificadores SSA existentes",
                        "dirty canonical ledger still contains rows after normalization");
                }
                prepareStatements();
            } catch (...) {
                rollback();
                throw;
            }
        }

        ~Storage() {
            if (transaction == nullptr || !transaction->active()) {
                return;
            }
            progress.disable();
            busy.disable();
            try {
                transaction->rollback();
            } catch (const ports::OperationError& error) {
                qWarning().noquote() << "sqlite import rollback failed:"
                                     << QString::fromStdString(error.diagnostic());
            } catch (const std::exception& error) {
                qWarning().noquote() << "sqlite import rollback failed:" << error.what();
            }
        }

        void prepareStatements() {
            auto* db = connection.handle();
            SqliteStatement info(
                db, "PRAGMA table_info(" + query::quoteTableIdentifier(tableName) + ")",
                busy.cancellationObserved());
            hasOriginals = false;
            hasFieldRanks = false;
            while (info.step()) {
                hasOriginals = hasOriginals || info.columnText(1) == "valores_originais";
                hasFieldRanks = hasFieldRanks || info.columnText(1) == kFieldRanksColumn.key;
            }
            std::erase_if(columns, [](const domain::ColumnDef& column) {
                return column.key == "valores_originais" || column.key == kFieldRanksColumn.key;
            });
            if (hasOriginals) {
                columns.push_back(*domain::ColumnCatalog::find("valores_originais"));
            }
            if (hasFieldRanks) {
                columns.push_back(kFieldRanksColumn);
            }
            insert = std::make_unique<SqliteStatement>(db, insertSql(tableName, columns),
                                                       busy.cancellationObserved());
            selectExisting = std::make_unique<SqliteStatement>(
                db, selectExistingSql(tableName, columns), busy.cancellationObserved());
            update = std::make_unique<SqliteStatement>(db, updateSql(tableName, columns),
                                                       busy.cancellationObserved());
        }

        void beginFileScope() {
            if (state != State::Active) {
                throw std::logic_error("sqlite import session is closed");
            }
            if (fileScope) {
                throw std::logic_error("sqlite import file scope is already open");
            }
            throwIfCanceled(stopToken);
            executeSqlScript(connection.handle(), "SAVEPOINT " + std::string{kFileSavepoint},
                             busy.cancellationObserved());
            fileScope = FileScopeState{summary, {}};
        }

        void commitFileScope() {
            if (!fileScope) {
                return;
            }
            fileScope.reset();
            if (state != State::Active) {
                return;
            }
            executeSqlScript(connection.handle(), "RELEASE " + std::string{kFileSavepoint},
                             busy.cancellationObserved());
        }

        void rollbackFileScope() {
            if (!fileScope) {
                return;
            }
            const auto scope = std::move(*fileScope);
            fileScope.reset();
            // Reverse order: a number touched twice in the file ends at its pre-file category.
            for (auto touched = scope.touched.rbegin(); touched != scope.touched.rend();
                 ++touched) {
                if (touched->second) {
                    seenImportedNumbers[touched->first] = *touched->second;
                } else {
                    seenImportedNumbers.erase(touched->first);
                }
            }
            summary = scope.summary;
            if (state != State::Active) {
                return;
            }
            executeSqlScript(connection.handle(), "ROLLBACK TO " + std::string{kFileSavepoint},
                             busy.cancellationObserved());
            executeSqlScript(connection.handle(), "RELEASE " + std::string{kFileSavepoint},
                             busy.cancellationObserved());
            // Rolling back the file may also have removed its lazily added column.
            prepareStatements();
        }

        [[nodiscard]] importing::SsaImportBatchWriteSummary
        write(const importing::ResolvedSsaImportRows& rows,
              const importing::SsaImportWriteSummary& batchSummary,
              const SqliteSsaImportWriter::WriteProgress& rowsProgress) {
            if (state != State::Active) {
                throw std::logic_error("sqlite import session is closed");
            }
            throwIfCanceled(stopToken);
            summary.files += batchSummary.files;
            summary.skippedRows += batchSummary.skippedRows;
            summary.duplicateRows += rows.duplicateRows;
            summary.conflictRows += rows.conflictRows;
            summary.discardedRepeatRows += rows.discardedRepeatRows;
            importing::SsaImportBatchWriteSummary result;
            result.duplicateRows = rows.duplicateRows;
            result.conflictRows = rows.conflictRows;
            const auto ssaNumberKey = std::string{domain::kSsaNumberColumnKey};

            static const importing::SsaImportRow kNoOpenRow; // also "no terminal row"
            const auto totalRows = rows.rows.size();
            const auto reportEvery =
                (std::max)(std::size_t{1},
                           (totalRows + kWriteProgressReports - 1) / kWriteProgressReports);
            for (std::size_t index = 0; index < totalRows; ++index) {
                throwIfCanceled(stopToken);
                // Reported before the row: an unchanged row leaves the loop body early.
                if (rowsProgress && index > 0 && index % reportEvery == 0) {
                    rowsProgress(index, totalRows);
                }
                const auto& row = rows.rows[index];
                // Rows built without a resolver carry no source or newest open row.
                const auto source = index < rows.sources.size() ? rows.sources[index] : 0;
                const auto& newestOpen =
                    index < rows.newestOpen.size() ? rows.newestOpen[index] : kNoOpenRow;
                auto normalizedRow = row;
                // Normalize direct writer inputs too, without changing C4 metadata spelling.
                normalizeDateValues(normalizedRow, columns, false);
                importing::requireValidImportedRow(normalizedRow);
                const auto& number = normalizedRow.at(ssaNumberKey);
                const auto [seen, firstTouch] =
                    seenImportedNumbers.try_emplace(number, RowCategory::Unchanged);
                if (!firstTouch) {
                    // Rows the resolver already folded are unique, so a repeat here was not
                    // folded: the later row overwrites the earlier one.
                    ++summary.duplicateRows;
                    ++summary.discardedRepeatRows;
                    ++result.duplicateRows;
                } else if (fileScope) {
                    fileScope->touched.emplace_back(number, std::nullopt);
                }
                selectExisting->bindTextOneBased(1, number);
                domain::SsaImportPolicy::Values existing;
                if (selectExisting->step()) {
                    for (int column = 0; column < selectExisting->columnCount(); ++column) {
                        if (sqlite3_column_type(selectExisting->handle(), column) != SQLITE_NULL) {
                            existing.emplace(selectExisting->columnName(column),
                                             selectExisting->columnText(column));
                        }
                    }
                }
                selectExisting->resetAndClearBindings();
                // A stored row that never had a rank (written before slice 4) or whose rank no
                // longer describes its content (another program changed it) is one observation:
                // every field owned by the row's own precedence, as it was merged until now;
                // only a full rescan rebuilds the per-field ranks. A damaged rank text is not
                // trusted at all: the import is refused and the whole run rolls back.
                domain::FieldOwners existingOwners;
                if (!existing.empty()) {
                    const auto ranks = existing.find(std::string{kFieldRanksColumn.key});
                    bool stale = false;
                    if (ranks != existing.end()) {
                        if (const auto decoded =
                                domain::SsaFieldRanks::decode(ranks->second, existing, &stale)) {
                            existingOwners = *decoded;
                        } else if (!stale) {
                            throw ports::OperationError(
                                "Importacao incremental recusada: a ordem dos campos de uma SSA "
                                "guardada esta danificada; faca o rescan completo",
                                "stored campos_rank of SSA " + number +
                                    " is malformed; run a full rescan");
                        }
                    }
                    if (ranks == existing.end() || stale) {
                        existingOwners = domain::SsaFieldRanks::ownersOfRow(existing);
                    }
                }
                existing.erase(std::string{kFieldRanksColumn.key});
                // Empty or padded text must be normalized before comparing merge content.
                domain::SsaImportPolicy::dropNullValues(existing);
                const bool normalizedExistingDates = normalizeDateValues(existing, columns);
                const bool normalizedExistingDeviation = normalizeExistingDeviationCount(existing);

                // Rows built without a resolver carry no owners: the row is one observation. A
                // field the resolver did not name (never expected) is owned by the row itself.
                auto incomingOwners = index < rows.fieldOwners.size() ? rows.fieldOwners[index]
                                                                      : domain::FieldOwners{};
                incomingOwners.merge(domain::SsaFieldRanks::ownersOfRow(normalizedRow));
                auto ranked = existing.empty()
                                  ? domain::SsaRankedMerge::Result{domain::SsaImportPolicy::merge(
                                                                       existing, normalizedRow),
                                                                   incomingOwners, true}
                                  : domain::SsaRankedMerge::merge(existing, existingOwners,
                                                                  normalizedRow, incomingOwners);
                auto& merged = ranked.merge;
                // Only an owner moved (the same value from a newer file): written, counted as
                // verified, never as an update of the business data.
                merged.metadataOnly =
                    merged.metadataOnly || (!merged.changed && ranked.rankChanged);
                if (merged.conflict || merged.repeatDiscarded) {
                    qWarning().noquote() << QString::fromStdString(
                        domain::SsaImportPolicy::describeConflict(existing, normalizedRow, merged));
                }
                // One warning per scope: the rows of the run among themselves, the newest open
                // row of the run against a stored terminal row, and a stored open row against
                // the terminal row of the run. The SSA is counted and named once, with the
                // situation it ends the write with: a newer terminal row may decide another one.
                // The resolver already logged the first pair, before the database was read. A
                // stored row that is a row of the run (its file imported again) makes the same
                // pair, and the same line is not logged twice.
                const auto& oldestTerminal =
                    index < rows.oldestTerminal.size() ? rows.oldestTerminal[index] : kNoOpenRow;
                bool openAfterTerminalNamed = false;
                std::string loggedPair;
                const auto warnOpenAfterTerminal = [&](const importing::SsaImportRow& open,
                                                       const importing::SsaImportRow& terminal,
                                                       const bool alreadyLogged = false) {
                    if (!domain::SsaImportPolicy::isOpenAfterTerminal(open, terminal)) {
                        return;
                    }
                    auto pair = domain::SsaImportPolicy::describeConflict(
                        terminal, open, {.openAfterTerminal = true});
                    if (!alreadyLogged && pair != loggedPair) {
                        qWarning().noquote() << QString::fromStdString(pair);
                    }
                    loggedPair = std::move(pair);
                    if (!std::exchange(openAfterTerminalNamed, true)) {
                        ++summary.openAfterTerminalRows;
                        summary.openAfterTerminalSsas.push_back(number);
                        importing::addOpenAfterTerminal(summary.openAfterTerminalExamples, open,
                                                        terminal, merged.values);
                    }
                };
                warnOpenAfterTerminal(newestOpen, oldestTerminal, true);
                warnOpenAfterTerminal(newestOpen.empty() ? normalizedRow : newestOpen, existing);
                warnOpenAfterTerminal(existing,
                                      oldestTerminal.empty() ? normalizedRow : oldestTerminal);
                // P85: no early return here. merge() never sets `conflict` (equal precedence is
                // resolved by content), and a return inside this loop would let the workflow
                // commit the SSAs written so far and silently skip the rest of the run.
                if (!existing.empty() && !merged.changed && !ranked.rankChanged &&
                    !normalizedExistingDates && !normalizedExistingDeviation) {
                    countRow(number, seen->second, firstTouch, RowCategory::Unchanged, result);
                    ++categoryCounter(result.bySource[source], RowCategory::Unchanged);
                    continue;
                }
                // Stored values carried over from the database are trimmed too, never revalidated.
                domain::SsaImportPolicy::dropNullValues(merged.values);
                auto originals = domain::SsaImportPolicy::originalValues(merged.values);
                std::erase_if(originals, [&](const auto& entry) {
                    return std::ranges::none_of(columns, [&](const domain::ColumnDef& column) {
                        return column.key == entry.first;
                    });
                });
                domain::SsaImportPolicy::setOriginalValues(merged.values, originals);
                bool addedColumn = false;
                if (!hasOriginals && !originals.empty()) {
                    executeSqlScript(connection.handle(),
                                     "ALTER TABLE " + query::quoteTableIdentifier(tableName) +
                                         " ADD COLUMN valores_originais TEXT",
                                     busy.cancellationObserved());
                    addedColumn = true;
                }
                if (!hasFieldRanks) {
                    executeSqlScript(connection.handle(),
                                     "ALTER TABLE " + query::quoteTableIdentifier(tableName) +
                                         " ADD COLUMN " + std::string{kFieldRanksColumn.key} +
                                         " TEXT",
                                     busy.cancellationObserved());
                    addedColumn = true;
                }
                if (addedColumn) {
                    prepareStatements();
                }
                // The rank covers what is stored: the configured columns and their originals.
                domain::SsaImportPolicy::Values stored;
                for (const auto& column : columns) {
                    if (const auto value = merged.values.find(column.key);
                        value != merged.values.end()) {
                        stored.emplace(*value);
                    }
                }
                merged.values[std::string{kFieldRanksColumn.key}] =
                    domain::SsaFieldRanks::encode(ranked.owners, stored);
                auto& statement = existing.empty() ? *insert : *update;
                int bindIndex = 1;
                for (const auto& column : columns) {
                    // Only a value the new sheet does not bring is carried over from the stored
                    // row; one the sheet brings is checked even when it equals the stored text.
                    const auto* carried = rowValuePtr(normalizedRow, column.key) == nullptr
                                              ? rowValuePtr(existing, column.key)
                                              : nullptr;
                    bindValue(statement, bindIndex, column, rowValuePtr(merged.values, column.key),
                              carried, number);
                    ++bindIndex;
                }
                if (!existing.empty()) {
                    update->bindTextOneBased(bindIndex, number);
                }
                statement.executeAndReset();
                ++summary.rowsWritten;
                ++result.rowsWritten;
                const auto category = existing.empty() ? RowCategory::Inserted
                                      : merged.metadataOnly && !normalizedExistingDates &&
                                              !normalizedExistingDeviation
                                          ? RowCategory::Verified
                                          : RowCategory::Updated;
                countRow(number, seen->second, firstTouch, category, result);
                ++categoryCounter(result.bySource[source], category);
            }
            if (rowsProgress && totalRows > 0) {
                rowsProgress(totalRows, totalRows);
            }
            return result;
        }

        [[nodiscard]] importing::SsaImportWriteSummary finish() {
            if (state == State::RolledBack) {
                throw std::logic_error("sqlite import session was rolled back");
            }
            if (fileScope) {
                throw std::logic_error("sqlite import file scope is still open");
            }
            throwIfCanceled(stopToken);
            if (state == State::Active) {
                transaction->commit();
                state = State::Committed;
            }
            return summary;
        }

        [[nodiscard]] importing::SsaImportWriteSummary
        finishWithAnalytics(const int observedIsoYearWeek, std::string observedDate) {
            if (state != State::Active) {
                throw std::logic_error("sqlite import session is closed");
            }
            const auto fingerprint = SqliteActivityAnalyticsProjection::canonicalSourceFingerprint(
                connection.handle(), tableName, stopToken, busy.cancellationObserved());
            const ActivityAnalyticsCaptureContext context{
                .observedIsoYearWeek = observedIsoYearWeek,
                .observedDate = std::move(observedDate),
                .sourceRevision = fingerprint,
                .sourceFingerprint = fingerprint,
            };
            static_cast<void>(SqliteActivityAnalyticsProjection::capture(
                connection.handle(), tableName, context, stopToken, busy.cancellationObserved()));
            return finish();
        }

        void recordConsolidation(const std::vector<importing::ImportConsolidationMove>& moves) {
            if (state != State::Active) {
                throw std::logic_error("sqlite import session is closed");
            }
            throwIfCanceled(stopToken);
            if (moves.empty()) {
                return;
            }
            ensureConsolidationJournalSchema(connection.handle(), busy.cancellationObserved());
            SqliteStatement insertJournal(
                connection.handle(),
                "INSERT INTO " + std::string{kConsolidationJournalTable} +
                    "(source, destination, has_valid_rows, source_identity, source_size) "
                    "VALUES(?, ?, ?, ?, ?)",
                busy.cancellationObserved());
            for (const auto& move : moves) {
                throwIfCanceled(stopToken);
                const auto source = std::filesystem::absolute(move.source).lexically_normal();
                const auto destination =
                    std::filesystem::absolute(move.destination).lexically_normal();
                if (source.empty() || destination.empty()) {
                    throw std::invalid_argument("consolidation journal paths cannot be empty");
                }
                insertJournal.bindTextOneBased(1, qt::toUtf8(source));
                insertJournal.bindTextOneBased(2, qt::toUtf8(destination));
                insertJournal.bindInt64OneBased(3, move.hasValidRows ? 1 : 0);
                std::error_code identityError;
                const auto observed = importing::inspectFileIdentity(source, identityError);
                if (!observed) {
                    throw std::runtime_error("cannot inspect consolidation source identity: " +
                                             identityError.message());
                }
                if ((!move.sourceIdentity.empty() && move.sourceIdentity != observed->value) ||
                    (move.sourceSize && *move.sourceSize != observed->size)) {
                    throw std::runtime_error("consolidation source changed before journal commit");
                }
                insertJournal.bindTextOneBased(4, observed->value);
                insertJournal.bindInt64OneBased(5, static_cast<std::int64_t>(observed->size));
                insertJournal.executeAndReset();
            }
        }

        void rollback() {
            if (state != State::Active) {
                return;
            }
            state = State::RolledBack;
            fileScope.reset();
            if (transaction == nullptr || !transaction->active()) {
                return;
            }
            progress.disable();
            busy.disable();
            transaction->rollback();
        }

        std::shared_ptr<SqliteSynchronizationSemaphore> busyEntered;
        SqliteConnection connection;
        SqliteBusyHandler busy;
        SqliteProgressHandler progress;
        std::stop_token stopToken;
        std::unique_ptr<SqliteWriteTransaction> transaction;
        std::vector<domain::ColumnDef> columns;
        bool hasOriginals = false;
        bool hasFieldRanks = false;
        std::string tableName;
        std::unique_ptr<SqliteStatement> insert;
        std::unique_ptr<SqliteStatement> selectExisting;
        std::unique_ptr<SqliteStatement> update;
        // Python parity: one final category per distinct SSA per run, against the database
        // before the run. A repeated SSA only upgrades its category; writes stay raw.
        template <typename Summary>
        static std::size_t& categoryCounter(Summary& summary, const RowCategory category) {
            switch (category) {
            case RowCategory::Unchanged:
                return summary.rowsUnchanged;
            case RowCategory::Verified:
                return summary.rowsVerified;
            case RowCategory::Updated:
                return summary.rowsUpdated;
            case RowCategory::Inserted:
                return summary.rowsInserted;
            }
            return summary.rowsUnchanged;
        }

        void countRow(const std::string& number, RowCategory& sessionCategory,
                      const bool firstTouch, const RowCategory category,
                      importing::SsaImportBatchWriteSummary& result) {
            if (firstTouch) {
                sessionCategory = category;
            } else if (category <= sessionCategory) {
                return; // a repeat that adds nothing: already counted as a duplicate row
            } else {
                if (fileScope) {
                    fileScope->touched.emplace_back(number, sessionCategory);
                }
                --categoryCounter(summary, sessionCategory);
                sessionCategory = category;
            }
            ++categoryCounter(summary, category);
            ++categoryCounter(result, category);
        }

        std::unordered_map<std::string, RowCategory> seenImportedNumbers;
        std::string importGeneration; // P103: stamped on main and the import database
        importing::SsaImportWriteSummary summary;
        std::optional<FileScopeState> fileScope;
        State state = State::Active;
    };

    SqliteSsaImportWriter::WriteSession::WriteSession(std::unique_ptr<Storage> storage)
        : storage_(std::move(storage)) {}

    SqliteSsaImportWriter::WriteSession::~WriteSession() = default;

    SqliteSsaImportWriter::WriteSession::WriteSession(WriteSession&&) noexcept = default;

    SqliteSsaImportWriter::WriteSession&
    SqliteSsaImportWriter::WriteSession::operator=(WriteSession&&) noexcept = default;

    importing::SsaImportBatchWriteSummary SqliteSsaImportWriter::WriteSession::write(
        const importing::ResolvedSsaImportRows& rows, const std::size_t fileCount,
        const std::size_t skippedRows, const WriteProgress& progress) {
        const importing::SsaImportWriteSummary batchSummary{.files = fileCount,
                                                            .skippedRows = skippedRows};
        return storage_->write(rows, batchSummary, progress);
    }

    void SqliteSsaImportWriter::WriteSession::writeEventRecords(
        const domain::SsaEventRecordSet& events) {
        if (storage_->state != Storage::State::Active) {
            throw std::logic_error("sqlite import session is closed");
        }
        persistSsaEventRecords(storage_->connection.handle(), events, storage_->stopToken,
                               storage_->busy.cancellationObserved());
    }

    void SqliteSsaImportWriter::WriteSession::writeSourceValues(
        const domain::SsaSourceValueSet& values) {
        if (storage_->state != Storage::State::Active) {
            throw std::logic_error("sqlite import session is closed");
        }
        persistSsaSourceValues(storage_->connection.handle(), values, storage_->stopToken,
                               storage_->busy.cancellationObserved());
        SqliteImportRegistry::persist(storage_->connection.handle(), values,
                                      storage_->importGeneration, storage_->stopToken,
                                      storage_->busy.cancellationObserved());
    }

    void SqliteSsaImportWriter::WriteSession::beginFile() {
        storage_->beginFileScope();
    }

    void SqliteSsaImportWriter::WriteSession::commitFile() {
        storage_->commitFileScope();
    }

    void SqliteSsaImportWriter::WriteSession::rollbackFile() {
        storage_->rollbackFileScope();
    }

    void SqliteSsaImportWriter::WriteSession::recordConsolidation(
        const std::vector<importing::ImportConsolidationMove>& moves) {
        storage_->recordConsolidation(moves);
    }

    importing::SsaImportWriteSummary SqliteSsaImportWriter::WriteSession::finish() {
        return storage_->finish();
    }

    importing::SsaImportWriteSummary
    SqliteSsaImportWriter::WriteSession::finishWithAnalytics(const int observedIsoYearWeek,
                                                             std::string observedDate) {
        return storage_->finishWithAnalytics(observedIsoYearWeek, std::move(observedDate));
    }

    void SqliteSsaImportWriter::WriteSession::rollback() {
        storage_->rollback();
    }

    importing::SsaImportWriteSummary
    SqliteSsaImportWriter::write(const importing::ResolvedSsaImportRows& rows,
                                 const std::size_t fileCount, const std::size_t skippedRows,
                                 const bool replaceAll, std::stop_token stopToken) const {
        auto session = startSession(replaceAll, std::move(stopToken));
        if (session.write(rows, fileCount, skippedRows).conflictRows > 0) {
            session.rollback();
            throw ports::OperationError("SSA import was rejected",
                                        ports::import_reason::kDuplicateConflict);
        }
        return session.finish();
    }

    SqliteSsaImportWriter::WriteSession
    SqliteSsaImportWriter::startSession(const bool replaceAll, std::stop_token stopToken,
                                        const std::chrono::milliseconds sqliteBusyWait) const {
        throwIfCanceled(stopToken);
        return WriteSession{std::make_unique<WriteSession::Storage>(
            databasePath_, columns_, tableName_, synchronization_.busyEntered, replaceAll,
            std::move(stopToken), sqliteBusyWait)};
    }

    std::vector<importing::ImportConsolidationMove> SqliteSsaImportWriter::pendingConsolidation(
        const std::stop_token& stopToken, const std::chrono::milliseconds sqliteBusyWait) const {
        throwIfCanceled(stopToken);
        std::error_code error;
        const bool databaseExists = std::filesystem::exists(databasePath_, error);
        if (error) {
            throw std::runtime_error("cannot inspect sqlite database: " + error.message());
        }
        if (!databaseExists) {
            return {};
        }
        // Read-write although it only reads: this is the first access of a rescan or import,
        // and after a writer died before COMMIT only a read-write connection can roll the hot
        // journal back (a read-only one fails with SQLITE_READONLY_ROLLBACK every time).
        SqliteConnection connection(databasePath_, SqliteOpenMode::ReadWrite, sqliteBusyWait);
        SqliteBusyHandler busy(connection.handle(), stopToken, sqliteBusyWait,
                               synchronization_.busyEntered.get());
        SqliteProgressHandler progress(connection.handle(), stopToken);
        SqliteReadTransaction transaction(connection.handle(), stopToken,
                                          busy.cancellationObserved());
        static_cast<void>(
            usesLegacySchemaVersion(connection.handle(), busy.cancellationObserved()));
        if (!tableExists(connection.handle(), std::string{kConsolidationJournalTable},
                         busy.cancellationObserved())) {
            return {};
        }
        const auto identityExpression =
            consolidationJournalHasColumn(connection.handle(), "source_identity",
                                          busy.cancellationObserved())
                ? "source_identity"
                : "NULL";
        const auto sizeExpression =
            consolidationJournalHasColumn(connection.handle(), "source_size",
                                          busy.cancellationObserved())
                ? "source_size"
                : "NULL";
        SqliteStatement select(connection.handle(),
                               "SELECT source, destination, has_valid_rows, " +
                                   std::string{identityExpression} + ", " +
                                   std::string{sizeExpression} + " FROM " +
                                   std::string{kConsolidationJournalTable} + " ORDER BY source",
                               busy.cancellationObserved());
        std::vector<importing::ImportConsolidationMove> pending;
        while (select.step()) {
            throwIfCanceled(stopToken);
            std::optional<std::uintmax_t> sourceSize;
            if (sqlite3_column_type(select.handle(), 4) != SQLITE_NULL) {
                sourceSize = static_cast<std::uintmax_t>(select.columnInt64(4));
            }
            pending.push_back({journalPath(select.columnText(0)), journalPath(select.columnText(1)),
                               select.columnInt64(2) != 0, select.columnText(3), sourceSize});
        }
        transaction.commit();
        return pending;
    }

    void SqliteSsaImportWriter::completeConsolidation(
        const std::vector<importing::ImportConsolidationMove>& moves,
        const std::chrono::milliseconds sqliteBusyWait) const {
        if (moves.empty()) {
            return;
        }
        SqliteConnection connection(databasePath_, SqliteOpenMode::ReadWrite, sqliteBusyWait);
        SqliteBusyHandler busy(connection.handle(), {}, sqliteBusyWait,
                               synchronization_.busyEntered.get());
        SqliteWriteTransaction transaction(connection.handle(), busy.cancellationObserved());
        static_cast<void>(
            usesLegacySchemaVersion(connection.handle(), busy.cancellationObserved()));
        ensureConsolidationJournalSchema(connection.handle(), busy.cancellationObserved());
        SqliteStatement erase(connection.handle(),
                              "DELETE FROM " + std::string{kConsolidationJournalTable} +
#ifdef _WIN32
                                  " WHERE replace(source, '/', '\\')="
                                  "replace(?, '/', '\\') AND replace(destination, '/', '\\')="
                                  "replace(?, '/', '\\') AND source_identity IS ? "
#else
                                  " WHERE source=? AND destination=? AND source_identity IS ? "
#endif
                                  "AND source_size IS ?",
                              busy.cancellationObserved());
        for (const auto& move : moves) {
            erase.bindTextOneBased(
                1, qt::toUtf8(std::filesystem::absolute(move.source).lexically_normal()));
            erase.bindTextOneBased(
                2, qt::toUtf8(std::filesystem::absolute(move.destination).lexically_normal()));
            if (move.sourceIdentity.empty()) {
                erase.bindNullOneBased(3);
            } else {
                erase.bindTextOneBased(3, move.sourceIdentity);
            }
            if (move.sourceSize) {
                erase.bindInt64OneBased(4, static_cast<std::int64_t>(*move.sourceSize));
            } else {
                erase.bindNullOneBased(4);
            }
            erase.executeAndReset();
            if (sqlite3_changes(connection.handle()) != 1) {
                throw ports::OperationError("Falha ao concluir a consolidacao da importacao",
                                            "consolidation journal entry was not removed");
            }
        }
        dropEmptyConsolidationJournal(connection.handle(), busy.cancellationObserved());
        transaction.commit();
    }

} // namespace ssa::infra::sqlite
