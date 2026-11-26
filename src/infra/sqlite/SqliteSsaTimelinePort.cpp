// Implementation of SqliteSsaTimelinePort: the two table reads and the event payload parsing.

#include "infra/sqlite/SqliteSsaTimelinePort.h"
#include "infra/sqlite/SqliteConnection.h"
#include "infra/sqlite/SqliteProgressHandler.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QVariant>

#include <map>
#include <stdexcept>
#include <string>
#include <utility>

namespace ssa::infra::sqlite {

    namespace {

        bool hasTable(sqlite3* db, const char* name, const std::atomic_bool* busy) {
            SqliteStatement table(db, "SELECT 1 FROM sqlite_master WHERE type='table' AND name=?",
                                  busy);
            table.bindTextOneBased(1, name);
            return table.step();
        }

        // Payload values as the report showed them; null cells are absent, as in the sheet.
        std::map<std::string, std::string> flattenedPayload(const std::string& json,
                                                            const std::string& numeroSsa) {
            std::map<std::string, std::string> fields;
            // P114: the writer always stores an object; anything else is corruption, not an
            // event without fields.
            QJsonParseError parseError;
            const auto document =
                QJsonDocument::fromJson(QByteArray::fromStdString(json), &parseError);
            if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
                throw std::runtime_error("invalid payload_json in ssa_event_records for SSA " +
                                         numeroSsa);
            }
            const auto object = document.object();
            for (auto value = object.begin(); value != object.end(); ++value) {
                if (value->isNull() || value->isUndefined()) {
                    continue;
                }
                fields.emplace(value.key().toStdString(),
                               value->toVariant().toString().toStdString());
            }
            return fields;
        }

    } // namespace

    SqliteSsaTimelinePort::SqliteSsaTimelinePort(std::filesystem::path databasePath)
        : databasePath_(std::move(databasePath)) {}

    ports::SsaTimelineData SqliteSsaTimelinePort::timeline(const std::string& numeroSsa,
                                                           const std::stop_token stopToken) const {
        throwIfCanceled(stopToken);
        SqliteConnection connection(databasePath_);
        SqliteBusyHandler busy(connection.handle(), stopToken);
        SqliteProgressHandler progress(connection.handle(), stopToken);
        SqliteReadTransaction transaction(connection.handle(), stopToken,
                                          busy.cancellationObserved());
        const auto* cancel = busy.cancellationObserved();

        ports::SsaTimelineData data;
        // Both tables are created by the import; a database never imported here has neither.
        if (hasTable(connection.handle(), "ssa_situacao_observations", cancel)) {
            // P1: entered_at exists once an import of this version wrote the database.
            bool hasEntry = false;
            {
                SqliteStatement column(
                    connection.handle(),
                    "SELECT 1 FROM pragma_table_info('ssa_situacao_observations') "
                    "WHERE name = 'entered_at'",
                    cancel);
                hasEntry = column.step();
            }
            SqliteStatement rows(connection.handle(),
                                 std::string{"SELECT observed_at, situacao, "} +
                                     (hasEntry ? "COALESCE(entered_at, '')" : "''") +
                                     " FROM ssa_situacao_observations WHERE numero_ssa = ? "
                                     "ORDER BY observed_at, situacao",
                                 cancel);
            rows.bindTextOneBased(1, numeroSsa);
            while (rows.step()) {
                data.situations.push_back(
                    {rows.columnText(0), rows.columnText(1), rows.columnText(2)});
            }
        }
        if (hasTable(connection.handle(), "ssa_event_records", cancel)) {
            SqliteStatement rows(connection.handle(),
                                 "SELECT record_type, record_order, record_label, payload_json, "
                                 "COALESCE(data_planilha, data_arquivo_origem, '') "
                                 "FROM ssa_event_records WHERE numero_ssa = ?",
                                 cancel);
            rows.bindTextOneBased(1, numeroSsa);
            while (rows.step()) {
                data.events.push_back({rows.columnText(0), rows.columnInt64(1), rows.columnText(2),
                                       flattenedPayload(rows.columnText(3), numeroSsa),
                                       rows.columnText(4)});
            }
        }
        transaction.commit();
        return data;
    }

} // namespace ssa::infra::sqlite
