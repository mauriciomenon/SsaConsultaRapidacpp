// Implementation of the derivadas sync: schema creation, comparison with the stored graph and
// the write of the sync run and the ssa_derivada_* tables.

#include "infra/sqlite/SqliteDerivadasSync.h"

#include "domain/SsaImportPolicy.h"
#include "infra/import/DerivadasSourceReader.h"
#include "infra/sqlite/SqliteConnection.h"
#include "infra/sqlite/SqliteDerivationGraphReader.h"

#include <QDateTime>
#include <QDebug>
#include <QFile>

#include <algorithm>
#include <exception>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <system_error>
#include <tuple>
#include <utility>

namespace ssa::infra::sqlite {

    namespace {

        namespace derivation = domain::derivation;

        constexpr const char* kActor = "importer-derivadas-sync";

        std::string utcNow() {
            return QDateTime::currentDateTimeUtc()
                .toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))
                .toStdString();
        }

        bool hasText(const std::optional<std::string>& value) {
            return value && !domain::SsaImportPolicy::stripPythonWhitespace(*value).empty();
        }

        void bindLabel(SqliteStatement& statement, const int index,
                       const std::optional<std::string>& label) {
            if (label) {
                statement.bindTextOneBased(index, *label);
            } else {
                statement.bindNullOneBased(index);
            }
        }

        void bindOptionalInt(SqliteStatement& statement, const int index,
                             const std::optional<int> value) {
            if (value) {
                statement.bindInt64OneBased(index, *value);
            } else {
                statement.bindNullOneBased(index);
            }
        }

        std::optional<int> optionalInt(const SqliteStatement& statement, const int column) {
            if (sqlite3_column_type(statement.handle(), column) == SQLITE_NULL) {
                return std::nullopt;
            }
            return static_cast<int>(statement.columnInt64(column));
        }

        bool syncTablesExist(sqlite3* db, const std::atomic_bool* busy) {
            SqliteStatement statement(
                db,
                "SELECT COUNT(*) FROM sqlite_master WHERE type = 'table' AND name IN "
                "('ssa_derivada_matrix', 'ssa_derivada_source', 'ssa_derivada_closure', "
                "'ssa_derivada_summary', 'ssa_derivada_sync_run')",
                busy);
            return statement.step() && statement.columnInt64(0) == 5;
        }

        void createSyncSchema(sqlite3* db, const std::atomic_bool* busyCancellationObserved) {
            QFile file(QStringLiteral(":/sql/derivadas_schema.sql"));
            if (!file.open(QIODevice::ReadOnly)) {
                throw std::runtime_error("cannot read the derivadas schema resource: " +
                                         file.errorString().toStdString());
            }
            // A CRLF checkout must not change the stored DDL text.
            executeSqlScript(db, file.readAll().replace("\r", "").toStdString(),
                             busyCancellationObserved);
        }

        std::vector<derivation::ClosureRow> readStoredClosure(sqlite3* db,
                                                              const std::atomic_bool* busy) {
            SqliteStatement statement(
                db,
                "SELECT ancestor_ssa, descendant_ssa, min_distance, max_distance, path_count "
                "FROM ssa_derivada_closure ORDER BY ancestor_ssa, descendant_ssa",
                busy);
            std::vector<derivation::ClosureRow> rows;
            while (statement.step()) {
                rows.push_back({statement.columnText(0), statement.columnText(1),
                                static_cast<int>(statement.columnInt64(2)),
                                static_cast<int>(statement.columnInt64(3)),
                                statement.columnInt64(4)});
            }
            return rows;
        }

        std::vector<derivation::SummaryRow> readStoredSummary(sqlite3* db,
                                                              const std::atomic_bool* busy) {
            SqliteStatement statement(
                db,
                "SELECT ssa, direct_parents_count, direct_children_count, ancestors_count, "
                "descendants_count, level_from_root_min, level_from_root_max, "
                "levels_above_max, levels_below_max, component_size, has_cycle "
                "FROM ssa_derivada_summary ORDER BY ssa",
                busy);
            std::vector<derivation::SummaryRow> rows;
            while (statement.step()) {
                const auto count = [&](const int column) {
                    return static_cast<int>(statement.columnInt64(column));
                };
                rows.push_back({statement.columnText(0), count(1), count(2), count(3), count(4),
                                optionalInt(statement, 5), optionalInt(statement, 6), count(7),
                                count(8), count(9), statement.columnInt64(10) != 0});
            }
            return rows;
        }

        using SourceKey = std::tuple<std::string, std::string, std::string>;
        using SourceValue = std::tuple<unsigned, int, std::optional<std::string>>;

        // Python _unchanged_materialization: the last run is 'ok', the active managed sources
        // equal the inputs, and matrix, fingerprint, closure and summary match what the sync
        // would write.
        bool materializationUnchanged(sqlite3* db,
                                      const std::vector<derivation::SourceEdge>& sources,
                                      const std::set<std::string>& managed,
                                      const std::atomic_bool* busy,
                                      const std::stop_token& stopToken) {
            SqliteStatement latest(db,
                                   "SELECT status, graph_fingerprint FROM ssa_derivada_sync_run "
                                   "ORDER BY sync_run_id DESC LIMIT 1",
                                   busy);
            if (!latest.step() || latest.columnText(0) != "ok" ||
                sqlite3_column_type(latest.handle(), 1) == SQLITE_NULL ||
                latest.columnText(1).empty()) {
                return false;
            }
            const auto lastFingerprint = latest.columnText(1);
            // Managed sources must equal the inputs; the others (P189 d: only added to) must
            // already be active with the same values.
            std::map<SourceKey, SourceValue> expected;
            std::map<SourceKey, SourceValue> added;
            for (const auto& edge : sources) {
                auto& value = (managed.contains(edge.sourceName)
                                   ? expected
                                   : added)[{edge.parent, edge.child, edge.sourceName}];
                // A repeated edge without label keeps the earlier label, as the upsert.
                auto label = hasText(edge.label) ? edge.label : std::get<2>(value);
                value = {edge.sourceFlag, edge.relationType, std::move(label)};
            }
            const auto allActive = readStoredSources(db, busy);
            std::map<SourceKey, SourceValue> stored;
            std::map<SourceKey, SourceValue> storedOthers;
            for (const auto& edge : allActive) {
                (managed.contains(edge.sourceName)
                     ? stored
                     : storedOthers)[{edge.parent, edge.child, edge.sourceName}] = {
                    edge.sourceFlag, edge.relationType, edge.label};
            }
            const auto sameValue = [](const SourceValue& input, const SourceValue& storedValue) {
                const auto& [flag, type, label] = input;
                const auto& [storedFlag, storedType, storedLabel] = storedValue;
                return flag == storedFlag && type == storedType &&
                       (!hasText(label) || label == storedLabel);
            };
            if (!std::ranges::equal(
                    expected, stored, [&sameValue](const auto& left, const auto& right) {
                        return left.first == right.first && sameValue(left.second, right.second);
                    })) {
                return false;
            }
            for (const auto& [key, value] : added) {
                const auto found = storedOthers.find(key);
                if (found == storedOthers.end() || !sameValue(value, found->second)) {
                    return false;
                }
            }
            const auto matrix = readStoredMatrix(db, busy);
            const auto fingerprint = derivationGraphFingerprint(matrix);
            if (derivationGraphFingerprint(derivation::mergeSources(allActive)) != fingerprint ||
                lastFingerprint != fingerprint) {
                return false;
            }
            // P68: this check runs on every import; it must stop on cancel like the sync.
            const auto closure =
                derivation::buildClosure(matrix, derivation::kClosureDepthCap, stopToken);
            return readStoredClosure(db, busy) == closure.rows &&
                   readStoredSummary(db, busy) == derivation::buildSummary(matrix, closure);
        }

        // Python _upsert_source_rows: managed sources are deactivated, then every input edge
        // is reactivated; an empty label never replaces a stored one.
        void writeSources(sqlite3* db, const std::vector<derivation::SourceEdge>& sources,
                          const std::set<std::string>& managed, const std::string& timestamp,
                          const std::atomic_bool* busy) {
            SqliteStatement deactivate(db,
                                       "UPDATE ssa_derivada_source SET is_active = 0, "
                                       "last_sync_at = ? WHERE source_name = ? AND is_active = 1",
                                       busy);
            for (const auto& source : managed) {
                deactivate.bindTextOneBased(1, timestamp);
                deactivate.bindTextOneBased(2, source);
                deactivate.executeAndReset();
            }
            SqliteStatement upsert(
                db,
                "INSERT INTO ssa_derivada_source (parent_ssa, child_ssa, source_name, "
                "source_flag, relation_type, relation_raw_label, is_active, first_seen_at, "
                "last_seen_at, last_sync_at) VALUES (?, ?, ?, ?, ?, ?, 1, ?, ?, ?) "
                "ON CONFLICT(parent_ssa, child_ssa, source_name) DO UPDATE SET "
                "source_flag = excluded.source_flag, relation_type = excluded.relation_type, "
                "relation_raw_label = CASE WHEN excluded.relation_raw_label IS NOT NULL AND "
                "trim(excluded.relation_raw_label) <> '' THEN excluded.relation_raw_label "
                "ELSE ssa_derivada_source.relation_raw_label END, is_active = 1, "
                "last_seen_at = excluded.last_seen_at, last_sync_at = excluded.last_sync_at",
                busy);
            for (const auto& edge : sources) {
                upsert.bindTextOneBased(1, edge.parent);
                upsert.bindTextOneBased(2, edge.child);
                upsert.bindTextOneBased(3, edge.sourceName);
                upsert.bindInt64OneBased(4, edge.sourceFlag);
                upsert.bindInt64OneBased(5, edge.relationType);
                bindLabel(upsert, 6, edge.label);
                for (const int index : {7, 8, 9}) {
                    upsert.bindTextOneBased(index, timestamp);
                }
                upsert.executeAndReset();
            }
        }

        // Python _upsert_matrix_rows (not a full rebuild): a stale pair stays inactive.
        void writeMatrix(sqlite3* db, const std::vector<derivation::MatrixEdge>& matrix,
                         const std::string& timestamp, const std::atomic_bool* busy) {
            SqliteStatement upsert(
                db,
                "INSERT INTO ssa_derivada_matrix (parent_ssa, child_ssa, source_flags, "
                "relation_type, relation_raw_label, active, first_seen_at, last_seen_at, "
                "last_sync_at) VALUES (?, ?, ?, ?, ?, 1, ?, ?, ?) "
                "ON CONFLICT(parent_ssa, child_ssa) DO UPDATE SET "
                "source_flags = excluded.source_flags, relation_type = excluded.relation_type, "
                "relation_raw_label = CASE WHEN excluded.relation_raw_label IS NOT NULL AND "
                "trim(excluded.relation_raw_label) <> '' THEN excluded.relation_raw_label "
                "ELSE ssa_derivada_matrix.relation_raw_label END, active = 1, "
                "last_seen_at = excluded.last_seen_at, last_sync_at = excluded.last_sync_at",
                busy);
            std::set<std::pair<std::string, std::string>> activePairs;
            for (const auto& edge : matrix) {
                upsert.bindTextOneBased(1, edge.parent);
                upsert.bindTextOneBased(2, edge.child);
                upsert.bindInt64OneBased(3, edge.sourceFlags);
                upsert.bindInt64OneBased(4, edge.relationType);
                bindLabel(upsert, 5, edge.label);
                for (const int index : {6, 7, 8}) {
                    upsert.bindTextOneBased(index, timestamp);
                }
                upsert.executeAndReset();
                activePairs.emplace(edge.parent, edge.child);
            }
            std::vector<std::pair<std::string, std::string>> stale;
            {
                SqliteStatement pairs(db, "SELECT parent_ssa, child_ssa FROM ssa_derivada_matrix",
                                      busy);
                while (pairs.step()) {
                    if (std::pair pair{pairs.columnText(0), pairs.columnText(1)};
                        !activePairs.contains(pair)) {
                        stale.push_back(std::move(pair));
                    }
                }
            }
            SqliteStatement deactivate(db,
                                       "UPDATE ssa_derivada_matrix SET active = 0, "
                                       "source_flags = 0, last_sync_at = ? "
                                       "WHERE parent_ssa = ? AND child_ssa = ?",
                                       busy);
            for (const auto& [parent, child] : stale) {
                deactivate.bindTextOneBased(1, timestamp);
                deactivate.bindTextOneBased(2, parent);
                deactivate.bindTextOneBased(3, child);
                deactivate.executeAndReset();
            }
        }

        void writeClosureAndSummary(sqlite3* db, const derivation::Closure& closure,
                                    const std::vector<derivation::SummaryRow>& summary,
                                    const std::string& timestamp, const std::atomic_bool* busy) {
            executeSqlScript(
                db, "DELETE FROM ssa_derivada_closure; DELETE FROM ssa_derivada_summary", busy);
            SqliteStatement closureInsert(
                db,
                "INSERT INTO ssa_derivada_closure (ancestor_ssa, descendant_ssa, min_distance, "
                "max_distance, path_count, last_sync_at) VALUES (?, ?, ?, ?, ?, ?)",
                busy);
            for (const auto& row : closure.rows) {
                closureInsert.bindTextOneBased(1, row.ancestor);
                closureInsert.bindTextOneBased(2, row.descendant);
                closureInsert.bindInt64OneBased(3, row.minDistance);
                closureInsert.bindInt64OneBased(4, row.maxDistance);
                closureInsert.bindInt64OneBased(5, row.pathCount);
                closureInsert.bindTextOneBased(6, timestamp);
                closureInsert.executeAndReset();
            }
            SqliteStatement summaryInsert(
                db,
                "INSERT INTO ssa_derivada_summary (ssa, direct_parents_count, "
                "direct_children_count, ancestors_count, descendants_count, level_from_root_min, "
                "level_from_root_max, levels_above_max, levels_below_max, component_size, "
                "has_cycle, last_sync_at) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)",
                busy);
            for (const auto& row : summary) {
                summaryInsert.bindTextOneBased(1, row.ssa);
                summaryInsert.bindInt64OneBased(2, row.directParents);
                summaryInsert.bindInt64OneBased(3, row.directChildren);
                summaryInsert.bindInt64OneBased(4, row.ancestors);
                summaryInsert.bindInt64OneBased(5, row.descendants);
                bindOptionalInt(summaryInsert, 6, row.levelFromRootMin);
                bindOptionalInt(summaryInsert, 7, row.levelFromRootMax);
                summaryInsert.bindInt64OneBased(8, row.levelsAboveMax);
                summaryInsert.bindInt64OneBased(9, row.levelsBelowMax);
                summaryInsert.bindInt64OneBased(10, row.componentSize);
                summaryInsert.bindInt64OneBased(11, row.hasCycle ? 1 : 0);
                summaryInsert.bindTextOneBased(12, timestamp);
                summaryInsert.executeAndReset();
            }
        }

        // Python _finish_sync_run.
        void finishRun(sqlite3* db, const long long runId, const std::string& status,
                       const std::size_t activeEdges, const derivation::Reconciliation& counts,
                       const std::optional<std::string>& fingerprint, const std::string& message,
                       const std::atomic_bool* busy) {
            SqliteStatement update(
                db,
                "UPDATE ssa_derivada_sync_run SET finished_at = ?, status = ?, active_edges = ?, "
                "conflict_count = ?, multiparent_count = ?, orphan_parent_count = ?, "
                "orphan_child_count = ?, cycle_node_count = ?, graph_fingerprint = ?, "
                "message = ? WHERE sync_run_id = ?",
                busy);
            update.bindTextOneBased(1, utcNow());
            update.bindTextOneBased(2, status);
            update.bindInt64OneBased(3, static_cast<long long>(activeEdges));
            update.bindInt64OneBased(4, static_cast<long long>(counts.dbVsSheetConflicts));
            update.bindInt64OneBased(5, static_cast<long long>(counts.multiparentChildren));
            update.bindInt64OneBased(6, static_cast<long long>(counts.orphanParents));
            update.bindInt64OneBased(7, static_cast<long long>(counts.orphanChildren));
            update.bindInt64OneBased(8, static_cast<long long>(counts.cycleNodes));
            bindLabel(update, 9, fingerprint);
            update.bindTextOneBased(10, message);
            update.bindInt64OneBased(11, runId);
            update.executeAndReset();
        }

    } // namespace

    bool derivadasNeedDbOnlySync(sqlite3* db, const std::atomic_bool* busyCancellationObserved) {
        const auto* busy = busyCancellationObserved;
        const auto count = [&](const std::string& sql) {
            SqliteStatement statement(db, sql, busy);
            return statement.step() ? statement.columnInt64(0) : 0;
        };
        if (count("SELECT COUNT(*) FROM sqlite_master WHERE type = 'table' AND "
                  "name = 'ssa_table'") == 0) {
            return false;
        }
        const auto readyTables =
            count("SELECT COUNT(*) FROM sqlite_master WHERE type = 'table' AND name IN "
                  "('ssa_derivada_matrix', 'ssa_derivada_summary', 'ssa_derivada_sync_run')");
        const bool runTable = count("SELECT COUNT(*) FROM sqlite_master WHERE type = 'table' "
                                    "AND name = 'ssa_derivada_sync_run'") != 0;
        std::optional<std::pair<std::string, long long>> latest;
        if (runTable) {
            SqliteStatement statement(db,
                                      "SELECT COALESCE(status, ''), COALESCE(db_edges, 0) "
                                      "FROM ssa_derivada_sync_run "
                                      "ORDER BY sync_run_id DESC LIMIT 1",
                                      busy);
            if (statement.step()) {
                latest.emplace(statement.columnText(0), statement.columnInt64(1));
            }
        }
        if (latest && latest->first != "ok") {
            return true;
        }
        const auto dbEdges = count("SELECT COUNT(*) FROM (SELECT numero_ssa, derivada_de FROM "
                                   "ssa_table WHERE derivada_de IS NOT NULL "
                                   "GROUP BY numero_ssa, derivada_de)");
        if (dbEdges <= 0) {
            return false;
        }
        if (readyTables != 3 || !latest) {
            return true;
        }
        return count("SELECT COUNT(*) FROM ssa_derivada_matrix WHERE active = 1") <= 0 ||
               count("SELECT COUNT(*) FROM ssa_derivada_summary") <= 0 || latest->second != dbEdges;
    }

    void DerivadasSyncInput::add(const importing::DerivadasSourceResult& source,
                                 const std::string& fileName) {
        sheetFilesPassed = true;
        if (!source.recognized()) {
            unrecognizedFiles.push_back(fileName);
        }
        sheetEdges.insert(sheetEdges.end(), source.edges.begin(), source.edges.end());
    }

    DerivadasSyncReport synchronizeDerivadas(sqlite3* db, const DerivadasSyncInput& input,
                                             const std::atomic_bool* busyCancellationObserved,
                                             const std::stop_token& stopToken) {
        const auto* busy = busyCancellationObserved;
        if (stopToken.stop_requested()) {
            throw std::system_error(std::make_error_code(std::errc::operation_canceled),
                                    "derivadas sync canceled");
        }
        if (!input.unrecognizedFiles.empty()) {
            std::string files;
            for (const auto& file : input.unrecognizedFiles) {
                files += (files.empty() ? "" : ", ") + file;
            }
            throw std::runtime_error(
                "Planilha(s) de derivadas sem colunas pai/filho reconhecidas: " + files +
                ". Nenhuma aresta foi alterada.");
        }
        const auto timestamp = utcNow();
        std::vector<std::string> droppedDbEdges;
        auto sources = readDbFieldEdges(db, busy, &droppedDbEdges);
        importing::logDroppedEdges("ssa_table.derivada_de", droppedDbEdges);
        const auto dbEdges = sources.size();
        sources.insert(sources.end(), input.sheetEdges.begin(), input.sheetEdges.end());
        const auto knownSsas = readKnownSsas(db, busy);
        const auto merged = derivation::mergeSources(sources);
        // Only the db_field source is complete (read from every SSA row): an edge missing from it
        // is gone. Owner 2026-12-17 (P189 d): a relation report can be partial ("relatorios
        // parciais de relacoes ... nao incluem varios tipos de relacao"), so its edges are only
        // added or refreshed, never deactivated because one report lacks them; replacing them is
        // a separate action: replaceSheetEdges (P191) makes the sheet source managed too.
        std::set<std::string> managed{std::string{derivation::kSourceDbField}};
        if (input.replaceSheetEdges) {
            managed.emplace(derivation::kSourceSheet);
        }
        DerivadasSyncReport report{false, dbEdges, input.sheetEdges.size(), 0};
        if (syncTablesExist(db, busy) &&
            materializationUnchanged(db, sources, managed, busy, stopToken)) {
            report.unchanged = true;
            return report;
        }
        long long runId = 0;
        {
            SqliteWriteTransaction transaction(db, busy);
            // Inside the transaction: a cancel halfway leaves no part of the tables behind.
            createSyncSchema(db, busy);
            SqliteStatement interrupted(
                db,
                "UPDATE ssa_derivada_sync_run SET status = 'error', finished_at = ?, "
                "message = 'Sincronizacao interrompida antes de concluir' "
                "WHERE status = 'running'",
                busy);
            interrupted.bindTextOneBased(1, timestamp);
            interrupted.executeAndReset();
            // The sources this run read, as Python records them; since 2026-12-17 (P189 d) only
            // db_field of them deactivates what it lacks.
            std::string managedText;
            for (const auto& source : managed) {
                managedText += (managedText.empty() ? "" : ",") + source;
            }
            if (input.sheetFilesPassed && !input.replaceSheetEdges) {
                managedText += "," + std::string{derivation::kSourceSheet};
            }
            SqliteStatement start(
                db,
                "INSERT INTO ssa_derivada_sync_run (mode, actor, managed_sources, started_at, "
                "status, db_edges, sheet_edges, merged_edges) "
                "VALUES ('sync', ?, ?, ?, 'running', ?, ?, ?)",
                busy);
            start.bindTextOneBased(1, kActor);
            start.bindTextOneBased(2, managedText);
            start.bindTextOneBased(3, timestamp);
            start.bindInt64OneBased(4, static_cast<long long>(dbEdges));
            start.bindInt64OneBased(5, static_cast<long long>(input.sheetEdges.size()));
            start.bindInt64OneBased(6, static_cast<long long>(merged.size()));
            start.executeAndReset();
            runId = sqlite3_last_insert_rowid(db);
            transaction.commit();
        }

        try {
            SqliteWriteTransaction transaction(db, busy);
            writeSources(db, sources, managed, timestamp, busy);
            writeMatrix(db, derivation::mergeSources(readStoredSources(db, busy)), timestamp, busy);
            const auto active = readStoredMatrix(db, busy);
            const auto fingerprint = derivationGraphFingerprint(active);
            const auto closure =
                derivation::buildClosure(active, derivation::kClosureDepthCap, stopToken);
            writeClosureAndSummary(db, closure, derivation::buildSummary(active, closure),
                                   timestamp, busy);
            finishRun(db, runId, "ok", active.size(),
                      derivation::reconcile(knownSsas, active, sources), fingerprint,
                      R"({"graph_fingerprint": ")" + fingerprint + R"("})", busy);
            transaction.commit();
            report.activeEdges = active.size();
            return report;
        } catch (...) {
            // The transaction above rolled back; the run row records the failure, and a
            // failure to record it must not hide the original error.
            const auto original = std::current_exception();
            try {
                SqliteWriteTransaction transaction(db, busy);
                finishRun(db, runId, "error", 0, derivation::reconcile(knownSsas, merged, sources),
                          std::nullopt, R"({"error": "sync_failed"})", busy);
                transaction.commit();
            } catch (const std::exception& error) {
                qWarning().noquote()
                    << "Cannot record the failed derivadas sync run:" << error.what();
            }
            std::rethrow_exception(original);
        }
    }

    DerivadasReplacementPreview
    previewSheetReplacement(sqlite3* db, const DerivadasSyncInput& input,
                            const std::atomic_bool* busyCancellationObserved) {
        const auto* busy = busyCancellationObserved;
        using Pair = std::pair<std::string, std::string>;
        std::set<Pair> incoming;
        for (const auto& edge : input.sheetEdges) {
            incoming.emplace(edge.parent, edge.child);
        }
        DerivadasReplacementPreview preview;
        std::set<Pair> active;
        if (syncTablesExist(db, busy)) {
            for (const auto& edge : readStoredMatrix(db, busy)) {
                active.emplace(edge.parent, edge.child);
            }
            // The derivada_de field of the SSAs as the sync reads it now, not as last stored.
            std::set<Pair> keptByField;
            for (const auto& edge : readDbFieldEdges(db, busy)) {
                keptByField.emplace(edge.parent, edge.child);
            }
            std::set<Pair> removed;
            for (const auto& edge : readStoredSources(db, busy)) {
                Pair pair{edge.parent, edge.child};
                if (edge.sourceName == derivation::kSourceSheet && !incoming.contains(pair) &&
                    !keptByField.contains(pair) && removed.insert(std::move(pair)).second) {
                    ++preview.removedByType[edge.label.value_or(std::string{})];
                }
            }
            preview.removed.assign(removed.begin(), removed.end());
        }
        preview.kept = active.size() - preview.removed.size();
        preview.added = static_cast<std::size_t>(std::ranges::count_if(
            incoming, [&active](const Pair& pair) { return !active.contains(pair); }));
        return preview;
    }

} // namespace ssa::infra::sqlite
