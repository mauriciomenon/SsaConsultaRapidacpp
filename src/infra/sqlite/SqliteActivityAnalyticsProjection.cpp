// Implementation of SqliteActivityAnalyticsProjection: sidecar schema, the SQL that writes the
// snapshot and points of a week, and the source fingerprint.

#include "infra/sqlite/SqliteActivityAnalyticsProjection.h"

#include "domain/ActivityAnalyticsTypes.h"
#include "domain/AsciiText.h"
#include "domain/Fnv1a.h"
#include "infra/sqlite/SqliteConnection.h"
#include "infra/sqlite/SqliteProgressHandler.h"
#include "ports/OperationError.h"
#include "qt/FilesystemPath.h"
#include "query/ActivityAnalyticsSqlBuilder.h"
#include "query/SqlQueryText.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <iomanip>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>

namespace ssa::infra::sqlite {

    namespace {

        constexpr std::string_view kDataset = "SSA";

        // P130 item 4: the sidecar SQL here spells the warning window range (the meta CHECK and
        // the reads of it); the build stops if the domain range changes without it.
        static_assert(domain::kMaxWarningWindowDays == 365,
                      "update 'BETWEEN 0 AND 365' in the analytics sidecar SQL");

        // Written by a database reset; below every kSchemaVersion, so it always reads as outdated.
        constexpr int kResetSchemaVersion = 0;
        static_assert(kResetSchemaVersion < SqliteActivityAnalyticsProjection::kSchemaVersion);

        struct StockMetric final {
            std::string_view key;
            std::string_view predicate;
            bool complete{false};
            std::string_view reason;
            bool deadline{false};
        };

        struct PersonDimension final {
            std::string_view role;
            std::string_view column;
            domain::PersonRole personRole{};
        };

        constexpr std::array kMetrics{
            StockMetric{"partial_attention", "0", false,
                        domain::analytics_reason::kPartialAttentionIncomplete, false},
            StockMetric{"spg", "UPPER(TRIM(COALESCE(situacao, ''))) = 'SPG'", true, "", false},
            StockMetric{"apg", "UPPER(TRIM(COALESCE(situacao, ''))) = 'APG'", true, "", false},
            StockMetric{"apl", "UPPER(TRIM(COALESCE(situacao, ''))) = 'APL'", true, "", false},
            // An empty predicate is every SSA that is not closed (openStatusPredicate).
            StockMetric{"pending", "", true, "", false},
            StockMetric{"pending_deadline", "", true, "", true},
        };

        // P137 (owner 2026-12-01): pending uses the domain's closed codes, so SCC (cancelled at
        // registration) is closed here as in the list and the Python GUI. kSchemaVersion stays 2:
        // the weeks captured before keep their count with SCC, the history is not restarted.
        std::string openStatusPredicate() {
            return "UPPER(TRIM(COALESCE(situacao, ''))) NOT IN (" + query::closedStatusSqlList() +
                   ")";
        }

        constexpr std::array kPeople{
            PersonDimension{"requester", "solicitante", domain::PersonRole::Requester},
            PersonDimension{"planner", "responsavel_programacao", domain::PersonRole::Planner},
            PersonDimension{"executor", "responsavel_execucao", domain::PersonRole::Executor},
        };

        constexpr std::array<std::string_view, 11> kCanonicalSourceColumns{
            "numero_ssa",     "semana_cadastro",         "semana_executada",
            "setor_executor", "setor_emissor",           "situacao",
            "solicitante",    "responsavel_programacao", "responsavel_execucao",
            "data_limite",    "status_execucao_prazo",
        };

        std::string formatFingerprint(const std::uint64_t hash) {
            std::ostringstream text;
            text << std::hex << std::setfill('0') << std::setw(16) << hash;
            return text.str();
        }

        // FNV-1a (domain/Fnv1a.h). Fingerprints are stored, so the bytes fed here must never
        // change.
        using domain::Fnv1a;

        constexpr std::string_view kMetricSetSql =
            "('partial_attention', 'spg', 'apg', 'apl', 'pending', 'pending_deadline')";

        void executeSql(sqlite3* db, const std::string& sql,
                        const std::atomic_bool* busyCancellationObserved) {
            executeSqlScript(db, sql, busyCancellationObserved, "activity analytics SQL",
                             "Falha ao atualizar an\xC3\xA1lises");
        }

        // The lookup is finalized on return: an open read of sqlite_master during a DROP, CREATE
        // or COMMIT is how a DROP got SQLITE_LOCKED here before (audit 2026-12-01 C3).
        bool sidecarTableExists(sqlite3* db, const std::string_view name,
                                const std::atomic_bool* busyCancellationObserved) {
            SqliteStatement table(
                db, "SELECT 1 FROM analytics.sqlite_master WHERE type='table' AND name=?",
                busyCancellationObserved);
            table.bindTextOneBased(1, std::string{name});
            return table.step();
        }

        void validateContext(const ActivityAnalyticsCaptureContext& context) {
            const domain::IsoWeek week{context.observedIsoYearWeek / 100,
                                       context.observedIsoYearWeek % 100};
            if (!domain::isValidIsoWeek(week)) {
                throw std::invalid_argument("analytics capture requires a valid ISO week");
            }
            const auto dateWeek = domain::isoWeekForDate(context.observedDate);
            if (!dateWeek.has_value()) {
                throw std::invalid_argument("analytics capture requires a canonical ISO date");
            }
            if (domain::toIsoYearWeek(*dateWeek) != context.observedIsoYearWeek) {
                throw std::invalid_argument(
                    "analytics capture date must belong to the observed ISO week");
            }
            if (context.sourceRevision.empty() || context.sourceFingerprint.empty()) {
                throw std::invalid_argument("analytics capture requires source identity");
            }
        }

        struct AnalyticsTable final {
            std::string_view name;
            std::string_view ddl;
        };

        constexpr AnalyticsTable kMetaTable{
            "activity_analytics_meta",
            "CREATE TABLE IF NOT EXISTS analytics.activity_analytics_meta("
            "dataset TEXT PRIMARY KEY NOT NULL, schema_version INTEGER NOT NULL, "
            "active_source_revision TEXT NOT NULL, baseline_iso_week INTEGER NOT NULL, "
            "warning_window_days INTEGER CHECK(warning_window_days BETWEEN 0 AND 365))"};

        constexpr std::array kTables{
            kMetaTable,
            AnalyticsTable{
                "activity_analytics_snapshot",
                "CREATE TABLE IF NOT EXISTS analytics.activity_analytics_snapshot("
                "dataset TEXT NOT NULL, observed_iso_week INTEGER NOT NULL, metric TEXT NOT NULL, "
                "source_revision TEXT NOT NULL, source_fingerprint TEXT NOT NULL, "
                "observed_date TEXT NOT NULL, captured_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP, "
                "complete INTEGER NOT NULL CHECK(complete IN (0, 1)), reason TEXT NOT NULL, "
                "PRIMARY KEY(dataset, observed_iso_week, metric))"},
            AnalyticsTable{
                "activity_analytics_point",
                "CREATE TABLE IF NOT EXISTS analytics.activity_analytics_point("
                "id INTEGER PRIMARY KEY, dataset TEXT NOT NULL, observed_iso_week INTEGER NOT "
                "NULL, metric TEXT NOT NULL, division TEXT NOT NULL, sector TEXT NOT NULL, "
                "person_role TEXT NOT NULL, person TEXT NOT NULL, registration_iso_week INTEGER, "
                "deadline_source_state TEXT NOT NULL, deadline_offset_days INTEGER, "
                "count INTEGER NOT NULL CHECK(count >= 0)); "
                "CREATE INDEX IF NOT EXISTS analytics.idx_activity_analytics_point_lookup ON "
                "activity_analytics_point(dataset, metric, observed_iso_week); "
                "CREATE INDEX IF NOT EXISTS analytics.idx_activity_analytics_point_dimensions ON "
                "activity_analytics_point(dataset, metric, division, sector, person_role, person)"},
            AnalyticsTable{"activity_analytics_rule",
                           "CREATE TABLE IF NOT EXISTS analytics.activity_analytics_rule("
                           "dataset TEXT PRIMARY KEY NOT NULL, pending_closed TEXT NOT NULL)"},
        };

        void ensureSchema(sqlite3* db, const std::atomic_bool* busyCancellationObserved) {
            for (const auto& table : kTables) {
                executeSql(db, std::string{table.ddl}, busyCancellationObserved);
            }
        }

        bool alreadyCaptured(sqlite3* db, const ActivityAnalyticsCaptureContext& context,
                             const std::atomic_bool* busyCancellationObserved) {
            SqliteStatement statement(
                db,
                "SELECT COUNT(*), COUNT(DISTINCT metric), "
                "COALESCE(SUM(CASE WHEN metric IN " +
                    std::string{kMetricSetSql} +
                    " THEN 1 ELSE 0 END), 0), "
                    "COALESCE(SUM(CASE WHEN source_revision=? AND source_fingerprint=? AND "
                    "observed_date=? "
                    "THEN 1 ELSE 0 END), 0), "
                    "COALESCE(SUM(CASE WHEN (metric='partial_attention' AND complete=0 AND "
                    "reason<>'') OR (metric IN ('spg','apg','apl','pending','pending_deadline') "
                    "AND complete=1 AND reason='') THEN 1 ELSE 0 END), 0), "
                    "COALESCE(SUM(CASE WHEN TYPEOF(dataset)='text' AND "
                    "TYPEOF(observed_iso_week)='integer' AND TYPEOF(metric)='text' AND "
                    "TYPEOF(source_revision)='text' AND TYPEOF(source_fingerprint)='text' AND "
                    "TYPEOF(observed_date)='text' AND TYPEOF(complete)='integer' AND "
                    "TYPEOF(reason)='text' THEN 1 ELSE 0 END), 0), "
                    "COALESCE((SELECT schema_version=? AND active_source_revision=(SELECT "
                    "source_revision FROM activity_analytics_snapshot WHERE dataset=? ORDER BY "
                    "observed_iso_week DESC, metric LIMIT 1) AND "
                    "baseline_iso_week=(SELECT MIN(observed_iso_week) FROM "
                    "activity_analytics_snapshot WHERE dataset=?) AND "
                    "(warning_window_days IS NULL OR (TYPEOF(warning_window_days)='integer' "
                    "AND warning_window_days BETWEEN 0 AND 365)) FROM activity_analytics_meta "
                    "WHERE dataset=?), "
                    "0) FROM activity_analytics_snapshot WHERE dataset=? AND observed_iso_week=?",
                busyCancellationObserved);
            statement.bindTextOneBased(1, context.sourceRevision);
            statement.bindTextOneBased(2, context.sourceFingerprint);
            statement.bindTextOneBased(3, context.observedDate);
            statement.bindInt64OneBased(4, SqliteActivityAnalyticsProjection::kSchemaVersion);
            statement.bindTextOneBased(5, std::string{kDataset});
            statement.bindTextOneBased(6, std::string{kDataset});
            statement.bindTextOneBased(7, std::string{kDataset});
            statement.bindTextOneBased(8, std::string{kDataset});
            statement.bindInt64OneBased(9, context.observedIsoYearWeek);
            constexpr auto expectedMetricCount = static_cast<long long>(kMetrics.size());
            return statement.step() && statement.columnInt64(0) == expectedMetricCount &&
                   statement.columnInt64(1) == expectedMetricCount &&
                   statement.columnInt64(2) == expectedMetricCount &&
                   statement.columnInt64(3) == expectedMetricCount &&
                   statement.columnInt64(4) == expectedMetricCount &&
                   statement.columnInt64(5) == expectedMetricCount && statement.columnInt64(6) == 1;
        }

        void replaceWeek(sqlite3* db, const ActivityAnalyticsCaptureContext& context,
                         const std::atomic_bool* busyCancellationObserved) {
            SqliteStatement deletePoints(
                db, "DELETE FROM activity_analytics_point WHERE dataset=? AND observed_iso_week=?",
                busyCancellationObserved);
            deletePoints.bindTextOneBased(1, std::string{kDataset});
            deletePoints.bindInt64OneBased(2, context.observedIsoYearWeek);
            deletePoints.executeAndReset();

            SqliteStatement deleteSnapshots(
                db,
                "DELETE FROM activity_analytics_snapshot WHERE dataset=? AND observed_iso_week=?",
                busyCancellationObserved);
            deleteSnapshots.bindTextOneBased(1, std::string{kDataset});
            deleteSnapshots.bindInt64OneBased(2, context.observedIsoYearWeek);
            deleteSnapshots.executeAndReset();
        }

        void writeMeta(sqlite3* db, const ActivityAnalyticsCaptureContext& context,
                       const std::atomic_bool* busyCancellationObserved) {
            SqliteStatement statement(
                db,
                "INSERT INTO activity_analytics_meta("
                "dataset, schema_version, active_source_revision, baseline_iso_week) "
                "VALUES(?, ?, ?, ?) ON CONFLICT(dataset) DO UPDATE SET "
                "schema_version=excluded.schema_version, "
                "active_source_revision=(SELECT source_revision FROM "
                "activity_analytics_snapshot WHERE dataset=excluded.dataset ORDER BY "
                "observed_iso_week DESC, metric LIMIT 1), "
                "baseline_iso_week=(SELECT MIN(observed_iso_week) FROM "
                "activity_analytics_snapshot WHERE dataset=excluded.dataset), "
                "warning_window_days=CASE WHEN TYPEOF(warning_window_days)='integer' AND "
                "warning_window_days BETWEEN 0 AND 365 THEN warning_window_days ELSE NULL END",
                busyCancellationObserved);
            statement.bindTextOneBased(1, std::string{kDataset});
            statement.bindInt64OneBased(2, SqliteActivityAnalyticsProjection::kSchemaVersion);
            statement.bindTextOneBased(3, context.sourceRevision);
            statement.bindInt64OneBased(4, context.observedIsoYearWeek);
            statement.executeAndReset();
        }

        // The text the initializer stores in activity_analytics_check after it scanned every point
        // (latest revision|point count|highest point id); a start skips both scans while it holds.
        std::string pointsSignature(sqlite3* db, const std::atomic_bool* busyCancellationObserved) {
            SqliteStatement statement(
                db,
                "SELECT COALESCE((SELECT active_source_revision FROM activity_analytics_meta "
                "WHERE dataset=?), '') || '|' || COUNT(*) || '|' || IFNULL(MAX(id), 0) "
                "FROM activity_analytics_point",
                busyCancellationObserved);
            statement.bindTextOneBased(1, std::string{kDataset});
            return statement.step() ? statement.columnText(0) : std::string{};
        }

        bool pointsChecked(sqlite3* db, const std::atomic_bool* busyCancellationObserved) {
            if (!sidecarTableExists(db, "activity_analytics_check", busyCancellationObserved)) {
                return false;
            }
            SqliteStatement checked(db,
                                    "SELECT 1 FROM analytics.activity_analytics_check "
                                    "WHERE dataset=? AND signature=?",
                                    busyCancellationObserved);
            checked.bindTextOneBased(1, std::string{kDataset});
            checked.bindTextOneBased(2, pointsSignature(db, busyCancellationObserved));
            return checked.step();
        }

        void recordPendingRule(sqlite3* db, const std::atomic_bool* busyCancellationObserved) {
            SqliteStatement record(db,
                                   "INSERT OR REPLACE INTO analytics.activity_analytics_rule("
                                   "dataset, pending_closed) VALUES(?, ?)",
                                   busyCancellationObserved);
            record.bindTextOneBased(1, std::string{kDataset});
            record.bindTextOneBased(2, query::closedStatusSqlList());
            record.executeAndReset();
        }

        void recordPointsCheck(sqlite3* db, const std::atomic_bool* busyCancellationObserved) {
            SqliteStatement record(
                db, "UPDATE analytics.activity_analytics_check SET signature=? WHERE dataset=?",
                busyCancellationObserved);
            record.bindTextOneBased(1, pointsSignature(db, busyCancellationObserved));
            record.bindTextOneBased(2, std::string{kDataset});
            record.executeAndReset();
        }

        void writeSnapshot(sqlite3* db, const ActivityAnalyticsCaptureContext& context,
                           const StockMetric& metric,
                           const std::atomic_bool* busyCancellationObserved) {
            SqliteStatement statement(
                db,
                "INSERT INTO activity_analytics_snapshot("
                "dataset, observed_iso_week, metric, source_revision, source_fingerprint, "
                "observed_date, complete, reason) VALUES(?, ?, ?, ?, ?, ?, ?, ?)",
                busyCancellationObserved);
            statement.bindTextOneBased(1, std::string{kDataset});
            statement.bindInt64OneBased(2, context.observedIsoYearWeek);
            statement.bindTextOneBased(3, std::string{metric.key});
            statement.bindTextOneBased(4, context.sourceRevision);
            statement.bindTextOneBased(5, context.sourceFingerprint);
            statement.bindTextOneBased(6, context.observedDate);
            statement.bindInt64OneBased(7, metric.complete ? 1 : 0);
            statement.bindTextOneBased(8, std::string{metric.reason});
            statement.executeAndReset();
        }

        std::string pointInsertSql(const std::string& quotedTable, const StockMetric& metric,
                                   const PersonDimension& person) {
            const std::string deadlineState =
                metric.deadline ? "TRIM(COALESCE(status_execucao_prazo, ''))" : "''";
            const std::string deadlineOffset =
                metric.deadline
                    // Owner 2026-11-12: prazo_limite is never filled (the import sends that
                    // column to status_execucao_prazo); the SAM deadline date is data_limite.
                    ? "CASE WHEN julianday(NULLIF(TRIM(COALESCE(data_limite, '')), '')) "
                      "IS NULL THEN NULL ELSE CAST(julianday(TRIM(data_limite)) - julianday(?) "
                      "AS INTEGER) END"
                    : "NULL";
            const auto registrationWeek = query::canonicalIsoWeekSqlExpression("semana_cadastro");
            // Stock metrics are never issued counts: only the role picks the sector.
            const std::string sectorColumn{
                query::analyticsSectorColumn(domain::AnalyticsMetric::Pending, person.personRole)};
            const auto unassigned = "'" + std::string{domain::kUnassignedDimension} + "'";
            return "INSERT INTO activity_analytics_point("
                   "dataset, observed_iso_week, metric, division, sector, person_role, person, "
                   "registration_iso_week, deadline_source_state, deadline_offset_days, count) "
                   "SELECT 'SSA', ?, '" +
                   std::string{metric.key} +
                   "', division, sector, ?, person, registration_iso_week, deadline_source_state, "
                   "deadline_offset_days, COUNT(DISTINCT numero_ssa) FROM (SELECT numero_ssa, " +
                   query::analyticsDivisionSql(sectorColumn) +
                   " AS division, COALESCE(NULLIF(UPPER(TRIM(" + sectorColumn + ")), ''), " +
                   unassigned + ") AS sector, COALESCE(NULLIF(TRIM(" + std::string{person.column} +
                   "), ''), " + unassigned + ") AS person, " + registrationWeek +
                   " AS registration_iso_week, " + deadlineState + " AS deadline_source_state, " +
                   deadlineOffset + " AS deadline_offset_days FROM " + quotedTable +
                   " WHERE TRIM(COALESCE(numero_ssa, '')) <> '' AND (" +
                   (metric.predicate.empty() ? openStatusPredicate()
                                             : std::string{metric.predicate}) +
                   ")) GROUP BY division, sector, person, registration_iso_week, "
                   "deadline_source_state, deadline_offset_days";
        }

        void writePoints(sqlite3* db, const std::string& quotedTable,
                         const ActivityAnalyticsCaptureContext& context, const StockMetric& metric,
                         const PersonDimension& person,
                         const std::atomic_bool* busyCancellationObserved) {
            SqliteStatement statement(db, pointInsertSql(quotedTable, metric, person),
                                      busyCancellationObserved);
            statement.bindInt64OneBased(1, context.observedIsoYearWeek);
            statement.bindTextOneBased(2, std::string{person.role});
            if (metric.deadline) {
                statement.bindTextOneBased(3, context.observedDate);
            }
            statement.executeAndReset();
        }

    } // namespace

    SqliteActivityAnalyticsProjection::OutdatedSchemaReset
    SqliteActivityAnalyticsProjection::dropOutdatedSchema(
        sqlite3* db, const std::atomic_bool* busyCancellationObserved) {
        // Both lookups are finalized before the drop: an open statement keeps its table
        // (sqlite_master included) locked.
        if (!sidecarTableExists(db, kMetaTable.name, busyCancellationObserved)) {
            return {};
        }
        OutdatedSchemaReset outcome{.dropped = true};
        {
            SqliteStatement outdated(
                db,
                "SELECT CASE WHEN TYPEOF(warning_window_days)='integer' AND "
                "warning_window_days BETWEEN 0 AND 365 THEN warning_window_days END "
                "FROM activity_analytics_meta WHERE dataset=? AND "
                "TYPEOF(schema_version)='integer' AND schema_version<?",
                busyCancellationObserved);
            outdated.bindTextOneBased(1, std::string{kDataset});
            outdated.bindInt64OneBased(2, kSchemaVersion);
            if (!outdated.step()) {
                return {};
            }
            if (sqlite3_column_type(outdated.handle(), 0) == SQLITE_INTEGER) {
                outcome.warningWindowDays = outdated.columnInt64(0);
            }
        }
        // Audit 2026-12-10: with SQLite's result code, so another writer reads as "in use".
        executeSqlScript(db, std::string{kDropSidecarTablesSql}, busyCancellationObserved,
                         "drop outdated analytics schema", "Falha ao inicializar an\xC3\xA1lises");
        return outcome;
    }

    void SqliteActivityAnalyticsProjection::restoreWarningWindow(
        sqlite3* db, const OutdatedSchemaReset& reset,
        const std::atomic_bool* busyCancellationObserved) {
        if (!reset.warningWindowDays.has_value()) {
            return;
        }
        SqliteStatement restore(
            db, "UPDATE activity_analytics_meta SET warning_window_days=? WHERE dataset=?",
            busyCancellationObserved);
        restore.bindInt64OneBased(1, *reset.warningWindowDays);
        restore.bindTextOneBased(2, std::string{kDataset});
        restore.executeAndReset();
    }

    std::string SqliteActivityAnalyticsProjection::resetSidecarSql(sqlite3* db) {
        std::string sql{kDropSidecarTablesSql};
        if (!sidecarTableExists(db, kMetaTable.name, nullptr)) {
            return sql;
        }
        SqliteStatement window(db,
                               "SELECT warning_window_days FROM analytics.activity_analytics_meta "
                               "WHERE dataset=? AND TYPEOF(warning_window_days)='integer' AND "
                               "warning_window_days BETWEEN 0 AND 365");
        window.bindTextOneBased(1, std::string{kDataset});
        if (!window.step()) {
            return sql;
        }
        return sql + "; " + std::string{kMetaTable.ddl} +
               "; INSERT INTO analytics.activity_analytics_meta(dataset, schema_version, "
               "active_source_revision, baseline_iso_week, warning_window_days) VALUES('" +
               std::string{kDataset} + "', " + std::to_string(kResetSchemaVersion) + ", '', 0, " +
               std::to_string(window.columnInt64(0)) + ")";
    }

    bool SqliteActivityAnalyticsProjection::pendingRuleCurrent(
        sqlite3* db, const std::atomic_bool* busyCancellationObserved) {
        if (!sidecarTableExists(db, "activity_analytics_rule", busyCancellationObserved)) {
            return false;
        }
        SqliteStatement rule(db,
                             "SELECT 1 FROM analytics.activity_analytics_rule "
                             "WHERE dataset=? AND pending_closed=?",
                             busyCancellationObserved);
        rule.bindTextOneBased(1, std::string{kDataset});
        rule.bindTextOneBased(2, query::closedStatusSqlList());
        return rule.step();
    }

    ActivityAnalyticsCaptureResult
    SqliteActivityAnalyticsProjection::capture(sqlite3* db, const std::string_view sourceTable,
                                               const ActivityAnalyticsCaptureContext& context,
                                               const std::stop_token& stopToken,
                                               const std::atomic_bool* busyCancellationObserved) {
        if (db == nullptr) {
            throw std::invalid_argument("activity analytics projection requires a database");
        }
        const auto quotedTable = query::quoteTableIdentifier(std::string{sourceTable});
        validateContext(context);
        throwIfCanceled(stopToken);

        const bool ownsTransaction = sqlite3_get_autocommit(db) != 0;
        std::unique_ptr<SqliteWriteTransaction> transaction;
        if (ownsTransaction) {
            transaction = std::make_unique<SqliteWriteTransaction>(db, busyCancellationObserved);
        }
        const auto outdated = dropOutdatedSchema(db, busyCancellationObserved);
        const bool pointTablePresent =
            sidecarTableExists(db, "activity_analytics_point", busyCancellationObserved);
        ensureSchema(db, busyCancellationObserved);
        throwIfCanceled(stopToken);
        if (pointTablePresent && alreadyCaptured(db, context, busyCancellationObserved)) {
            if (transaction) {
                transaction->commit();
            }
            return {false, static_cast<int>(kMetrics.size())};
        }

        // P3 (audit 2026-12-01): an import used to leave the stored scan stale, so the first start
        // after it scanned every point again on the GUI thread (1.8 s measured on the real
        // database). The points written here follow the projection contract, so a history the
        // initializer had checked stays checked; one it never checked stays unchecked.
        const bool checked = pointTablePresent && pointsChecked(db, busyCancellationObserved);
        replaceWeek(db, context, busyCancellationObserved);
        for (const auto& metric : kMetrics) {
            throwIfCanceled(stopToken);
            writeSnapshot(db, context, metric, busyCancellationObserved);
            if (!metric.complete) {
                continue;
            }
            for (const auto& person : kPeople) {
                throwIfCanceled(stopToken);
                writePoints(db, quotedTable, context, metric, person, busyCancellationObserved);
            }
        }
        writeMeta(db, context, busyCancellationObserved);
        restoreWarningWindow(db, outdated, busyCancellationObserved);
        recordPendingRule(db, busyCancellationObserved);
        if (checked) {
            recordPointsCheck(db, busyCancellationObserved);
        }
        if (transaction) {
            transaction->commit();
        }
        return {true, static_cast<int>(kMetrics.size())};
    }

    std::filesystem::path
    SqliteActivityAnalyticsProjection::sidecarPath(const std::filesystem::path& dbPath) {
        constexpr auto kDatabaseExtension = ".db";
        constexpr auto kDatabaseSidecarExtension = ".analytics.db";
        constexpr auto kOtherSidecarSuffix = "-analytics.db";
        // P71 R15: a .db file (any letter case, as Windows names are) keeps <stem>.analytics.db,
        // the name its history already has; any other file keeps its whole name, so ssas.db,
        // ssas.sqlite and ssas get one each. A file that is not .db and already has the old
        // <stem>.analytics.db, with no <stem>.db beside it, keeps it: its weekly history is not
        // left behind. 2026-12-15 (review of omp, agy, pi, MiniMax and Codex): a file that has its
        // own sidecar always keeps it, so it never takes the history of a <stem>.db that was moved
        // away; a disk error counts as "there", which never adopts another file's history.
        auto previous = std::filesystem::path{dbPath}.replace_extension(kDatabaseSidecarExtension);
        if (domain::ascii::uppercase(qt::toUtf8(dbPath.extension())) ==
            domain::ascii::uppercase(kDatabaseExtension)) {
            return previous;
        }
        auto own = std::filesystem::path{dbPath} += kOtherSidecarSuffix;
        std::error_code error;
        const bool ownExists = std::filesystem::exists(own, error) || error;
        const bool databaseBeside =
            std::filesystem::exists(
                std::filesystem::path{dbPath}.replace_extension(kDatabaseExtension), error) ||
            error;
        if (!ownExists && !databaseBeside && std::filesystem::exists(previous, error)) {
            return previous;
        }
        return own;
    }

    void SqliteActivityAnalyticsProjection::attachSidecar(
        sqlite3* db, const std::atomic_bool* busyCancellationObserved) {
        const char* mainFile = sqlite3_db_filename(db, "main");
        if (mainFile == nullptr || *mainFile == '\0') {
            throw std::invalid_argument("activity analytics requires a database file");
        }
        const auto sidecar = sidecarPath(qt::toFileSystemPath(QString::fromUtf8(mainFile)));
        std::string attached = qt::toUtf8(sidecar);
        if (!std::filesystem::exists(sidecar)) {
            bool readOnly = false;
            {
                SqliteStatement queryOnly(db, "PRAGMA query_only", busyCancellationObserved);
                readOnly = queryOnly.step() && queryOnly.columnInt64(0) != 0;
            }
            // A read never creates the file (P104): an empty in-memory schema reads exactly
            // like a new empty sidecar, so the projection reports itself unavailable.
            if (readOnly) {
                attached = ":memory:";
            } else {
                const SqliteConnection created(sidecar, SqliteOpenMode::ReadWriteCreate);
            }
        }
        SqliteStatement attach(db, "ATTACH DATABASE ? AS analytics", busyCancellationObserved);
        attach.bindTextOneBased(1, attached);
        attach.executeAndReset();
    }

    void SqliteActivityAnalyticsProjection::moveTablesOutOfMain(
        sqlite3* db, const std::atomic_bool* busyCancellationObserved) {
        std::string moves;
        for (const auto& table : kTables) {
            SqliteStatement present(
                db, "SELECT 1 FROM main.sqlite_master WHERE type='table' AND name=?",
                busyCancellationObserved);
            present.bindTextOneBased(1, std::string{table.name});
            if (present.step()) {
                const std::string name{table.name};
                moves += std::string{table.ddl} + "; INSERT INTO analytics." + name +
                         " SELECT * FROM main." + name + "; DROP TABLE main." + name + "; ";
            }
        }
        if (!moves.empty()) {
            executeSql(db, std::string{kDropSidecarTablesSql} + "; " + moves,
                       busyCancellationObserved);
        }
    }

    std::string
    SqliteActivityAnalyticsProjection::sourceFingerprint(std::vector<std::string> verifiedSources) {
        std::ranges::sort(verifiedSources);
        Fnv1a fnv;
        fnv.length(verifiedSources.size());
        for (const auto& source : verifiedSources) {
            fnv.length(source.size());
            for (const unsigned char byte : source) {
                fnv.byte(byte);
            }
        }
        return formatFingerprint(fnv.hash);
    }

    std::string SqliteActivityAnalyticsProjection::canonicalSourceFingerprint(
        sqlite3* db, const std::string_view sourceTable, const std::stop_token& stopToken,
        const std::atomic_bool* busyCancellationObserved) {
        if (db == nullptr) {
            throw std::invalid_argument("canonical analytics fingerprint requires a database");
        }
        throwIfCanceled(stopToken);

        std::ostringstream queryText;
        queryText << "SELECT ";
        for (std::size_t index = 0; index < kCanonicalSourceColumns.size(); ++index) {
            if (index > 0) {
                queryText << ", ";
            }
            queryText << query::quoteColumnIdentifier(std::string{kCanonicalSourceColumns[index]});
        }
        queryText << " FROM " << query::quoteTableIdentifier(std::string{sourceTable})
                  << " ORDER BY ";
        for (std::size_t index = 0; index < kCanonicalSourceColumns.size(); ++index) {
            if (index > 0) {
                queryText << ", ";
            }
            const auto column =
                query::quoteColumnIdentifier(std::string{kCanonicalSourceColumns[index]});
            queryText << "TYPEOF(" << column << ") COLLATE BINARY, " << column << " COLLATE BINARY";
        }

        Fnv1a fnv;
        const auto appendValue = [&fnv](const int type, const unsigned char* value,
                                        const std::size_t size) {
            fnv.byte(static_cast<unsigned char>(type));
            fnv.length(size);
            for (std::size_t index = 0; index < size; ++index) {
                fnv.byte(value[index]);
            }
        };
        constexpr std::string_view kFingerprintVersion = "ssa-analytics-canonical-v3";
        appendValue(SQLITE_TEXT, reinterpret_cast<const unsigned char*>(kFingerprintVersion.data()),
                    kFingerprintVersion.size());

        SqliteStatement statement(db, queryText.str(), busyCancellationObserved);
        while (statement.step()) {
            throwIfCanceled(stopToken);
            for (int column = 0; column < statement.columnCount(); ++column) {
                const int type = sqlite3_column_type(statement.handle(), column);
                if (type == SQLITE_NULL) {
                    appendValue(type, nullptr, 0);
                    continue;
                }
                if (type == SQLITE_INTEGER || type == SQLITE_FLOAT) {
                    const std::uint64_t bits =
                        type == SQLITE_INTEGER
                            ? static_cast<std::uint64_t>(
                                  sqlite3_column_int64(statement.handle(), column))
                            : std::bit_cast<std::uint64_t>(
                                  sqlite3_column_double(statement.handle(), column));
                    std::array<unsigned char, sizeof(bits)> encoded{};
                    for (std::size_t index = 0; index < encoded.size(); ++index) {
                        const auto shift = static_cast<int>((encoded.size() - index - 1) * 8);
                        encoded[index] = static_cast<unsigned char>(bits >> shift);
                    }
                    appendValue(type, encoded.data(), encoded.size());
                    continue;
                }
                const int byteCount = sqlite3_column_bytes(statement.handle(), column);
                const auto* value = type == SQLITE_TEXT
                                        ? sqlite3_column_text(statement.handle(), column)
                                        : static_cast<const unsigned char*>(
                                              sqlite3_column_blob(statement.handle(), column));
                appendValue(type, value, static_cast<std::size_t>(byteCount));
            }
            fnv.byte(0xffU);
        }
        throwIfCanceled(stopToken);
        return formatFingerprint(fnv.hash);
    }

} // namespace ssa::infra::sqlite
