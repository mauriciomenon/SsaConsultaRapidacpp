// classifyRescanChanges: compares the database rebuilt by a full rescan with the one it
// replaces and counts each SSA as inserted, updated, verified or unchanged.

#pragma once

#include "infra/SsaImportData.h"

#include <cstddef>
#include <filesystem>
#include <optional>
#include <stop_token>
#include <string>

namespace ssa::infra::sqlite {

    struct RescanChangeCounts {
        std::size_t inserted = 0;
        std::size_t updated = 0;
        std::size_t verified = 0;
        std::size_t unchanged = 0;
        std::map<std::size_t, importing::SsaImportRowCounts> bySource;
    };

    // A full rescan rebuilds the table, so every row is written as new. This classifies each SSA
    // of the rebuilt candidate against the database it replaces, as the user sees the change
    // (Python _classify_candidate_against_primary). nullopt when there is no previous database
    // or it has no such table.
    [[nodiscard]] std::optional<RescanChangeCounts>
    classifyRescanChanges(const std::filesystem::path& previousDatabase,
                          const std::filesystem::path& candidateDatabase,
                          const std::string& tableName, const std::stop_token& stopToken,
                          const std::unordered_map<std::string, std::size_t>& winningSources);

} // namespace ssa::infra::sqlite
