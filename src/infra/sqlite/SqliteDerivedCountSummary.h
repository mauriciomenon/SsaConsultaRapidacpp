// Derived-count summary: a table with the number of derived SSAs per parent, kept current by
// triggers on the SSA table; readiness check and creation.

#pragma once

#include "domain/ColumnCatalog.h"

#include <sqlite3.h>

#include <atomic>
#include <string>
#include <vector>

namespace ssa::infra::sqlite {

    // True when the summary tables, the initialized mark and the three triggers already exist.
    // Read-only, so callers can skip the write transaction: in rollback-journal mode even a no-op
    // CREATE ... IF NOT EXISTS makes COMMIT wait for every reader and fail with SQLITE_BUSY.
    [[nodiscard]] bool derivedCountSummaryReady(sqlite3* db, const std::string& tableName,
                                                const std::atomic_bool* busyCancellationObserved);

    void ensureDerivedCountSummary(sqlite3* db, const std::string& tableName,
                                   const std::vector<domain::ColumnDef>& columns,
                                   const std::atomic_bool* busyCancellationObserved);

} // namespace ssa::infra::sqlite
