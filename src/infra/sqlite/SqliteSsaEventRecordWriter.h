// persistSsaEventRecords: writes the SSA event records of an import run into SQLite.

#pragma once

#include "domain/SsaEventRecords.h"

#include <sqlite3.h>

#include <atomic>
#include <stop_token>

namespace ssa::infra::sqlite {

    // Python _persist_ssa_event_records, inside the caller's import transaction: inserts the
    // new event keys in key order and repoints an existing key only when the new event ranks
    // better. Never deletes, so ids and sqlite_sequence follow the Python app.
    void persistSsaEventRecords(sqlite3* db, const domain::SsaEventRecordSet& events,
                                const std::stop_token& stopToken,
                                const std::atomic_bool* busyCancellationObserved);

} // namespace ssa::infra::sqlite
