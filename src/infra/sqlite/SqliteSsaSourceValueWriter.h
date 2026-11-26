// Writes the source values and sheets of an accepted import file into the import database, and
// migrates those tables out of the main database. Contract: docs/contracts/sqlite-schema.md.

#pragma once

#include "domain/SsaSourceValues.h"

#include <sqlite3.h>

#include <atomic>
#include <stop_token>

namespace ssa::infra::sqlite {

    // Inside the caller's import transaction, with the import database attached as import_db:
    // stores every distinct source value and sheet of an accepted file there, and the situation
    // days in main. Only minima and maxima of whole occurrences are kept, so any order or
    // repetition of files ends in the same rows. Never deletes; the full rescan keeps them.
    void persistSsaSourceValues(sqlite3* db, const domain::SsaSourceValueSet& values,
                                const std::stop_token& stopToken,
                                const std::atomic_bool* busyCancellationObserved);

    // P103 step 3, once per database: moves main.ssa_source_values and main.ssa_source_files
    // into import_db (merged with what is already there) and drops them from main. Throws, with
    // nothing moved, when a value has no file row. Returns whether there was anything to move.
    bool migrateSsaSourceValues(sqlite3* db, const std::atomic_bool* busyCancellationObserved);

} // namespace ssa::infra::sqlite
