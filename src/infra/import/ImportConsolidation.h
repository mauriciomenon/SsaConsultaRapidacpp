// Plain data of the import consolidation: the manifest of imported sources, the plan of moves
// out of the input folder and the result of each move.

#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace ssa::infra::importing {

    // What a source looked like when the import found it; the plan refuses one that changed
    // since (a sync client or an export replacing a file in docs_entrada mid-rescan).
    struct ImportSourceSnapshot {
        std::string identity;
        std::uintmax_t size = 0;
        std::filesystem::file_time_type modified;
    };

    struct ImportManifestEntry {
        std::vector<std::filesystem::path> sources;
        bool hasValidRows = false;
        std::filesystem::path destinationFilename;
        // Empty, or one snapshot per source.
        std::vector<ImportSourceSnapshot> sourceSnapshots;
    };

    struct ImportConsolidationMove {
        std::filesystem::path source;
        std::filesystem::path destination;
        bool hasValidRows = false;
        std::string sourceIdentity;
        std::optional<std::uintmax_t> sourceSize;
        // Set when `destination` already holds the same bytes (size and SHA-256): the source is
        // removed instead of archived as name__N. The move is never journaled; repeating the
        // removal loses nothing.
        std::string archivedIdentity;
    };

    struct ImportConsolidationPlanEntry {
        std::vector<ImportConsolidationMove> moves;
    };

    struct ImportConsolidationPlan {
        std::vector<ImportConsolidationPlanEntry> entries;
        bool canceled = false;
        std::string error;
    };

    struct ImportConsolidationMoveResult {
        bool completed = false;
        bool moved = false;
        bool failed = false;
        // Failed for good: the source was deleted, saved again or left the input folder. A
        // journal resume drops the row instead of retrying it forever.
        bool stale = false;
    };

    struct ImportConsolidationEntryResult {
        std::vector<ImportConsolidationMoveResult> moves;
        std::size_t completed = 0;
        std::size_t moved = 0;
        std::size_t noSurvivor = 0;
        std::size_t failed = 0;
    };

    struct ImportConsolidationResult {
        std::vector<ImportConsolidationEntryResult> entries;
        std::size_t moved = 0;
        std::size_t noSurvivor = 0;
        std::size_t failed = 0;
        bool canceled = false;
        std::string error;
    };

} // namespace ssa::infra::importing
