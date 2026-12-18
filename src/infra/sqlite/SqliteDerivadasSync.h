#pragma once

// Python sync_derivadas (armazenamento/derivadas_sync.py) as the importer runs it: the
// derivada_de field of ssa_table plus the derivadas sheets of the run, materialized into the
// ssa_derivada_* tables with the same rows, sync_run and DDL text as the Python app.

#include "domain/DerivationGraph.h"

#include <sqlite3.h>

#include <atomic>
#include <cstddef>
#include <map>
#include <stop_token>
#include <string>
#include <utility>
#include <vector>

namespace ssa::infra::importing {
    struct DerivadasSourceResult;
}

namespace ssa::infra::sqlite {

    struct DerivadasSyncInput final {
        // sheet_derivadas edges of every file, in file order (a pair repeats across files).
        std::vector<domain::derivation::SourceEdge> sheetEdges;
        // Files without parent/child columns nor parse evidence: the sync refuses to write.
        std::vector<std::string> unrecognizedFiles;
        bool sheetFilesPassed{false};
        // Owner 2026-12-17 (P191, "Substituir relacoes pela planilha"): the files are the whole
        // relation report, so the sheet edges they lack go inactive. False only adds (P189 d).
        bool replaceSheetEdges{false};

        void add(const importing::DerivadasSourceResult& source, const std::string& fileName);
    };

    // What a sync with replaceSheetEdges would change, read without writing (P191 preview).
    struct DerivadasReplacementPreview final {
        // Active relations that stay, and relations of the files not active yet.
        std::size_t kept{0};
        std::size_t added{0};
        // Active relations that would leave: a sheet edge the files lack that the derivada_de
        // field of the SSAs does not keep. Sorted by pair.
        std::vector<std::pair<std::string, std::string>> removed;
        // How many of `removed` each relation type of the report has ("Derivada da",
        // "Complementa a", ...); an edge stored without type counts under "".
        std::map<std::string, std::size_t> removedByType;
    };

    struct DerivadasSyncReport final {
        // The stored graph already matched the inputs: nothing was written.
        bool unchanged{false};
        std::size_t dbEdges{0};
        std::size_t sheetEdges{0};
        std::size_t activeEdges{0};
    };

    // Python _needs_db_only_derivadas_sync: with no file in the round, the derivada_de edges
    // still need a sync when the last run failed or the stored graph is missing or stale.
    [[nodiscard]] bool derivadasNeedDbOnlySync(sqlite3* db,
                                               const std::atomic_bool* busyCancellationObserved);

    // Runs on a connection without an open transaction; the caller holds the database write
    // lock. A failure after the run row was written leaves it with status 'error', as Python.
    [[nodiscard]] DerivadasSyncReport
    synchronizeDerivadas(sqlite3* db, const DerivadasSyncInput& input,
                         const std::atomic_bool* busyCancellationObserved,
                         const std::stop_token& stopToken);

    // Reads only; a database without the derivadas tables has nothing to keep or remove.
    [[nodiscard]] DerivadasReplacementPreview
    previewSheetReplacement(sqlite3* db, const DerivadasSyncInput& input,
                            const std::atomic_bool* busyCancellationObserved);

} // namespace ssa::infra::sqlite
