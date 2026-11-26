// SqliteImportRegistry: the import-only sidecar database that records every accepted
// spreadsheet row by its fingerprint. Contract: docs/contracts/sqlite-schema.md.

#pragma once

#include "domain/SsaSourceValues.h"

#include <sqlite3.h>

#include <atomic>
#include <filesystem>
#include <stop_token>
#include <string>

namespace ssa::infra::sqlite {

    // P103: the import-only database (<stem>.import.db) records every accepted spreadsheet row by
    // its fingerprint: a new content of an SSA becomes a version, an equal one only a sighting.
    // Only the import writes it (attached as "import_db" in the write session); the app never
    // reads it. A generation written to both files on every write tells a replaced or restored
    // main database apart: on mismatch the import database starts over (it can be rebuilt from
    // the spreadsheets). With a rollback journal one transaction commits both files atomically.
    // Contract: docs/contracts/sqlite-schema.md, "Banco de importacao".
    class SqliteImportRegistry final {
      public:
        // <dir>/<stem>.import.db for <dir>/<stem>.db.
        [[nodiscard]] static std::filesystem::path sidecarPath(const std::filesystem::path& dbPath);

        // Must run outside a transaction, like every ATTACH.
        static void attach(sqlite3* db, const std::atomic_bool* busyCancellationObserved);

        // Inside the write transaction, before any row: creates the tables and empties the
        // import database when restart is set (full rescan) or its generation differs from
        // main. Returns the generation this session writes.
        [[nodiscard]] static std::string prepare(sqlite3* db, bool restart,
                                                 const std::atomic_bool* busyCancellationObserved);

        // Records the rows of one accepted file and stamps the generation on both files.
        static void persist(sqlite3* db, const domain::SsaSourceValueSet& values,
                            const std::string& generation, const std::stop_token& stopToken,
                            const std::atomic_bool* busyCancellationObserved);
    };

} // namespace ssa::infra::sqlite
