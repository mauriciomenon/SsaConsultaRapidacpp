// SsaSpreadsheetMapper: maps a SpreadsheetTable to an SsaImportBatch (header recognition, row
// checks, warnings), optionally capturing event records and source values.
// Contract: docs/contracts/ssa-import.md.

#pragma once

#include "domain/SsaEventRecords.h"
#include "domain/SsaSourceValues.h"
#include "infra/import/SpreadsheetTable.h"

#include <functional>
#include <stop_token>

namespace ssa::infra::importing {

    class SsaSpreadsheetMapper final {
      public:
        using MappingCheckpoint = std::function<void()>;

        struct FileMetadata {
            std::string sourceFilename;
            std::string sourceTimestamp;
            std::string sheetTimestamp;
            std::string createdTimestamp;
            bool legacySummary = false;
            // SHA-256 of the file content: the source identity kept with every source value.
            std::string contentSha256;
        };

        [[nodiscard]] static FileMetadata fileMetadata(const SpreadsheetTable& table);
        [[nodiscard]] static SsaImportBatch map(SpreadsheetTable table,
                                                const std::stop_token& stopToken = {});
        [[nodiscard]] static SsaImportBatch map(SpreadsheetTable table,
                                                const std::stop_token& stopToken,
                                                const MappingCheckpoint& afterFirstRowMapped);
        // events, when given, receives every data row of a sheet with an event marker column.
        // sourceValues, when given, receives every cell of each accepted row as it arrived
        // (contract: docs/contracts/sqlite-schema.md, "Valores de origem").
        [[nodiscard]] static SsaImportBatch map(SpreadsheetTable table,
                                                const FileMetadata& metadata,
                                                const std::stop_token& stopToken,
                                                const MappingCheckpoint& afterFirstRowMapped = {},
                                                domain::SsaEventCapture* events = nullptr,
                                                domain::SsaSourceValueSet* sourceValues = nullptr);
        // Source values of a sheet read outside map() (SAM API report before its adaptation):
        // every row below headerIndex whose number column holds a valid SSA number.
        static void captureSourceRows(const SpreadsheetTable& table, std::size_t headerIndex,
                                      std::size_t numberColumn, const FileMetadata& metadata,
                                      domain::SsaSourceValueSet& sourceValues);
    };

} // namespace ssa::infra::importing
