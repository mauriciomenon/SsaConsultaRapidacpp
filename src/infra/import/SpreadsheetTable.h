// SpreadsheetTable: one worksheet (or a chunk of it) as read from a workbook, with its text
// rows, raw typed cells and the identity of the source file.

#pragma once

#include "infra/SsaImportData.h"

#include <filesystem>
#include <string>
#include <vector>

namespace ssa::infra::importing {

    struct RawCell {
        enum class Kind { Missing, String, Number, Boolean, Date, DateTime, Time };
        Kind kind = Kind::Missing;
        // Python scalar spelling, before trimming or database conversions.
        std::string value;
    };

    struct SpreadsheetTable {
        std::filesystem::path sourcePath;
        std::string originalFilename;
        std::string sourceModifiedTimestamp;
        std::vector<std::vector<std::string>> rows;
        // A continuation chunk may carry the header resolved from its first chunk.
        // Keeping it outside rows avoids shifting every row on each chunk.
        std::vector<std::string> headerRow;
        std::string sourceCreatedTimestamp;
        // Same row/column positions as rows; omitted cells in a sheet are empty strings.
        std::vector<std::vector<RawCell>> rawRows;
        // Workbook sheet name and the 1-based Excel row number of rows[0].
        std::string sheetName;
        // SHA-256 (hex) of the workbook bytes this table was parsed from.
        std::string contentSha256;
        long long firstRowNumber = 1;
    };

} // namespace ssa::infra::importing
