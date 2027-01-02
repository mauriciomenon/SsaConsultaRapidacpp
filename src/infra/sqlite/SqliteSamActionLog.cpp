// Implementation of SqliteSamActionLog: one row per action, started and ended in two short writes.
#include "infra/sqlite/SqliteSamActionLog.h"

#include "infra/sqlite/SqliteConnection.h"
#include "ports/OperationError.h"

#include <sqlite3.h>

#include <QDebug>

#include <array>
#include <stdexcept>
#include <string>
#include <utility>

namespace ssa::infra::sqlite {

    namespace {

        using ports::SamActionOutcome;
        using ports::SamActionSource;
        using ports::SamActionTime;

        // Times are seconds since 1970 (UTC); ended_at is empty while the action runs.
        constexpr const char* kTableSql = R"(
CREATE TABLE IF NOT EXISTS sam_action_log (
    id INTEGER PRIMARY KEY,
    started_at INTEGER NOT NULL,
    ended_at INTEGER,
    source TEXT NOT NULL,
    result TEXT NOT NULL
))";

        constexpr std::array<std::pair<SamActionSource, const char*>, 2> kSources{
            {{SamActionSource::Api, "api"}, {SamActionSource::Spreadsheet, "spreadsheet"}}};
        constexpr std::array<std::pair<SamActionOutcome, const char*>, 5> kOutcomes{
            {{SamActionOutcome::Running, "running"},
             {SamActionOutcome::Succeeded, "succeeded"},
             {SamActionOutcome::Failed, "failed"},
             {SamActionOutcome::Canceled, "canceled"},
             {SamActionOutcome::NotSent, "not_sent"}}};

        template <typename Names, typename Value>
        const char* nameOf(const Names& names, const Value value) {
            for (const auto& [named, name] : names) {
                if (named == value) {
                    return name;
                }
            }
            throw std::logic_error("SAM action value without a name");
        }

        template <typename Names> auto valueOf(const Names& names, const std::string& text) {
            for (const auto& [value, name] : names) {
                if (text == name) {
                    return value;
                }
            }
            throw std::runtime_error("unknown value in the SAM action record: " + text);
        }

        SamActionTime timeOf(const long long seconds) {
            return SamActionTime{std::chrono::seconds{seconds}};
        }

        std::vector<ports::SamAction> actionsSince(sqlite3* db, const SamActionTime since) {
            std::vector<ports::SamAction> actions;
            SqliteStatement rows(db, "SELECT source, started_at, COALESCE(ended_at, started_at), "
                                     "result FROM sam_action_log WHERE started_at > ? "
                                     "ORDER BY started_at, id");
            rows.bindInt64OneBased(1, since.time_since_epoch().count());
            while (rows.step()) {
                actions.push_back({valueOf(kSources, rows.columnText(0)),
                                   timeOf(rows.columnInt64(1)), timeOf(rows.columnInt64(2)),
                                   valueOf(kOutcomes, rows.columnText(3))});
            }
            return actions;
        }

    } // namespace

    SqliteSamActionLog::SqliteSamActionLog(const std::filesystem::path& databasePath)
        : file_(sidecarPath(databasePath)) {}

    std::filesystem::path SqliteSamActionLog::sidecarPath(const std::filesystem::path& dbPath) {
        return std::filesystem::path{dbPath}.replace_extension(".sam.db");
    }

    std::optional<std::int64_t> SqliteSamActionLog::start(const SamActionSource source,
                                                          const SamActionTime now,
                                                          const SamActionTime since,
                                                          const MayStart& mayStart) {
        SqliteConnection connection(file_, SqliteOpenMode::ReadWriteCreate);
        auto* db = connection.handle();
        SqliteWriteTransaction transaction(db);
        executeSqlScript(db, kTableSql, nullptr, "sqlite SAM action record");
        if (!mayStart(actionsSince(db, since))) {
            transaction.rollback();
            return std::nullopt;
        }
        SqliteStatement insert(
            db, "INSERT INTO sam_action_log (started_at, source, result) VALUES (?, ?, ?)");
        insert.bindInt64OneBased(1, now.time_since_epoch().count());
        insert.bindTextOneBased(2, nameOf(kSources, source));
        insert.bindTextOneBased(3, nameOf(kOutcomes, SamActionOutcome::Running));
        insert.executeAndReset();
        const auto id = sqlite3_last_insert_rowid(db);
        transaction.commit();
        return id;
    }

    void SqliteSamActionLog::finish(const std::int64_t id, const SamActionTime now,
                                    const SamActionOutcome outcome) {
        try {
            SqliteConnection connection(file_, SqliteOpenMode::ReadWrite);
            SqliteWriteTransaction transaction(connection.handle());
            SqliteStatement update(connection.handle(),
                                   "UPDATE sam_action_log SET ended_at = ?, result = ? "
                                   "WHERE id = ?");
            update.bindInt64OneBased(1, now.time_since_epoch().count());
            update.bindTextOneBased(2, nameOf(kOutcomes, outcome));
            update.bindInt64OneBased(3, id);
            update.executeAndReset();
            transaction.commit();
        } catch (const ports::OperationError& error) {
            qWarning().noquote() << "the end of a SAM action was not recorded:"
                                 << QString::fromStdString(error.diagnostic());
        } catch (const std::exception& error) {
            qWarning().noquote() << "the end of a SAM action was not recorded:" << error.what();
        }
    }

} // namespace ssa::infra::sqlite
