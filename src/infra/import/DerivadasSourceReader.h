// DerivadasSourceReader: reads the parent/child edges of a derivadas spreadsheet (by columns or
// by the visual layout) for the derivation sync, with the result types of that read.

#pragma once

#include "domain/DerivationGraph.h"

#include <filesystem>
#include <functional>
#include <stop_token>
#include <string>
#include <vector>

namespace ssa::infra::sqlite {
    class SqliteDerivadasPort;
}

namespace ssa::infra::importing {

    class DerivadasImportTestAccess;

    enum class DerivadasSourceStatus { Succeeded, Rejected, Canceled, Failed };

    struct DerivadasSourceResult {
        DerivadasSourceStatus status = DerivadasSourceStatus::Failed;
        // sheet_derivadas edges in file order, one per (parent, child) of this file.
        std::vector<domain::derivation::SourceEdge> edges;
        std::string message;
        std::string diagnostic;
        // Python stats: a sheet without parent/child columns, and parse evidence (an edge, a
        // detected visual layout or an informational row). A file with missing columns and no
        // evidence is not a derivadas source and must not change the stored sheet edges.
        bool missingColumns = false;
        bool parseEvidence = false;
        // Rows skipped as invalid parent, invalid child or self-loop, for the warning log.
        std::vector<std::string> droppedEdges;

        [[nodiscard]] bool ok() const {
            return status == DerivadasSourceStatus::Succeeded;
        }
        [[nodiscard]] bool recognized() const {
            return parseEvidence || !missingColumns;
        }
    };

    // Python _log_dropped_edges: one warning per origin listing every dropped edge (a partial
    // failure only logs; the round goes on).
    void logDroppedEdges(const std::string& origin, const std::vector<std::string>& dropped);

    // Python collect_sheet_edges (armazenamento/derivadas_sync.py): every sheet with header
    // row 0 and parent/child columns found by name or alias; invalid rows and self-loops are
    // skipped. When the file gave no edge and a sheet lacked the columns, the visual
    // "SSAs Derivadas e Relacionadas" layout is read instead.
    class DerivadasSourceReader final {
      public:
        [[nodiscard]] static DerivadasSourceResult read(const std::filesystem::path& source,
                                                        const std::stop_token& stopToken = {});

        // Python app_logic _is_derivadas_sheet_file: read by the derivadas sync, never imported
        // as a regular workbook.
        [[nodiscard]] static bool isDerivadasSheetFile(const std::string& fileName);

      private:
        friend class ssa::infra::sqlite::SqliteDerivadasPort;
        friend class DerivadasImportTestAccess;

        [[nodiscard]] static DerivadasSourceResult
        read(const std::filesystem::path& source, const std::stop_token& stopToken,
             const std::function<void()>& afterFirstParsingChunk);
    };

} // namespace ssa::infra::importing
