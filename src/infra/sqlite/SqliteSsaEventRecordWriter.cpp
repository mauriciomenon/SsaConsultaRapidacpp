// Implementation of persistSsaEventRecords: lookup of the stored keys, insert of the new ones
// and update of a key whose new event ranks better.

#include "infra/sqlite/SqliteSsaEventRecordWriter.h"

#include "infra/sqlite/SqliteConnection.h"
#include "infra/sqlite/SqliteProgressHandler.h"
#include "ports/OperationError.h"

#include <QByteArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace ssa::infra::sqlite {

    namespace {

        using domain::SsaEventRecord;
        using domain::SsaEventRecordSet;

        // Python _SSA_EVENT_RECORDS_DDL and its lookup index, run before every persist.
        constexpr const char* kEventRecordsDdl = R"(
CREATE TABLE IF NOT EXISTS ssa_event_records (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    numero_ssa TEXT NOT NULL,
    record_type TEXT NOT NULL,
    record_order INTEGER NOT NULL CHECK (record_order > 0),
    record_label TEXT NOT NULL,
    payload_json TEXT NOT NULL,
    arquivo_origem TEXT NOT NULL,
    data_planilha TEXT,
    data_arquivo_origem TEXT,
    source_sheet TEXT NOT NULL,
    source_row INTEGER NOT NULL CHECK (source_row > 0),
    UNIQUE (numero_ssa, record_type, record_order, payload_json)
);
CREATE INDEX IF NOT EXISTS idx_ssa_event_records_lookup ON ssa_event_records (numero_ssa, record_type, record_order))";

        // Python json.loads + json.dumps(sort_keys, ensure_ascii) of a stored payload.
        std::string canonicalPayload(const std::string& stored) {
            const auto document = QJsonDocument::fromJson(QByteArray::fromStdString(stored));
            if (!document.isObject()) {
                throw ports::OperationError("Falha ao ler eventos hierarquicos gravados",
                                            "Hierarchical event payload must be a JSON object");
            }
            std::map<std::string, std::optional<std::string>> entries;
            const auto object = document.object();
            for (auto entry = object.begin(); entry != object.end(); ++entry) {
                // Incoming payloads contain only strings/nulls. Other valid stored values
                // cannot match them; retain their raw key without rejecting the round.
                if (!entry->isString() && !entry->isNull()) {
                    return stored;
                }
                entries.emplace(entry.key().toStdString(),
                                entry->isNull() ? std::nullopt
                                                : std::optional{entry->toString().toStdString()});
            }
            return domain::pythonJsonObject(entries);
        }

        void bindOptionalText(SqliteStatement& statement, const int index,
                              const std::string& value) {
            if (value.empty()) {
                statement.bindNullOneBased(index);
            } else {
                statement.bindTextOneBased(index, value);
            }
        }

        // Stored events of the batch SSAs by key, the best ranked one per key, with its id.
        std::map<SsaEventRecord, long long, SsaEventRecordSet::KeyLess>
        storedEvents(sqlite3* db, const std::set<std::string>& numbers,
                     const std::stop_token& stopToken, const std::atomic_bool* busy) {
            constexpr std::size_t kMaxVariables = 900;
            std::map<SsaEventRecord, long long, SsaEventRecordSet::KeyLess> stored;
            const std::vector<std::string> ordered(numbers.begin(), numbers.end());
            for (std::size_t start = 0; start < ordered.size(); start += kMaxVariables) {
                throwIfCanceled(stopToken);
                const auto count = std::min(kMaxVariables, ordered.size() - start);
                std::string sql =
                    "SELECT numero_ssa, record_type, record_order, record_label, payload_json, "
                    "arquivo_origem, data_planilha, data_arquivo_origem, source_sheet, "
                    "source_row, id FROM ssa_event_records WHERE numero_ssa IN (?";
                for (std::size_t index = 1; index < count; ++index) {
                    sql += ", ?";
                }
                sql += ')';
                SqliteStatement select(db, sql, busy);
                for (std::size_t index = 0; index < count; ++index) {
                    select.bindTextOneBased(static_cast<int>(index) + 1, ordered[start + index]);
                }
                while (select.step()) {
                    SsaEventRecord record{.numeroSsa = select.columnText(0),
                                          .recordType = select.columnText(1),
                                          .recordOrder = select.columnInt64(2),
                                          .recordLabel = select.columnText(3),
                                          .payloadJson = canonicalPayload(select.columnText(4)),
                                          .arquivoOrigem = select.columnText(5),
                                          .dataPlanilha = select.columnText(6),
                                          .dataArquivoOrigem = select.columnText(7),
                                          .sourceSheet = select.columnText(8),
                                          .sourceRow = select.columnInt64(9)};
                    const auto id = select.columnInt64(10);
                    const auto found = stored.find(record);
                    if (found == stored.end()) {
                        stored.emplace(std::move(record), id);
                    } else if (SsaEventRecordSet::ranksBefore(record, found->first)) {
                        stored.erase(found);
                        stored.emplace(std::move(record), id);
                    }
                }
            }
            return stored;
        }

    } // namespace

    void persistSsaEventRecords(sqlite3* db, const domain::SsaEventRecordSet& events,
                                const std::stop_token& stopToken,
                                const std::atomic_bool* busyCancellationObserved) {
        if (!events.error().empty()) {
            throw ports::OperationError("Falha ao gravar eventos hierarquicos", events.error());
        }
        if (events.records().empty()) {
            return;
        }
        executeSqlScript(db, kEventRecordsDdl, busyCancellationObserved);
        std::set<std::string> numbers;
        for (const auto& record : events.records()) {
            numbers.insert(record.numeroSsa);
        }
        const auto stored = storedEvents(db, numbers, stopToken, busyCancellationObserved);
        SqliteStatement insert(
            db,
            "INSERT INTO ssa_event_records (numero_ssa, record_type, record_order, record_label, "
            "payload_json, arquivo_origem, data_planilha, data_arquivo_origem, source_sheet, "
            "source_row) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)",
            busyCancellationObserved);
        std::vector<std::pair<const SsaEventRecord*, long long>> updates;
        for (const auto& record : events.records()) {
            throwIfCanceled(stopToken);
            const auto existing = stored.find(record);
            if (existing != stored.end()) {
                if (SsaEventRecordSet::ranksBefore(record, existing->first)) {
                    updates.emplace_back(&record, existing->second);
                }
                continue;
            }
            insert.bindTextOneBased(1, record.numeroSsa);
            insert.bindTextOneBased(2, record.recordType);
            insert.bindInt64OneBased(3, record.recordOrder);
            insert.bindTextOneBased(4, record.recordLabel);
            insert.bindTextOneBased(5, record.payloadJson);
            insert.bindTextOneBased(6, record.arquivoOrigem);
            bindOptionalText(insert, 7, record.dataPlanilha);
            bindOptionalText(insert, 8, record.dataArquivoOrigem);
            insert.bindTextOneBased(9, record.sourceSheet);
            insert.bindInt64OneBased(10, record.sourceRow);
            insert.executeAndReset();
        }
        // The id and the stored payload stay: an equal canonical payload is the same event.
        SqliteStatement update(db,
                               "UPDATE ssa_event_records SET record_label=?, arquivo_origem=?, "
                               "data_planilha=?, data_arquivo_origem=?, source_sheet=?, "
                               "source_row=? WHERE id=?",
                               busyCancellationObserved);
        for (const auto& [record, id] : updates) {
            update.bindTextOneBased(1, record->recordLabel);
            update.bindTextOneBased(2, record->arquivoOrigem);
            bindOptionalText(update, 3, record->dataPlanilha);
            bindOptionalText(update, 4, record->dataArquivoOrigem);
            update.bindTextOneBased(5, record->sourceSheet);
            update.bindInt64OneBased(6, record->sourceRow);
            update.bindInt64OneBased(7, id);
            update.executeAndReset();
        }
    }

} // namespace ssa::infra::sqlite
