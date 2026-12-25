// XlsxWorkbookReader: reads the worksheets of an .xlsx workbook into SpreadsheetTable values,
// whole or in row chunks (shared strings, date styles, sheet relationships).

#pragma once

#include "infra/import/SpreadsheetTable.h"

#include <filesystem>
#include <functional>
#include <stop_token>
#include <string>
#include <vector>

namespace ssa::infra::importing {

    class XlsxWorkbookReader final {
      public:
        using SheetChunkConsumer =
            std::function<void(SpreadsheetTable, bool firstInSheet, bool lastInSheet)>;

        [[nodiscard]] static SpreadsheetTable
        readFirstSheet(const std::filesystem::path& filePath, const std::stop_token& stopToken = {},
                       const std::function<void()>& afterFirstChunkRead = {});
        [[nodiscard]] static std::vector<SpreadsheetTable>
        readSheets(const std::filesystem::path& filePath, const std::stop_token& stopToken = {},
                   const std::function<void()>& afterFirstChunkRead = {});
        // skipRestOfSheet is asked after each chunk that is not the last of its sheet. True ends
        // that sheet there: its other rows are neither parsed nor checked, no chunk with
        // lastInSheet comes for it, and the next sheet follows (P204). With it the full chunk is
        // handed over as the next row starts, before that row is read. One case reads a row
        // first: a gap in the row numbers that fills the chunk with empty rows is known only
        // from the row after the gap.
        static void readSheetChunks(const std::filesystem::path& filePath, std::size_t rowsPerChunk,
                                    const SheetChunkConsumer& consume,
                                    const std::stop_token& stopToken = {},
                                    const std::function<void()>& afterFirstChunkRead = {},
                                    const std::function<bool()>& skipRestOfSheet = {});

      private:
        struct WorkbookSheet {
            std::string relationshipId;
            std::string name;
        };
        struct WorksheetRelationshipRequest {
            const std::string& xml;
            const std::string& relationshipId;
        };
        struct OpenedWorkbook;

        [[nodiscard]] static std::vector<std::string>
        parseSharedStrings(const std::string& xml, const std::stop_token& stopToken);
        [[nodiscard]] static std::vector<WorkbookSheet>
        workbookSheets(const std::string& xml, const std::stop_token& stopToken);
        [[nodiscard]] static std::string
        worksheetEntryForRelationship(const WorksheetRelationshipRequest& request,
                                      const std::stop_token& stopToken);
        static void parseSheetRowChunks(const std::string& xml,
                                        const std::vector<std::string>& sharedStrings,
                                        const std::vector<bool>& dateStyles,
                                        const std::vector<bool>& durationStyles, bool date1904,
                                        std::size_t rowsPerChunk, const SheetChunkConsumer& consume,
                                        const SpreadsheetTable& metadata,
                                        const std::stop_token& stopToken);
    };

} // namespace ssa::infra::importing
