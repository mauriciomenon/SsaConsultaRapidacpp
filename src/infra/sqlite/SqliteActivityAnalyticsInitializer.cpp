// Implementation of SqliteActivityAnalyticsInitializer: write lock, sidecar attach, outdated
// schema reset, baseline classification and capture, in one transaction.

#include "infra/sqlite/SqliteActivityAnalyticsInitializer.h"

#include "diagnostics/StartupTrace.h"
#include "domain/ActivityAnalyticsTypes.h"
#include "infra/sqlite/SqliteConnection.h"
#include "infra/sqlite/SqliteDatabaseWriteLock.h"
#include "infra/sqlite/SqliteProgressHandler.h"
#include "ports/OperationError.h"
#include "query/ActivityAnalyticsSqlBuilder.h"

#include <QDebug>
#include <QString>

#include <chrono>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

namespace ssa::infra::sqlite {

    namespace {

        constexpr std::string_view kDataset = "SSA";
        constexpr int kSchemaVersion = SqliteActivityAnalyticsProjection::kSchemaVersion;
        constexpr int kMetricCount = 6;

        enum class BaselineState { Fresh, Ready, RepairCurrent };

        struct Baseline final {
            BaselineState state{};
            // Set when the points were scanned in full and the history is Ready: stored, it lets
            // the next start skip that scan while the points stay the same.
            std::string checkedPoints;
            int lastWeek{0};
        };

        Baseline classifyBaseline(sqlite3* db, const int observedIsoYearWeek,
                                  const std::atomic_bool* busyCancellationObserved) {
            SqliteStatement tables(
                db,
                "SELECT SUM(name='activity_analytics_meta'), "
                "SUM(name='activity_analytics_snapshot'), "
                "SUM(name='activity_analytics_point'), SUM(name='activity_analytics_check') "
                "FROM analytics.sqlite_master WHERE type='table' "
                "AND name IN ('activity_analytics_meta', 'activity_analytics_snapshot', "
                "'activity_analytics_point', 'activity_analytics_check')",
                busyCancellationObserved);
            if (!tables.step()) {
                throw ports::OperationError("Falha ao inicializar an\xC3\xA1lises",
                                            "analytics table inventory returned no row");
            }
            const bool hasMeta = tables.columnInt64(0) == 1;
            const bool hasSnapshot = tables.columnInt64(1) == 1;
            const bool hasPoint = tables.columnInt64(2) == 1;
            const bool hasCheck = tables.columnInt64(3) == 1;
            const int tableCount = static_cast<int>(hasMeta) + static_cast<int>(hasSnapshot) +
                                   static_cast<int>(hasPoint);
            if (tableCount == 0) {
                return {BaselineState::Fresh, {}};
            }
            if (!hasMeta || !hasSnapshot || (tableCount != 2 && tableCount != 3)) {
                throw ports::OperationError(
                    "Falha ao inicializar an\xC3\xA1lises",
                    "activity analytics schema is partial and cannot be repaired safely");
            }

            SqliteStatement weeks(
                db,
                "SELECT MAX(CASE WHEN TYPEOF(observed_iso_week)='integer' THEN "
                "observed_iso_week END), COUNT(*), COUNT(DISTINCT metric), "
                "COALESCE(SUM(CASE WHEN metric IN ('partial_attention','spg','apg','apl',"
                "'pending','pending_deadline') THEN 1 ELSE 0 END),0), "
                "COUNT(DISTINCT source_revision), COALESCE(SUM(CASE WHEN "
                "TYPEOF(source_revision)='text' AND LENGTH(source_revision)>0 THEN 1 ELSE 0 "
                "END),0), COUNT(DISTINCT source_fingerprint), COALESCE(SUM(CASE WHEN "
                "TYPEOF(source_fingerprint)='text' AND LENGTH(source_fingerprint)>0 THEN 1 "
                "ELSE 0 END),0), COUNT(DISTINCT observed_date), COALESCE(SUM(CASE WHEN "
                "TYPEOF(observed_date)='text' AND LENGTH(observed_date)=10 AND "
                "DATE(observed_date)=observed_date THEN 1 ELSE 0 END),0), "
                "COALESCE(SUM(CASE WHEN TYPEOF(complete)='integer' AND TYPEOF(reason)='text' "
                "AND ((metric='partial_attention' AND complete=0 AND reason<>'') OR "
                "(metric IN ('spg','apg','apl','pending','pending_deadline') AND complete=1 "
                "AND reason='')) THEN 1 ELSE 0 END),0), COALESCE(SUM(CASE WHEN "
                "TYPEOF(observed_iso_week)='integer' THEN 1 ELSE 0 END),0), "
                "MIN(source_revision), "
                "MIN(observed_date) "
                "FROM activity_analytics_snapshot WHERE dataset=? GROUP BY observed_iso_week "
                "ORDER BY observed_iso_week",
                busyCancellationObserved);
            weeks.bindTextOneBased(1, std::string{kDataset});
            int weekCount = 0;
            int firstWeek = 0;
            int lastWeek = 0;
            std::string latestSourceRevision;
            bool currentInvalid = false;
            while (weeks.step()) {
                const int week = static_cast<int>(weeks.columnInt64(0));
                if (sqlite3_column_type(weeks.handle(), 0) != SQLITE_INTEGER) {
                    throw ports::OperationError(
                        "Falha ao inicializar an\xC3\xA1lises",
                        "activity analytics snapshot ISO week is not stored as INTEGER");
                }
                if (weekCount == 0) {
                    firstWeek = week;
                }
                lastWeek = week;
                latestSourceRevision = weeks.columnText(12);
                ++weekCount;
                const domain::IsoWeek isoWeek{week / 100, week % 100};
                const auto dateWeek = domain::isoWeekForDate(weeks.columnText(13));
                const bool valid =
                    domain::isValidIsoWeek(isoWeek) && weeks.columnInt64(1) == kMetricCount &&
                    weeks.columnInt64(2) == kMetricCount && weeks.columnInt64(3) == kMetricCount &&
                    weeks.columnInt64(4) == 1 && weeks.columnInt64(5) == kMetricCount &&
                    weeks.columnInt64(6) == 1 && weeks.columnInt64(7) == kMetricCount &&
                    weeks.columnInt64(8) == 1 && weeks.columnInt64(9) == kMetricCount &&
                    weeks.columnInt64(10) == kMetricCount &&
                    weeks.columnInt64(11) == kMetricCount && dateWeek.has_value() &&
                    domain::toIsoYearWeek(*dateWeek) == week;
                if (valid) {
                    continue;
                }
                if (week != observedIsoYearWeek) {
                    throw ports::OperationError(
                        "Falha ao inicializar an\xC3\xA1lises",
                        "activity analytics historical snapshot is invalid for ISO week " +
                            std::to_string(week));
                }
                currentInvalid = true;
            }
            if (weekCount == 0) {
                throw ports::OperationError("Falha ao inicializar an\xC3\xA1lises",
                                            "activity analytics snapshot history is empty");
            }

            SqliteStatement meta(
                db,
                "SELECT schema_version, active_source_revision, baseline_iso_week, "
                "warning_window_days FROM "
                "activity_analytics_meta WHERE dataset=?",
                busyCancellationObserved);
            meta.bindTextOneBased(1, std::string{kDataset});
            bool validMeta = false;
            if (meta.step()) {
                const int baselineWeek = static_cast<int>(meta.columnInt64(2));
                const domain::IsoWeek baseline{baselineWeek / 100, baselineWeek % 100};
                validMeta = sqlite3_column_type(meta.handle(), 0) == SQLITE_INTEGER &&
                            sqlite3_column_type(meta.handle(), 1) == SQLITE_TEXT &&
                            sqlite3_column_type(meta.handle(), 2) == SQLITE_INTEGER &&
                            (sqlite3_column_type(meta.handle(), 3) == SQLITE_NULL ||
                             (sqlite3_column_type(meta.handle(), 3) == SQLITE_INTEGER &&
                              domain::isValidWarningWindowDays(meta.columnInt64(3)))) &&
                            meta.columnInt64(0) == kSchemaVersion && !meta.columnText(1).empty() &&
                            meta.columnText(1) == latestSourceRevision &&
                            baselineWeek == firstWeek && domain::isValidIsoWeek(baseline) &&
                            !meta.step();
            }
            if (!hasPoint) {
                if (weekCount != 1 || firstWeek != observedIsoYearWeek) {
                    throw ports::OperationError(
                        "Falha ao inicializar an\xC3\xA1lises",
                        "activity analytics point table is missing for historical snapshots");
                }
                return {BaselineState::RepairCurrent, {}};
            }
            const bool metaRepairable = !validMeta && weekCount == 1 &&
                                        firstWeek == observedIsoYearWeek &&
                                        lastWeek == observedIsoYearWeek;
            const bool currentRepairable =
                (currentInvalid || metaRepairable) && observedIsoYearWeek == lastWeek;
            SqliteStatement pointSchema(
                db,
                "SELECT dataset, observed_iso_week, metric, division, sector, person_role, "
                "person, registration_iso_week, deadline_source_state, deadline_offset_days, "
                "count FROM activity_analytics_point LIMIT 0",
                busyCancellationObserved);
            static_cast<void>(pointSchema.step());
            // Points change only through a capture (startup or import), which also changes this
            // signature. The two scans below read every point (0.5 s at 160 000 points, growing
            // each week), so a valid history already scanned at an earlier start skips them.
            // shortcut: an edit that keeps the revision, the row count and the highest id (an
            // UPDATE in place by another tool) is not rescanned; scan on a schedule if the
            // sidecar ever gets another writer.
            SqliteStatement points(
                db, "SELECT COUNT(*), IFNULL(MAX(id), 0) FROM activity_analytics_point",
                busyCancellationObserved);
            if (!points.step()) {
                throw ports::OperationError("Falha ao inicializar an\xC3\xA1lises",
                                            "analytics point count returned no row");
            }
            const std::string signature = latestSourceRevision + '|' +
                                          std::to_string(points.columnInt64(0)) + '|' +
                                          std::to_string(points.columnInt64(1));
            if (validMeta && !currentInvalid && hasCheck) {
                SqliteStatement checked(
                    db, "SELECT 1 FROM activity_analytics_check WHERE dataset=? AND signature=?",
                    busyCancellationObserved);
                checked.bindTextOneBased(1, std::string{kDataset});
                checked.bindTextOneBased(2, signature);
                if (checked.step()) {
                    return {BaselineState::Ready, {}, lastWeek};
                }
            }
            const auto registrationWeek =
                query::canonicalIsoWeekSqlExpression("points.registration_iso_week");
            SqliteStatement invalidPoint(
                db,
                "SELECT 1 FROM activity_analytics_point AS points LEFT JOIN "
                "activity_analytics_snapshot AS snapshots ON snapshots.dataset=points.dataset "
                "AND snapshots.observed_iso_week=points.observed_iso_week AND "
                "snapshots.metric=points.metric WHERE points.dataset=? AND "
                "(?=0 OR points.observed_iso_week IS NOT ?) AND ("
                "snapshots.metric IS NULL OR snapshots.complete<>1 OR points.metric NOT IN "
                "('spg','apg','apl','pending','pending_deadline') OR points.person_role NOT IN "
                "('requester','planner','executor') OR TYPEOF(points.metric)<>'text' OR "
                "TYPEOF(points.person_role)<>'text' OR TYPEOF(points.observed_iso_week)<>"
                "'integer' OR TYPEOF(points.division)<>'text' OR points.division='' OR "
                "TYPEOF(points.sector)<>'text' OR points.sector='' OR TYPEOF(points.person)<>"
                "'text' OR points.person='' OR TYPEOF(points.deadline_source_state)<>'text' OR "
                "TYPEOF(points.count)<>'integer' OR points.count<=0 OR "
                "(points.registration_iso_week IS NOT NULL AND "
                "TYPEOF(points.registration_iso_week)<>'integer') OR "
                "(points.registration_iso_week IS NOT NULL AND " +
                    registrationWeek +
                    " IS NULL) OR (points.deadline_offset_days IS NOT NULL AND "
                    "TYPEOF(points.deadline_offset_days)<>'integer') OR "
                    "(points.metric<>'pending_deadline' AND "
                    "(points.deadline_source_state<>'' OR "
                    "points.deadline_offset_days IS NOT NULL))) LIMIT 1",
                busyCancellationObserved);
            invalidPoint.bindTextOneBased(1, std::string{kDataset});
            invalidPoint.bindInt64OneBased(2, currentRepairable ? 1 : 0);
            invalidPoint.bindInt64OneBased(3, observedIsoYearWeek);
            if (invalidPoint.step()) {
                throw ports::OperationError(
                    "Falha ao inicializar an\xC3\xA1lises",
                    "activity analytics point content violates the projection contract");
            }
            SqliteStatement duplicatePoint(
                db,
                "SELECT 1 FROM activity_analytics_point WHERE dataset=? AND "
                "(?=0 OR observed_iso_week IS NOT ?) GROUP BY dataset, "
                "observed_iso_week, metric, division, sector, person_role, person, "
                "registration_iso_week, deadline_source_state, deadline_offset_days "
                "HAVING COUNT(*)>1 LIMIT 1",
                busyCancellationObserved);
            duplicatePoint.bindTextOneBased(1, std::string{kDataset});
            duplicatePoint.bindInt64OneBased(2, currentRepairable ? 1 : 0);
            duplicatePoint.bindInt64OneBased(3, observedIsoYearWeek);
            if (duplicatePoint.step()) {
                throw ports::OperationError("Falha ao inicializar an\xC3\xA1lises",
                                            "activity analytics point groups contain duplicates");
            }
            if (currentInvalid) {
                if (!currentRepairable) {
                    throw ports::OperationError(
                        "Falha ao inicializar an\xC3\xA1lises",
                        "activity analytics repair target is not the latest snapshot");
                }
                return {BaselineState::RepairCurrent, {}};
            }
            if (!validMeta) {
                if (!metaRepairable) {
                    throw ports::OperationError(
                        "Falha ao inicializar an\xC3\xA1lises",
                        "activity analytics metadata is invalid for historical snapshots");
                }
                return {BaselineState::RepairCurrent, {}};
            }
            return {BaselineState::Ready, signature, lastWeek};
        }

    } // namespace

    SqliteActivityAnalyticsInitializer::SqliteActivityAnalyticsInitializer(
        std::filesystem::path dbPath, const int observedIsoYearWeek, std::string observedDate)
        : dbPath_(std::move(dbPath)), observedIsoYearWeek_(observedIsoYearWeek),
          observedDate_(std::move(observedDate)) {}

    // Worker only (P148 o7): at startup a writer of this same program (the derived count summary
    // of the first page) can hold the lock for a moment. Wait for it up to 5 s, as that summary
    // retries after 1 s, and keep the lock once taken; a lock that cannot be read (permission)
    // still fails at once. Stress test 2026-12-10: a writer that holds the lock longer, or a
    // reader that refuses the commit, no longer closes the analytics for the session: nothing is
    // written and false lets the caller prepare again later.
    bool SqliteActivityAnalyticsInitializer::prepare(const std::stop_token& stopToken) const {
        throwIfCanceled(stopToken);
        std::optional<SqliteDatabaseWriteLock> writeLock(std::in_place, dbPath_);
        for (int attempt = 1; attempt < 20 && !writeLock->acquired() &&
                              writeLock->error() == QLockFile::LockFailedError;
             ++attempt) {
            std::this_thread::sleep_for(std::chrono::milliseconds{250});
            throwIfCanceled(stopToken);
            writeLock.emplace(dbPath_);
        }
        const auto inUse = [](const std::string_view diagnostic) {
            qWarning().noquote() << "Activity analytics not prepared, the database is in use; "
                                    "opening the Analises menu tries again:"
                                 << QString::fromUtf8(diagnostic.data(),
                                                      static_cast<qsizetype>(diagnostic.size()));
            return false;
        };
        if (!writeLock->acquired()) {
            if (writeLock->error() == QLockFile::LockFailedError) {
                return inUse(writeLock->diagnostic());
            }
            throw ports::OperationError("Falha ao inicializar an\xC3\xA1lises",
                                        std::string{writeLock->diagnostic()});
        }
        try {
            static_cast<void>(
                initializeLocked(dbPath_, observedIsoYearWeek_, observedDate_, stopToken));
        } catch (const ports::OperationError& error) {
            if (!isDatabaseLocked(error)) {
                throw;
            }
            return inUse(error.diagnostic());
        }
        return true;
    }

    ActivityAnalyticsCaptureResult SqliteActivityAnalyticsInitializer::initialize(
        const std::filesystem::path& dbPath, const int observedIsoYearWeek,
        std::string observedDate, const std::stop_token& stopToken) {
        throwIfCanceled(stopToken);
        const SqliteDatabaseWriteLock writeLock(dbPath);
        if (!writeLock.acquired()) {
            throwIfCanceled(stopToken);
            throw ports::OperationError("Falha ao inicializar an\xC3\xA1lises",
                                        std::string{writeLock.diagnostic()});
        }
        return initializeLocked(dbPath, observedIsoYearWeek, std::move(observedDate), stopToken);
    }

    ActivityAnalyticsCaptureResult SqliteActivityAnalyticsInitializer::initializeLocked(
        const std::filesystem::path& dbPath, const int observedIsoYearWeek,
        std::string observedDate, const std::stop_token& stopToken) {
        SqliteConnection connection(dbPath, SqliteOpenMode::ReadWrite);
        SqliteBusyHandler busy(connection.handle(), stopToken);
        SqliteProgressHandler progress(connection.handle(), stopToken);
        SqliteActivityAnalyticsProjection::attachSidecar(connection.handle(),
                                                         busy.cancellationObserved());
        // Owner 2026-12-09: analytics locked at startup, third time. This transaction reads the
        // main database and writes the sidecar, and on most starts it writes nothing. Begun as
        // IMMEDIATE it reserved both files, so its COMMIT needed the exclusive lock on the main
        // database as well and gave up after the 3 s wait behind any list or count reading it
        // ("database is locked", analytics closed for the session). Deferred, it locks for
        // writing only what it writes; the write lock above keeps every other writer out.
        SqliteWriteTransaction transaction(connection.handle(), busy.cancellationObserved(),
                                           SqliteWriteBegin::Deferred);
        SqliteActivityAnalyticsProjection::moveTablesOutOfMain(connection.handle(),
                                                               busy.cancellationObserved());
        throwIfCanceled(stopToken);
        // Dropped before classifying, so an outdated history never reads as Ready.
        const auto outdated = SqliteActivityAnalyticsProjection::dropOutdatedSchema(
            connection.handle(), busy.cancellationObserved());
        if (outdated.dropped) {
            diagnostics::traceStartupEvent("analytics_schema_reset",
                                           "thread=worker version=" +
                                               std::to_string(kSchemaVersion));
        }
        diagnostics::traceStartupEvent("analytics_classify_start", "thread=worker");
        const auto baseline =
            classifyBaseline(connection.handle(), observedIsoYearWeek, busy.cancellationObserved());
        const std::string_view baselineName = [state = baseline.state] {
            switch (state) {
            case BaselineState::Fresh:
                return std::string_view{"fresh"};
            case BaselineState::Ready:
                return std::string_view{"ready"};
            case BaselineState::RepairCurrent:
                return std::string_view{"repair_current"};
            }
            return std::string_view{"unknown"};
        }();
        const bool pointsScanned = !baseline.checkedPoints.empty();
        diagnostics::traceStartupEvent("analytics_classified",
                                       "thread=worker state=" + std::string{baselineName} +
                                           (pointsScanned ? " points=scanned" : ""));
        if (baseline.state == BaselineState::Ready) {
            const bool recapture = baseline.lastWeek == observedIsoYearWeek &&
                                   !SqliteActivityAnalyticsProjection::pendingRuleCurrent(
                                       connection.handle(), busy.cancellationObserved());
            // Stress test 2026-12-10: the check row only spares the next start the point scan,
            // so a reader that refuses its commit must not close valid analytics. A write made
            // before it (tables moved out of main) still has to commit. Audit 2026-12-10: nor a
            // writer that refuses the row itself (its CREATE or INSERT).
            const bool checkRowOnly =
                !recapture && pointsScanned &&
                sqlite3_txn_state(connection.handle(), nullptr) != SQLITE_TXN_WRITE;
            try {
                if (pointsScanned) {
                    SqliteStatement create(
                        connection.handle(),
                        "CREATE TABLE IF NOT EXISTS analytics.activity_analytics_check("
                        "dataset TEXT PRIMARY KEY NOT NULL, signature TEXT NOT NULL)",
                        busy.cancellationObserved());
                    create.executeAndReset();
                    SqliteStatement record(
                        connection.handle(),
                        "INSERT OR REPLACE INTO analytics.activity_analytics_check("
                        "dataset, signature) VALUES(?, ?)",
                        busy.cancellationObserved());
                    record.bindTextOneBased(1, std::string{kDataset});
                    record.bindTextOneBased(2, baseline.checkedPoints);
                    record.executeAndReset();
                }
                if (!recapture) {
                    transaction.commit();
                    return {};
                }
            } catch (const ports::OperationError& error) {
                if (!checkRowOnly || !isDatabaseLocked(error)) {
                    throw;
                }
                transaction.rollback();
                qWarning().noquote()
                    << "Activity analytics check not stored, the database is in use; the "
                       "next start scans the points again:"
                    << QString::fromStdString(error.diagnostic());
                return {};
            }
            // P137 (owner 2026-12-01): the current week was captured with another pending rule
            // (SCC counted as open before); drop its snapshot so the capture below writes it once
            // more. Older weeks keep their counts.
            SqliteStatement stale(connection.handle(),
                                  "DELETE FROM analytics.activity_analytics_snapshot "
                                  "WHERE dataset=? AND observed_iso_week=?",
                                  busy.cancellationObserved());
            stale.bindTextOneBased(1, std::string{kDataset});
            stale.bindInt64OneBased(2, observedIsoYearWeek);
            stale.executeAndReset();
            diagnostics::traceStartupEvent("analytics_pending_rule_recapture", "thread=worker");
        }

        throwIfCanceled(stopToken);
        const auto fingerprint = SqliteActivityAnalyticsProjection::canonicalSourceFingerprint(
            connection.handle(), "ssa_table", stopToken, busy.cancellationObserved());
        ActivityAnalyticsCaptureContext context{
            .observedIsoYearWeek = observedIsoYearWeek,
            .observedDate = std::move(observedDate),
            .sourceRevision = "baseline-" + fingerprint,
            .sourceFingerprint = fingerprint,
        };
        diagnostics::traceStartupEvent("analytics_capture_start", "thread=worker");
        const auto result = SqliteActivityAnalyticsProjection::capture(
            connection.handle(), "ssa_table", context, stopToken, busy.cancellationObserved());
        diagnostics::traceStartupEvent("analytics_capture_end", "thread=worker");
        throwIfCanceled(stopToken);
        SqliteActivityAnalyticsProjection::restoreWarningWindow(connection.handle(), outdated,
                                                                busy.cancellationObserved());
        transaction.commit();
        return result;
    }

} // namespace ssa::infra::sqlite
