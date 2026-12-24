// SqliteActivityAnalyticsProjection: the weekly activity analytics tables kept in a sidecar
// database (attach, schema reset, capture from the SSA table, source fingerprint).

#pragma once

#include <sqlite3.h>

#include <atomic>
#include <filesystem>
#include <optional>
#include <stop_token>
#include <string>
#include <string_view>
#include <vector>

namespace ssa::infra::sqlite {

    struct ActivityAnalyticsCaptureContext final {
        int observedIsoYearWeek{0};
        std::string observedDate;
        std::string sourceRevision;
        std::string sourceFingerprint;
    };

    struct ActivityAnalyticsCaptureResult final {
        bool changed{false};
        int snapshotMetrics{0};
    };

    // The analytics tables are C++ only, so they live in a sidecar file attached as schema
    // "analytics" and the main database keeps exactly the schema the Python app writes.
    // Unqualified table names resolve to the sidecar once main no longer has them.
    // With a rollback journal (the default) one transaction commits both files atomically
    // through a super-journal. In WAL mode each file commits on its own: a crash between them
    // can leave the current week of the sidecar one import behind main, and the next capture of
    // that week replaces it; each file stays consistent by itself.
    class SqliteActivityAnalyticsProjection final {
      public:
        // Stored in activity_analytics_meta; the initializer restarts the history when the
        // stored version is older. 2: requesters are filed under the issuing sector (1 used
        // the executing one).
        static constexpr int kSchemaVersion = 2;

        // <dir>/<stem>.analytics.db for <dir>/<stem>.db; <dir>/<name>-analytics.db for any other
        // <dir>/<name>, so two databases that differ only by extension never share one.
        [[nodiscard]] static std::filesystem::path sidecarPath(const std::filesystem::path& dbPath);

        // Attaches the sidecar of the main database file as "analytics", creating an empty one
        // when missing. Must run outside a transaction; ATTACH reads the main schema, so it
        // waits on a locked database like any other statement.
        static void attachSidecar(sqlite3* db,
                                  const std::atomic_bool* busyCancellationObserved = nullptr);

        // Moves the analytics tables an older build kept in main into the attached sidecar,
        // replacing whatever the sidecar held: main was the authoritative copy until now.
        static void moveTablesOutOfMain(sqlite3* db,
                                        const std::atomic_bool* busyCancellationObserved = nullptr);

        // Drops every sidecar table.
        static constexpr std::string_view kDropSidecarTablesSql =
            "DROP TABLE IF EXISTS analytics.activity_analytics_check; "
            "DROP TABLE IF EXISTS analytics.activity_analytics_rule; "
            "DROP TABLE IF EXISTS analytics.activity_analytics_point; "
            "DROP TABLE IF EXISTS analytics.activity_analytics_snapshot; "
            "DROP TABLE IF EXISTS analytics.activity_analytics_meta";

        // Points captured by an older schema cannot be corrected in place (they hold no SSA
        // numbers), so the stock history restarts: every sidecar table is dropped. The user's
        // warning window survives the reset through restoreWarningWindow after the next capture.
        struct OutdatedSchemaReset final {
            bool dropped{false};
            std::optional<long long> warningWindowDays;
        };
        [[nodiscard]] static OutdatedSchemaReset
        dropOutdatedSchema(sqlite3* db, const std::atomic_bool* busyCancellationObserved = nullptr);
        static void
        restoreWarningWindow(sqlite3* db, const OutdatedSchemaReset& reset,
                             const std::atomic_bool* busyCancellationObserved = nullptr);

        // The SQL of a database reset: kDropSidecarTablesSql and, when the user stored a warning
        // window, a metadata row of an outdated schema that carries it, which the next start or
        // import reads through dropOutdatedSchema (review 2026-12-24: the reset erased it).
        [[nodiscard]] static std::string resetSidecarSql(sqlite3* db);

        // Restarts an outdated history first, so every caller (startup or import) gets it.
        [[nodiscard]] static ActivityAnalyticsCaptureResult
        capture(sqlite3* db, std::string_view sourceTable,
                const ActivityAnalyticsCaptureContext& context,
                const std::stop_token& stopToken = {},
                const std::atomic_bool* busyCancellationObserved = nullptr);

        // P137 (owner 2026-12-01): every capture stores the pending rule it used (the domain closed
        // codes); a start captures the current week once more while the stored one differs.
        [[nodiscard]] static bool
        pendingRuleCurrent(sqlite3* db, const std::atomic_bool* busyCancellationObserved = nullptr);

        [[nodiscard]] static std::string
        sourceFingerprint(std::vector<std::string> verifiedSources);

        [[nodiscard]] static std::string
        canonicalSourceFingerprint(sqlite3* db, std::string_view sourceTable,
                                   const std::stop_token& stopToken = {},
                                   const std::atomic_bool* busyCancellationObserved = nullptr);
    };

} // namespace ssa::infra::sqlite
