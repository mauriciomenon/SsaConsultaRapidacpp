// Implementation of the source value writer: file, header and value upserts, the situation
// days and the migration from the main database.

#include "infra/sqlite/SqliteSsaSourceValueWriter.h"

#include "domain/SsaTimeline.h"
#include "infra/sqlite/SqliteConnection.h"
#include "infra/sqlite/SqliteProgressHandler.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QString>

#include <functional>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace ssa::infra::sqlite {

    namespace {

        // Contract: docs/contracts/sqlite-schema.md, "Valores de origem no banco de importacao".
        // The values live in the import database (P103 step 3); the situation days stay in main
        // because the timeline reads them.
        constexpr const char* kSourceValuesDdl = R"(
CREATE TABLE IF NOT EXISTS import_db.source_files (
    file_id INTEGER PRIMARY KEY,
    file_sha256 TEXT NOT NULL,
    sheet TEXT NOT NULL,
    file_timestamp TEXT NOT NULL,
    file_name TEXT NOT NULL,
    headers_json TEXT NOT NULL,
    UNIQUE (file_sha256, sheet, file_timestamp)
);
CREATE TABLE IF NOT EXISTS import_db.source_headers (
    header_id INTEGER PRIMARY KEY,
    column_key TEXT NOT NULL,
    source_header TEXT NOT NULL,
    header_context TEXT NOT NULL,
    header_occurrence INTEGER NOT NULL,
    UNIQUE (column_key, source_header, header_context, header_occurrence)
);
CREATE TABLE IF NOT EXISTS import_db.source_values (
    numero_ssa TEXT NOT NULL,
    header_id INTEGER NOT NULL,
    value TEXT NOT NULL,
    first_file_id INTEGER NOT NULL,
    first_row INTEGER NOT NULL,
    last_file_id INTEGER NOT NULL,
    last_row INTEGER NOT NULL,
    PRIMARY KEY (numero_ssa, header_id, value)
) WITHOUT ROWID;
CREATE TABLE IF NOT EXISTS main.ssa_situacao_observations (
    numero_ssa TEXT NOT NULL,
    observed_at TEXT NOT NULL,
    situacao TEXT NOT NULL,
    entered_at TEXT,
    PRIMARY KEY (numero_ssa, observed_at, situacao)
) WITHOUT ROWID)";

        // One row per day a workbook showed the SSA in a state: a return to an earlier state
        // (AMP > SEE > AMP) survives here, while source_values keeps one span per value.
        // P1: entered_at is the "Tempo Total / Desde" of the same report row. A row seen again
        // (rescan) fills it when missing; two rows of one day keep the earliest, in any order.
        constexpr const char* kUpsertSituacao = R"(
INSERT INTO main.ssa_situacao_observations (numero_ssa, observed_at, situacao, entered_at)
VALUES (?, ?, ?, ?)
ON CONFLICT (numero_ssa, observed_at, situacao) DO UPDATE SET entered_at = excluded.entered_at
WHERE excluded.entered_at IS NOT NULL AND (entered_at IS NULL OR excluded.entered_at < entered_at))";

        // "dd/MM/yyyy HH:mm:ss" of the report as "yyyy-MM-dd HH:mm:ss" (the observed_at form);
        // empty, stored as NULL, when the cell does not have that shape.
        std::string entryTime(const std::string& desde) {
            auto key = domain::timelineSortKey(desde);
            // Same rule as the Python app: every date and time position must hold a digit.
            for (const auto position : {0, 1, 2, 3, 5, 6, 8, 9, 11, 12, 14, 15, 17, 18}) {
                if (key.empty() || key[position] < '0' || key[position] > '9') {
                    return {};
                }
            }
            key[10] = ' ';
            return key;
        }

        // P1: databases written before 2026-11-24 have the table without entered_at.
        void addEnteredAtColumn(sqlite3* db, const std::atomic_bool* busyCancellationObserved) {
            {
                SqliteStatement column(
                    db,
                    "SELECT 1 FROM pragma_table_info('ssa_situacao_observations', "
                    "'main') WHERE name = 'entered_at'",
                    busyCancellationObserved);
                if (column.step()) {
                    return;
                }
            }
            executeSqlScript(
                db, "ALTER TABLE main.ssa_situacao_observations ADD COLUMN entered_at TEXT",
                busyCancellationObserved, "sqlite situation entry column");
        }

        constexpr const char* kFileConflict =
            " ON CONFLICT (file_sha256, sheet, file_timestamp) DO UPDATE SET file_name = "
            "excluded.file_name WHERE excluded.file_name < file_name";

        constexpr const char* kFileId =
            "SELECT file_id FROM import_db.source_files "
            "WHERE file_sha256 = ? AND sheet = ? AND file_timestamp = ?";

        constexpr const char* kInsertHeader =
            "INSERT OR IGNORE INTO import_db.source_headers "
            "(column_key, source_header, header_context, header_occurrence) VALUES (?, ?, ?, ?)";

        constexpr const char* kHeaderId =
            "SELECT header_id FROM import_db.source_headers WHERE column_key = ? AND "
            "source_header = ? AND header_context = ? AND header_occurrence = ?";

        // Every occurrence of the old table must have its file row, or it cannot be moved.
        constexpr const char* kLegacyWithoutFile = R"(
SELECT COUNT(*) FROM main.ssa_source_values AS v
WHERE NOT EXISTS (SELECT 1 FROM main.ssa_source_files AS f
                  WHERE (f.file_sha256, f.sheet, f.file_timestamp)
                      = (v.first_file, v.first_sheet, v.first_timestamp))
   OR NOT EXISTS (SELECT 1 FROM main.ssa_source_files AS f
                  WHERE (f.file_sha256, f.sheet, f.file_timestamp)
                      = (v.last_file, v.last_sheet, v.last_timestamp)))";

        constexpr const char* kLegacyHeaders = R"(
INSERT OR IGNORE INTO import_db.source_headers
    (column_key, source_header, header_context, header_occurrence)
SELECT DISTINCT column_key, source_header, header_context, header_occurrence
FROM main.ssa_source_values)";

        constexpr const char* kLegacyValues = R"(
SELECT v.numero_ssa, h.header_id, v.value, f.file_id, v.first_row, l.file_id, v.last_row
FROM main.ssa_source_values AS v
JOIN import_db.source_headers AS h
    USING (column_key, source_header, header_context, header_occurrence)
JOIN import_db.source_files AS f
    ON (f.file_sha256, f.sheet, f.file_timestamp) = (v.first_file, v.first_sheet, v.first_timestamp)
JOIN import_db.source_files AS l
    ON (l.file_sha256, l.sheet, l.file_timestamp) = (v.last_file, v.last_sheet, v.last_timestamp)
WHERE true)";

        // Inserts `rows` into source_values keeping, per value, the earliest first and the latest
        // last occurrence in (timestamp, file, sheet, row) order of the file row each id points
        // to, compared bytewise. An occurrence is always replaced as a unit.
        std::string valueUpsert(const std::string_view rows) {
            const auto at = [](const std::string_view side, const std::string_view end) {
                return "(SELECT file_timestamp, file_sha256, sheet, " + std::string{side} + "." +
                       std::string{end} +
                       "_row FROM import_db.source_files WHERE file_id = " + std::string{side} +
                       "." + std::string{end} + "_file_id)";
            };
            const auto earlier = at("excluded", "first") + " < " + at("source_values", "first");
            const auto later = at("excluded", "last") + " > " + at("source_values", "last");
            return "INSERT INTO import_db.source_values " + std::string{rows} +
                   " ON CONFLICT (numero_ssa, header_id, value) DO UPDATE SET"
                   " first_file_id = iif(" +
                   earlier +
                   ", excluded.first_file_id, first_file_id),"
                   " first_row = iif(" +
                   earlier +
                   ", excluded.first_row, first_row),"
                   " last_file_id = iif(" +
                   later +
                   ", excluded.last_file_id, last_file_id),"
                   " last_row = iif(" +
                   later +
                   ", excluded.last_row, last_row)"
                   " WHERE " +
                   earlier + " OR " + later;
        }

        std::string headersJson(const std::vector<std::string>& headers) {
            QJsonArray array;
            for (const auto& header : headers) {
                array.append(QString::fromStdString(header));
            }
            return QJsonDocument(array).toJson(QJsonDocument::Compact).toStdString();
        }

    } // namespace

    void persistSsaSourceValues(sqlite3* db, const domain::SsaSourceValueSet& values,
                                const std::stop_token& stopToken,
                                const std::atomic_bool* busyCancellationObserved) {
        if (values.empty()) {
            return;
        }
        executeSqlScript(db, kSourceValuesDdl, busyCancellationObserved);
        addEnteredAtColumn(db, busyCancellationObserved);
        SqliteStatement upsertFile(db,
                                   std::string{"INSERT INTO import_db.source_files (file_sha256, "
                                               "sheet, file_timestamp, file_name, headers_json) "
                                               "VALUES (?, ?, ?, ?, ?)"} +
                                       kFileConflict,
                                   busyCancellationObserved);
        SqliteStatement fileId(db, kFileId, busyCancellationObserved);
        std::map<domain::SsaSourceValueSet::FileKey, long long> fileIds;
        for (const auto& [fileKey, source] : values.files()) {
            throwIfCanceled(stopToken);
            upsertFile.bindTextOneBased(1, source.fileSha256);
            upsertFile.bindTextOneBased(2, source.sheet);
            upsertFile.bindTextOneBased(3, source.fileTimestamp);
            upsertFile.bindTextOneBased(4, source.fileName);
            upsertFile.bindTextOneBased(5, headersJson(source.headers));
            upsertFile.executeAndReset();
            fileId.bindTextOneBased(1, source.fileSha256);
            fileId.bindTextOneBased(2, source.sheet);
            fileId.bindTextOneBased(3, source.fileTimestamp);
            if (!fileId.step()) {
                throw std::runtime_error("source file row missing after upsert");
            }
            fileIds.emplace(fileKey, fileId.columnInt64(0));
            fileId.resetAndClearBindings();
        }
        const auto fileOf = [&fileIds](const domain::SsaSourceOccurrence& at) {
            const auto found = fileIds.find({at.file, at.sheet, at.timestamp});
            if (found == fileIds.end()) {
                throw std::logic_error("source value of an unregistered sheet");
            }
            return found->second;
        };

        SqliteStatement insertHeader(db, kInsertHeader, busyCancellationObserved);
        SqliteStatement headerId(db, kHeaderId, busyCancellationObserved);
        // std::less<> finds by std::tie, without copying the strings of each value.
        std::map<std::tuple<std::string, std::string, std::string, long long>, long long,
                 std::less<>>
            headerIds;
        SqliteStatement value(db, valueUpsert("VALUES (?, ?, ?, ?, ?, ?, ?)"),
                              busyCancellationObserved);
        for (const auto& [key, span] : values.values()) {
            throwIfCanceled(stopToken);
            const auto header =
                std::tie(key.columnKey, key.sourceHeader, key.headerContext, key.headerOccurrence);
            auto known = headerIds.find(header);
            if (known == headerIds.end()) {
                for (auto* statement : {&insertHeader, &headerId}) {
                    statement->bindTextOneBased(1, key.columnKey);
                    statement->bindTextOneBased(2, key.sourceHeader);
                    statement->bindTextOneBased(3, key.headerContext);
                    statement->bindInt64OneBased(4, key.headerOccurrence);
                }
                insertHeader.executeAndReset();
                if (!headerId.step()) {
                    throw std::runtime_error("source header row missing after insert");
                }
                known = headerIds.emplace(header, headerId.columnInt64(0)).first;
                headerId.resetAndClearBindings();
            }
            value.bindTextOneBased(1, key.numeroSsa);
            value.bindInt64OneBased(2, known->second);
            value.bindTextOneBased(3, key.value);
            value.bindInt64OneBased(4, fileOf(span.first));
            value.bindInt64OneBased(5, span.first.row);
            value.bindInt64OneBased(6, fileOf(span.last));
            value.bindInt64OneBased(7, span.last.row);
            value.executeAndReset();
        }
        // One observation per accepted row with a situation, at the date of its workbook, with
        // the entry time of that same row (P1).
        SqliteStatement situacao(db, kUpsertSituacao, busyCancellationObserved);
        for (const auto& [at, row] : values.rows()) {
            throwIfCanceled(stopToken);
            if (row.situacao.empty()) {
                continue;
            }
            situacao.bindTextOneBased(1, row.numeroSsa);
            situacao.bindTextOneBased(2, at.timestamp);
            situacao.bindTextOneBased(3, row.situacao);
            if (const auto entered = entryTime(row.tempoTotalDesde); entered.empty()) {
                situacao.bindNullOneBased(4);
            } else {
                situacao.bindTextOneBased(4, entered);
            }
            situacao.executeAndReset();
        }
    }

    bool migrateSsaSourceValues(sqlite3* db, const std::atomic_bool* busyCancellationObserved) {
        // The checks are finalized before the DROP: an open statement on a table locks it (rc 6).
        {
            SqliteStatement legacy(db,
                                   "SELECT 1 FROM main.sqlite_schema WHERE type = 'table' AND "
                                   "name = 'ssa_source_values'",
                                   busyCancellationObserved);
            if (!legacy.step()) {
                return false;
            }
            SqliteStatement withoutFile(db, kLegacyWithoutFile, busyCancellationObserved);
            if (!withoutFile.step()) {
                throw std::runtime_error("source values migration check returned no row");
            }
            if (const auto orphans = withoutFile.columnInt64(0); orphans != 0) {
                throw std::runtime_error(
                    "ssa_source_values has " + std::to_string(orphans) +
                    " values without their ssa_source_files row; nothing moved");
            }
        }
        executeSqlScript(db, kSourceValuesDdl, busyCancellationObserved);
        executeSqlScript(
            db,
            std::string{"INSERT INTO import_db.source_files (file_sha256, sheet, "
                        "file_timestamp, file_name, headers_json) SELECT "
                        "file_sha256, sheet, file_timestamp, file_name, headers_json "
                        "FROM main.ssa_source_files WHERE true"} +
                kFileConflict + ";" + kLegacyHeaders + ";" + valueUpsert(kLegacyValues) +
                "; DROP TABLE main.ssa_source_values; DROP TABLE main.ssa_source_files",
            busyCancellationObserved, "sqlite source values migration");
        return true;
    }

} // namespace ssa::infra::sqlite
