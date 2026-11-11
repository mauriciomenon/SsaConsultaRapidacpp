#include "infra/sqlite/SqliteSsaSourceValueWriter.h"

#include "infra/sqlite/SqliteConnection.h"
#include "infra/sqlite/SqliteProgressHandler.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QString>

#include <string>
#include <vector>

namespace ssa::infra::sqlite {

    namespace {

        // Contract: docs/contracts/sqlite-schema.md, "Valores de origem".
        constexpr const char* kSourceValuesDdl = R"(
CREATE TABLE IF NOT EXISTS ssa_source_files (
    file_sha256 TEXT NOT NULL,
    sheet TEXT NOT NULL,
    file_timestamp TEXT NOT NULL,
    file_name TEXT NOT NULL,
    headers_json TEXT NOT NULL,
    PRIMARY KEY (file_sha256, sheet, file_timestamp)
) WITHOUT ROWID;
CREATE TABLE IF NOT EXISTS ssa_source_values (
    numero_ssa TEXT NOT NULL,
    column_key TEXT NOT NULL,
    source_header TEXT NOT NULL,
    header_context TEXT NOT NULL,
    header_occurrence INTEGER NOT NULL,
    value TEXT NOT NULL,
    first_timestamp TEXT NOT NULL,
    first_file TEXT NOT NULL,
    first_sheet TEXT NOT NULL,
    first_row INTEGER NOT NULL,
    last_timestamp TEXT NOT NULL,
    last_file TEXT NOT NULL,
    last_sheet TEXT NOT NULL,
    last_row INTEGER NOT NULL,
    PRIMARY KEY (numero_ssa, column_key, source_header, header_context, header_occurrence, value)
) WITHOUT ROWID;
CREATE TABLE IF NOT EXISTS ssa_situacao_observations (
    numero_ssa TEXT NOT NULL,
    observed_at TEXT NOT NULL,
    situacao TEXT NOT NULL,
    PRIMARY KEY (numero_ssa, observed_at, situacao)
) WITHOUT ROWID)";

        // One row per day a workbook showed the SSA in a state: a return to an earlier state
        // (AMP > SEE > AMP) survives here, while ssa_source_values keeps one span per value.
        constexpr const char* kInsertSituacao =
            "INSERT OR IGNORE INTO ssa_situacao_observations VALUES (?, ?, ?)";

        // Row values compare TEXT bytewise (BINARY), as std::string does in SsaSourceValueSet.
        // Every SET expression reads the old row, so each column repeats the same whole-tuple
        // test and an occurrence is always replaced as a unit.
        constexpr const char* kUpsertValue = R"(
INSERT INTO ssa_source_values VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
ON CONFLICT (numero_ssa, column_key, source_header, header_context, header_occurrence, value)
DO UPDATE SET
    first_timestamp = CASE WHEN (excluded.first_timestamp, excluded.first_file, excluded.first_sheet, excluded.first_row)
                                < (first_timestamp, first_file, first_sheet, first_row)
                           THEN excluded.first_timestamp ELSE first_timestamp END,
    first_file = CASE WHEN (excluded.first_timestamp, excluded.first_file, excluded.first_sheet, excluded.first_row)
                           < (first_timestamp, first_file, first_sheet, first_row)
                      THEN excluded.first_file ELSE first_file END,
    first_sheet = CASE WHEN (excluded.first_timestamp, excluded.first_file, excluded.first_sheet, excluded.first_row)
                            < (first_timestamp, first_file, first_sheet, first_row)
                       THEN excluded.first_sheet ELSE first_sheet END,
    first_row = CASE WHEN (excluded.first_timestamp, excluded.first_file, excluded.first_sheet, excluded.first_row)
                          < (first_timestamp, first_file, first_sheet, first_row)
                     THEN excluded.first_row ELSE first_row END,
    last_timestamp = CASE WHEN (excluded.last_timestamp, excluded.last_file, excluded.last_sheet, excluded.last_row)
                               > (last_timestamp, last_file, last_sheet, last_row)
                          THEN excluded.last_timestamp ELSE last_timestamp END,
    last_file = CASE WHEN (excluded.last_timestamp, excluded.last_file, excluded.last_sheet, excluded.last_row)
                          > (last_timestamp, last_file, last_sheet, last_row)
                     THEN excluded.last_file ELSE last_file END,
    last_sheet = CASE WHEN (excluded.last_timestamp, excluded.last_file, excluded.last_sheet, excluded.last_row)
                           > (last_timestamp, last_file, last_sheet, last_row)
                      THEN excluded.last_sheet ELSE last_sheet END,
    last_row = CASE WHEN (excluded.last_timestamp, excluded.last_file, excluded.last_sheet, excluded.last_row)
                         > (last_timestamp, last_file, last_sheet, last_row)
                    THEN excluded.last_row ELSE last_row END
WHERE (excluded.first_timestamp, excluded.first_file, excluded.first_sheet, excluded.first_row)
          < (first_timestamp, first_file, first_sheet, first_row)
   OR (excluded.last_timestamp, excluded.last_file, excluded.last_sheet, excluded.last_row)
          > (last_timestamp, last_file, last_sheet, last_row))";

        constexpr const char* kUpsertFile = R"(
INSERT INTO ssa_source_files VALUES (?, ?, ?, ?, ?)
ON CONFLICT (file_sha256, sheet, file_timestamp) DO UPDATE SET file_name = excluded.file_name
WHERE excluded.file_name < file_name)";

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
        SqliteStatement file(db, kUpsertFile, busyCancellationObserved);
        for (const auto& [fileKey, source] : values.files()) {
            throwIfCanceled(stopToken);
            file.bindTextOneBased(1, source.fileSha256);
            file.bindTextOneBased(2, source.sheet);
            file.bindTextOneBased(3, source.fileTimestamp);
            file.bindTextOneBased(4, source.fileName);
            file.bindTextOneBased(5, headersJson(source.headers));
            file.executeAndReset();
        }
        SqliteStatement value(db, kUpsertValue, busyCancellationObserved);
        SqliteStatement situacao(db, kInsertSituacao, busyCancellationObserved);
        for (const auto& [key, span] : values.values()) {
            throwIfCanceled(stopToken);
            value.bindTextOneBased(1, key.numeroSsa);
            value.bindTextOneBased(2, key.columnKey);
            value.bindTextOneBased(3, key.sourceHeader);
            value.bindTextOneBased(4, key.headerContext);
            value.bindInt64OneBased(5, key.headerOccurrence);
            value.bindTextOneBased(6, key.value);
            int index = 7;
            for (const auto* occurrence : {&span.first, &span.last}) {
                value.bindTextOneBased(index++, occurrence->timestamp);
                value.bindTextOneBased(index++, occurrence->file);
                value.bindTextOneBased(index++, occurrence->sheet);
                value.bindInt64OneBased(index++, occurrence->row);
            }
            value.executeAndReset();
            if (key.columnKey != "situacao" || key.value.empty()) {
                continue;
            }
            // A set holds one workbook, so first and last differ only across its sheets.
            for (const auto* occurrence : {&span.first, &span.last}) {
                situacao.bindTextOneBased(1, key.numeroSsa);
                situacao.bindTextOneBased(2, occurrence->timestamp);
                situacao.bindTextOneBased(3, key.value);
                situacao.executeAndReset();
            }
        }
    }

} // namespace ssa::infra::sqlite
