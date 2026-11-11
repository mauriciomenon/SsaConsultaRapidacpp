#pragma once

#include "domain/SsaSourceValues.h"

#include <sqlite3.h>

#include <atomic>
#include <stop_token>

namespace ssa::infra::sqlite {

    // Inside the caller's import transaction: stores every distinct source value and sheet of
    // an accepted file. Only minima and maxima of whole occurrences are kept, so any order or
    // repetition of files ends in the same rows. Never deletes; the full rescan keeps them.
    void persistSsaSourceValues(sqlite3* db, const domain::SsaSourceValueSet& values,
                                const std::stop_token& stopToken,
                                const std::atomic_bool* busyCancellationObserved);

} // namespace ssa::infra::sqlite
