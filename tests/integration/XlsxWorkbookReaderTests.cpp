// Catch2 tests of the XLSX workbook reader: date cells, raw types, capture, streaming.
#include "infra/import/SourceFileCapture.h"
#include "infra/import/XlsxWorkbookReader.h"

#include <QDateTime>
#include <QFileInfo>
#include <QTemporaryDir>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <miniz.h>

#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace {

    void addEntry(mz_zip_archive& zip, const char* path, const std::string& content) {
        REQUIRE(mz_zip_writer_add_mem(&zip, path, content.data(), content.size(),
                                      MZ_BEST_COMPRESSION) != 0);
    }

    void writeWorkbook(const std::filesystem::path& path, const std::string& workbookProperties,
                       const std::string& styles, const std::string& cells,
                       const bool completeRows = false) {
        mz_zip_archive zip{};
        REQUIRE(mz_zip_writer_init_file(&zip, path.string().c_str(), 0) != 0);
        addEntry(zip, "[Content_Types].xml", R"xml(<?xml version="1.0" encoding="UTF-8"?>
<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">
<Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>
<Default Extension="xml" ContentType="application/xml"/>
</Types>)xml");
        addEntry(zip, "xl/workbook.xml",
                 R"xml(<?xml version="1.0" encoding="UTF-8"?>
<workbook xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main"
xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships">)xml" +
                     workbookProperties +
                     R"xml(<sheets><sheet name="Data" sheetId="1" r:id="rId1"/></sheets>
</workbook>)xml");
        addEntry(zip, "xl/_rels/workbook.xml.rels",
                 R"xml(<?xml version="1.0" encoding="UTF-8"?>
<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">
<Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet" Target="worksheets/sheet1.xml"/>
</Relationships>)xml");
        addEntry(zip, "xl/styles.xml", styles);
        const auto sheetRows = completeRows ? cells : "<row r=\"1\">" + cells + "</row>";
        addEntry(zip, "xl/worksheets/sheet1.xml",
                 R"xml(<?xml version="1.0" encoding="UTF-8"?>
<worksheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main">
<sheetData>)xml" + sheetRows +
                     R"xml(</sheetData></worksheet>)xml");
        REQUIRE(mz_zip_writer_finalize_archive(&zip) != 0);
        REQUIRE(mz_zip_writer_end(&zip) != 0);
    }

    void writeMultiSheetWorkbook(const std::filesystem::path& path,
                                 const std::vector<std::string>& sheets,
                                 const std::vector<std::string>& relationshipIds = {}) {
        mz_zip_archive zip{};
        REQUIRE(mz_zip_writer_init_file(&zip, path.string().c_str(), 0) != 0);
        addEntry(zip, "[Content_Types].xml", R"xml(<?xml version="1.0" encoding="UTF-8"?>
<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">
<Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>
<Default Extension="xml" ContentType="application/xml"/>
</Types>)xml");
        std::string workbook = R"xml(<?xml version="1.0" encoding="UTF-8"?>
<workbook xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main"
xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships"><sheets>)xml";
        std::string relationships = R"xml(<?xml version="1.0" encoding="UTF-8"?>
<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">)xml";
        for (std::size_t index = 0; index < sheets.size(); ++index) {
            const auto number = std::to_string(index + 1);
            const auto relationshipId =
                relationshipIds.empty() ? "rId" + number : relationshipIds.at(index);
            workbook += "<sheet name=\"Sheet" + number + "\" sheetId=\"" + number + "\"";
            if (!relationshipId.empty()) {
                workbook += " r:id=\"" + relationshipId + "\"";
                relationships += "<Relationship Id=\"" + relationshipId +
                                 "\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/"
                                 "relationships/worksheet\" Target=\"worksheets/sheet" +
                                 number + ".xml\"/>";
            }
            workbook += "/>";
            addEntry(zip, ("xl/worksheets/sheet" + number + ".xml").c_str(),
                     R"xml(<?xml version="1.0" encoding="UTF-8"?>
<worksheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main"><sheetData><row r="1">)xml" +
                         sheets[index] + "</row></sheetData></worksheet>");
        }
        workbook += "</sheets></workbook>";
        relationships += "</Relationships>";
        addEntry(zip, "xl/workbook.xml", workbook);
        addEntry(zip, "xl/_rels/workbook.xml.rels", relationships);
        REQUIRE(mz_zip_writer_finalize_archive(&zip) != 0);
        REQUIRE(mz_zip_writer_end(&zip) != 0);
    }

    // One sheet whose rows reference `sharedString` (index 0) as SAM exports do.
    void writeSharedStringWorkbook(const std::filesystem::path& path,
                                   const std::string& sharedString, const std::string& rows) {
        mz_zip_archive zip{};
        REQUIRE(mz_zip_writer_init_file(&zip, path.string().c_str(), 0) != 0);
        addEntry(zip, "xl/workbook.xml", R"xml(<?xml version="1.0" encoding="UTF-8"?>
<workbook xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main"
xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships">
<sheets><sheet name="Data" sheetId="1" r:id="rId1"/></sheets></workbook>)xml");
        addEntry(zip, "xl/_rels/workbook.xml.rels", R"xml(<?xml version="1.0" encoding="UTF-8"?>
<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">
<Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet" Target="worksheets/sheet1.xml"/>
</Relationships>)xml");
        addEntry(zip, "xl/sharedStrings.xml",
                 R"xml(<?xml version="1.0" encoding="UTF-8"?>
<sst xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main" count="1" uniqueCount="1"><si><t>)xml" +
                     sharedString + "</t></si></sst>");
        addEntry(zip, "xl/worksheets/sheet1.xml",
                 R"xml(<?xml version="1.0" encoding="UTF-8"?>
<worksheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main"><sheetData>)xml" +
                     rows + "</sheetData></worksheet>");
        REQUIRE(mz_zip_writer_finalize_archive(&zip) != 0);
        REQUIRE(mz_zip_writer_end(&zip) != 0);
    }

    const std::string builtInDateStyles = R"xml(<?xml version="1.0" encoding="UTF-8"?>
<styleSheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main">
<cellXfs count="2"><xf numFmtId="0"/><xf numFmtId="14" applyNumberFormat="1"/></cellXfs>
</styleSheet>)xml";

} // namespace

TEST_CASE("xlsx reader converts Excel 1900 date cells and corrects the leap-day bug") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto path = std::filesystem::path{tempDir.path().toStdString()} / "dates.xlsx";
    writeWorkbook(path, {}, builtInDateStyles,
                  R"xml(<c r="A1" s="1"><v>60</v></c><c r="B1" s="1"><v>61.5</v></c>)xml");

    const auto table = ssa::infra::importing::XlsxWorkbookReader::readFirstSheet(path);

    REQUIRE(table.rows.at(0).at(0) == "1900-02-28T00:00:00");
    REQUIRE(table.rows.at(0).at(1) == "1900-03-01T12:00:00");
}

TEST_CASE("xlsx reader stores elapsed time as total hours in display and raw cells") {
    using ssa::infra::importing::RawCell;
    using ssa::infra::importing::XlsxWorkbookReader;
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto path = std::filesystem::path{tempDir.path().toStdString()} / "durations.xlsx";
    for (const auto* format : {"[h]:mm:ss", "[hh]:mm:ss", "[m]:ss", "[mm]:ss", "[s]", "[ss]",
                               "[h]:mm", "[Red][HH]:mm:ss"}) {
        INFO(format);
        const std::string styles =
            std::string{
                R"xml(<styleSheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main">
<numFmts count="1"><numFmt numFmtId="164" formatCode=")xml"} +
            format + R"xml("/></numFmts>
<cellXfs count="4"><xf numFmtId="0"/><xf numFmtId="164"/><xf numFmtId="14"/><xf numFmtId="46"/></cellXfs>
</styleSheet>)xml";
        writeWorkbook(path, {}, styles,
                      R"xml(<c r="A1" s="1"><v>1.0430902777777778</v></c>
<c r="B1" s="1" t="n"><v>0.003472222222222222</v></c>
<c r="C1" s="1"><v>-0.0625</v></c>
<c r="D1" s="1"><v>0.000009259259259259259</v></c>
<c r="E1" s="1"><v>0.000005787037037037037</v></c>
<c r="F1" s="2"><v>46217</v></c>
<c r="G1" s="3"><v>1.0430902777777778</v></c>
<c r="H1" s="1"><v>-0.000005787037037037037</v></c>
<c r="I1" s="1"><v>0.0000046296296296296296</v></c>
<c r="J1" s="1"/>)xml");
        const std::vector<std::string> expected{
            "25:02:03", "0:05:00",  "-1:30:00", "0:00:01", "0:00:01", "2026-07-14T00:00:00",
            "25:02:03", "-0:00:01", "0:00:00",  ""};
        const auto table = XlsxWorkbookReader::readFirstSheet(path);
        REQUIRE(table.rows.at(0) == expected);
        for (std::size_t column = 0; column < expected.size(); ++column) {
            const auto& raw = table.rawRows.at(0).at(column);
            if (column == 5) {
                REQUIRE(raw.kind == RawCell::Kind::DateTime);
                REQUIRE(raw.value == "2026-07-14 00:00:00");
            } else {
                REQUIRE(raw.kind == RawCell::Kind::String);
                REQUIRE(raw.value == expected[column]);
            }
        }
        REQUIRE(XlsxWorkbookReader::readSheets(path).at(0).rows == table.rows);
        XlsxWorkbookReader::readSheetChunks(path, 1, [&](auto chunk, bool, bool) {
            REQUIRE(chunk.rows == table.rows);
            for (std::size_t column = 0; column < expected.size(); ++column) {
                REQUIRE(chunk.rawRows.at(0).at(column).kind == table.rawRows.at(0).at(column).kind);
                REQUIRE(chunk.rawRows.at(0).at(column).value ==
                        table.rawRows.at(0).at(column).value);
            }
        });
    }
}

TEST_CASE("xlsx reader bounds date serials to the Excel calendar") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto lastDay = root / "last-day.xlsx";
    writeWorkbook(lastDay, {}, builtInDateStyles, R"xml(<c r="A1" s="1"><v>2958465</v></c>)xml");
    REQUIRE(ssa::infra::importing::XlsxWorkbookReader::readFirstSheet(lastDay).rows.at(0).at(0) ==
            "9999-12-31T00:00:00");

    // Past 9999-12-31, and far past it (formerly an out-of-range cast to qint64).
    for (const auto* serial : {"2958466", "1e20"}) {
        INFO(serial);
        const auto path = root / (std::string{"serial-"} + serial + ".xlsx");
        writeWorkbook(path, {}, builtInDateStyles,
                      std::string{R"xml(<c r="A1" s="1"><v>)xml"} + serial + "</v></c>");
        REQUIRE_THROWS_WITH(ssa::infra::importing::XlsxWorkbookReader::readFirstSheet(path),
                            Catch::Matchers::ContainsSubstring("out of supported range"));
    }
}

TEST_CASE("xlsx reader honors date1904 for custom date formats") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto path = std::filesystem::path{tempDir.path().toStdString()} / "date1904.xlsx";
    const std::string styles = R"xml(<?xml version="1.0" encoding="UTF-8"?>
<styleSheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main">
<numFmts count="1"><numFmt numFmtId="164" formatCode="yyyy-mm-dd hh:mm:ss"/></numFmts>
<cellXfs count="2"><xf numFmtId="0"/><xf numFmtId="164" applyNumberFormat="1"/></cellXfs>
</styleSheet>)xml";
    writeWorkbook(path, R"xml(<workbookPr date1904="1"/>)xml", styles,
                  R"xml(<c r="A1" s="1"><v>0.25</v></c>)xml");

    const auto table = ssa::infra::importing::XlsxWorkbookReader::readFirstSheet(path);

    REQUIRE(table.rows.at(0).at(0) == "1904-01-01T06:00:00");
}

TEST_CASE("xlsx reader preserves Python raw scalar types separately from display text") {
    using ssa::infra::importing::RawCell;
    using ssa::infra::importing::XlsxWorkbookReader;
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto path = std::filesystem::path{tempDir.path().toStdString()} / "raw-types.xlsx";
    writeWorkbook(path, {}, builtInDateStyles,
                  R"xml(<c r="A1" t="inlineStr"><is><t xml:space="preserve"> text </t></is></c>
<c r="B1"><v>002</v></c><c r="C1"><v>2.50</v></c>
<c r="D1" t="b"><v>1</v></c><c r="E1" t="b"><v>0</v></c>
<c r="F1" s="1"><v>46217</v></c><c r="G1" t="d"><v>2026-07-13</v></c>
<c r="H1" t="d"><v>2026-07-13T08:15:00.123</v></c>
<c r="I1" s="1"><v>0.34375</v></c><c r="K1" s="1"/>
<c r="L1"><v>1e6</v></c><c r="M1"><v>1e-5</v></c>)xml");
    const auto table = XlsxWorkbookReader::readFirstSheet(path);
    const auto& raw = table.rawRows.at(0);
    const std::vector<RawCell> expected{{RawCell::Kind::String, " text "},
                                        {RawCell::Kind::Number, "2"},
                                        {RawCell::Kind::Number, "2.5"},
                                        {RawCell::Kind::Boolean, "True"},
                                        {RawCell::Kind::Boolean, "False"},
                                        {RawCell::Kind::DateTime, "2026-07-14 00:00:00"},
                                        {RawCell::Kind::Date, "2026-07-13"},
                                        {RawCell::Kind::DateTime, "2026-07-13 08:15:00.123000"},
                                        {RawCell::Kind::Time, "08:15:00"},
                                        // Omitted J1 and empty K1 sit inside the sheet: "" as
                                        // pandas reads them with na_filter=False.
                                        {RawCell::Kind::String, ""},
                                        {RawCell::Kind::String, ""},
                                        {RawCell::Kind::Number, "1000000.0"},
                                        {RawCell::Kind::Number, "1e-05"}};
    REQUIRE(raw.size() == expected.size());
    for (std::size_t index = 0; index < raw.size(); ++index) {
        INFO(index);
        REQUIRE(raw[index].kind == expected[index].kind);
        REQUIRE(raw[index].value == expected[index].value);
    }
    REQUIRE(table.rows.at(0).at(1) == "002");
    REQUIRE(table.rows.at(0).at(3) == "1");
    REQUIRE(table.rows.at(0).at(5) == "2026-07-14T00:00:00");
}

TEST_CASE("xlsx raw cells stay aligned across sparse rows and chunk boundaries") {
    using ssa::infra::importing::RawCell;
    using ssa::infra::importing::SpreadsheetTable;
    using ssa::infra::importing::XlsxWorkbookReader;
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto path = std::filesystem::path{tempDir.path().toStdString()} / "raw-chunks.xlsx";
    writeWorkbook(path, {}, builtInDateStyles,
                  R"xml(<row r="1"><c r="B1" t="b"><v>1</v></c></row>
<row r="3"><c r="A3"><v>2.5</v></c></row>)xml",
                  true);
    std::vector<SpreadsheetTable> chunks;
    XlsxWorkbookReader::readSheetChunks(path, 1,
                                        [&](SpreadsheetTable chunk, const bool, const bool) {
                                            REQUIRE(chunk.rows.size() == chunk.rawRows.size());
                                            chunks.push_back(std::move(chunk));
                                        });
    REQUIRE(chunks.size() == 3);
    REQUIRE(chunks[0].rawRows[0][0].kind == RawCell::Kind::String);
    REQUIRE(chunks[0].rawRows[0][0].value.empty());
    REQUIRE(chunks[0].rawRows[0][1].value == "True");
    REQUIRE(chunks[1].rawRows[0].empty());
    REQUIRE(chunks[2].rawRows[0][0].kind == RawCell::Kind::Number);
    REQUIRE(chunks[2].rawRows[0][0].value == "2.5");
}

TEST_CASE("xlsx reader parses every sheet from one private capture") {
    using ssa::infra::importing::SpreadsheetTable;
    using ssa::infra::importing::XlsxWorkbookReader;
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto path = std::filesystem::path{tempDir.path().toStdString()} / "captured.xlsx";
    writeMultiSheetWorkbook(path, {R"xml(<c r="A1" t="inlineStr"><is><t>Cover</t></is></c>)xml",
                                   R"xml(<c r="A1" t="inlineStr"><is><t>Data</t></is></c>)xml"});
    const auto expected = XlsxWorkbookReader::readSheets(path);
    std::vector<SpreadsheetTable> captured;
    std::size_t captures = 0;

    XlsxWorkbookReader::readSheetChunks(
        path, 1,
        [&](SpreadsheetTable table, const bool first, const bool last) {
            REQUIRE(first);
            REQUIRE(last);
            if (captured.empty()) {
                std::ofstream overwritten(path, std::ios::binary | std::ios::trunc);
                overwritten << "The live workbook is no longer a ZIP archive";
                overwritten.close();
                REQUIRE(overwritten.good());
            }
            captured.push_back(std::move(table));
        },
        {}, [&] { ++captures; });

    REQUIRE(captures == 1);
    REQUIRE(captured.size() == expected.size());
    for (std::size_t sheet = 0; sheet < expected.size(); ++sheet) {
        REQUIRE(captured[sheet].rows == expected[sheet].rows);
        REQUIRE(captured[sheet].sourcePath == expected[sheet].sourcePath);
        REQUIRE(captured[sheet].rawRows.size() == expected[sheet].rawRows.size());
        for (std::size_t row = 0; row < expected[sheet].rawRows.size(); ++row) {
            REQUIRE(captured[sheet].rawRows[row].size() == expected[sheet].rawRows[row].size());
            for (std::size_t column = 0; column < expected[sheet].rawRows[row].size(); ++column) {
                REQUIRE(captured[sheet].rawRows[row][column].kind ==
                        expected[sheet].rawRows[row][column].kind);
                REQUIRE(captured[sheet].rawRows[row][column].value ==
                        expected[sheet].rawRows[row][column].value);
            }
        }
    }
}

TEST_CASE("xlsx reader cancels during byte capture before publishing sheets") {
    using ssa::infra::importing::XlsxWorkbookReader;
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto path = std::filesystem::path{tempDir.path().toStdString()} / "canceled.xlsx";
    writeMultiSheetWorkbook(path, {R"xml(<c r="A1"><v>42</v></c>)xml"});
    std::stop_source stop;
    bool consumed = false;
    bool canceled = false;
    try {
        XlsxWorkbookReader::readSheetChunks(
            path, 1, [&](auto, bool, bool) { consumed = true; }, stop.get_token(),
            [&] { stop.request_stop(); });
    } catch (const std::system_error& error) {
        canceled = error.code() == std::errc::operation_canceled;
    }
    REQUIRE(canceled);
    REQUIRE_FALSE(consumed);
    REQUIRE(XlsxWorkbookReader::readFirstSheet(path).rows.at(0).at(0) == "42");
}

TEST_CASE("xlsx reader streams worksheet rows in bounded ordered chunks") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto path = std::filesystem::path{tempDir.path().toStdString()} / "chunks.xlsx";
    std::string rows;
    for (std::size_t index = 0; index < 2'005; ++index) {
        rows += "<row r=\"" + std::to_string(index + 1) + "\"><c r=\"A" +
                std::to_string(index + 1) + "\"><v>" + std::to_string(index) + "</v></c></row>";
    }
    writeWorkbook(path, {}, builtInDateStyles, rows, true);
    std::vector<std::size_t> chunkSizes;
    std::vector<std::string> values;

    ssa::infra::importing::XlsxWorkbookReader::readSheetChunks(
        path, 1'000,
        [&](ssa::infra::importing::SpreadsheetTable chunk, const bool firstInSheet,
            const bool lastInSheet) {
            REQUIRE(firstInSheet == chunkSizes.empty());
            REQUIRE(lastInSheet == (chunkSizes.size() == 2));
            chunkSizes.push_back(chunk.rows.size());
            for (const auto& row : chunk.rows) {
                values.push_back(row.at(0));
            }
        });

    REQUIRE(chunkSizes == std::vector<std::size_t>{1'000, 1'000, 5});
    REQUIRE(values.size() == 2'005);
    REQUIRE(values.front() == "0");
    REQUIRE(values.back() == "2004");
}

TEST_CASE("P204 xlsx reader leaves the rest of a sheet its consumer does not want") {
    using ssa::infra::importing::SpreadsheetTable;
    using ssa::infra::importing::XlsxWorkbookReader;
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto path = std::filesystem::path{tempDir.path().toStdString()} / "skipped.xlsx";
    // Sheet 1 ends with a row out of order, which the reader refuses when it reads it.
    writeMultiSheetWorkbook(
        path, {R"xml(<c r="A1"><v>1</v></c></row><row r="2"><c r="A2"><v>2</v></c></row>)xml"
               R"xml(<row r="1"><c r="A1"><v>3</v></c>)xml",
               R"xml(<c r="A1"><v>42</v></c>)xml"});
    std::vector<std::string> values;
    std::vector<bool> lastFlags;
    const auto collect = [&](SpreadsheetTable chunk, const bool, const bool lastInSheet) {
        values.push_back(chunk.rows.at(0).at(0));
        lastFlags.push_back(lastInSheet);
    };

    REQUIRE_THROWS_WITH(XlsxWorkbookReader::readSheetChunks(path, 1, collect),
                        Catch::Matchers::ContainsSubstring("xlsx rows are not ordered"));

    values.clear();
    lastFlags.clear();
    // Asked after the first chunk of sheet 1 only: the only chunk of sheet 2 is its last.
    std::size_t asked = 0;
    XlsxWorkbookReader::readSheetChunks(path, 1, collect, {}, {}, [&] {
        ++asked;
        return true;
    });

    REQUIRE(values == std::vector<std::string>{"1", "42"});
    REQUIRE(lastFlags == std::vector<bool>{false, true});
    REQUIRE(asked == 1);
}

// Review of pull request 25: the consumer was asked only after the row that follows the chunk had
// been read and checked, so a defect in that very row still ended the file as failed.
TEST_CASE("P204 xlsx reader asks its consumer before it reads the row after a full chunk") {
    using ssa::infra::importing::SpreadsheetTable;
    using ssa::infra::importing::XlsxWorkbookReader;
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto path = std::filesystem::path{tempDir.path().toStdString()} / "next-row.xlsx";
    // The row after the first chunk of sheet 1 has a number the reader refuses as the row starts.
    writeMultiSheetWorkbook(
        path, {R"xml(<c r="A1"><v>1</v></c></row><row r="0"><c r="A0"><v>2</v></c>)xml",
               R"xml(<c r="A1"><v>42</v></c>)xml"});
    std::vector<std::string> values;
    std::vector<bool> lastFlags;
    const auto collect = [&](SpreadsheetTable chunk, const bool, const bool lastInSheet) {
        values.push_back(chunk.rows.at(0).at(0));
        lastFlags.push_back(lastInSheet);
    };

    // A consumer that stays in the sheet still sees the defect.
    REQUIRE_THROWS_WITH(
        XlsxWorkbookReader::readSheetChunks(path, 1, collect, {}, {}, [] { return false; }),
        Catch::Matchers::ContainsSubstring("xlsx row index out of supported range"));

    values.clear();
    lastFlags.clear();
    std::size_t asked = 0;
    XlsxWorkbookReader::readSheetChunks(path, 1, collect, {}, {}, [&] {
        ++asked;
        return true;
    });

    REQUIRE(values == std::vector<std::string>{"1", "42"});
    REQUIRE(lastFlags == std::vector<bool>{false, true});
    REQUIRE(asked == 1);
}

TEST_CASE("xlsx reader streams a worksheet XML entry larger than the buffered entry limit") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto path = std::filesystem::path{tempDir.path().toStdString()} / "large-entry.xlsx";
    constexpr std::size_t bufferedEntryLimit = 32ULL * 1024ULL * 1024ULL;
    const std::string rows =
        std::string(bufferedEntryLimit + 1, ' ') + "<row r=\"1\"><c r=\"A1\"><v>7</v></c></row>";
    writeWorkbook(path, {}, builtInDateStyles, rows, true);
    std::size_t rowCount = 0;

    ssa::infra::importing::XlsxWorkbookReader::readSheetChunks(
        path, 1'000, [&](ssa::infra::importing::SpreadsheetTable chunk, const bool, const bool) {
            rowCount += chunk.rows.size();
        });

    REQUIRE(rowCount == 1);
}

TEST_CASE("P69 a cell without reference past the last imported column is skipped") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto path = std::filesystem::path{tempDir.path().toStdString()} / "wide.xlsx";
    std::string row = "<row r=\"1\">";
    for (int cell = 0; cell < 600; ++cell) {
        row += "<c t=\"s\"><v>0</v></c>";
    }
    writeSharedStringWorkbook(path, "x", row + "</row>");

    const auto table = ssa::infra::importing::XlsxWorkbookReader::readFirstSheet(path);

    REQUIRE(table.rows.size() == 1);
    REQUIRE(table.rows.front().size() == 512);
}

TEST_CASE("P69 a cell without reference after a reference past column 512 is skipped too") {
    // Codex review 2026-11-16: SS is column 513, so the next cell without "r" is column 514.
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto path = std::filesystem::path{tempDir.path().toStdString()} / "past.xlsx";
    writeSharedStringWorkbook(path, "x",
                              "<row r=\"1\"><c r=\"A1\" t=\"s\"><v>0</v></c>"
                              "<c r=\"SS1\" t=\"s\"><v>0</v></c><c t=\"s\"><v>0</v></c></row>"
                              "<row r=\"2\"><c r=\"1\" t=\"s\"><v>0</v></c>"
                              "<c t=\"s\"><v>0</v></c></row>");

    const auto table = ssa::infra::importing::XlsxWorkbookReader::readFirstSheet(path);

    REQUIRE(table.rows.size() == 2);
    REQUIRE(table.rows[0] == std::vector<std::string>{"x"});
    // A malformed reference ("1") skips only its own cell, as before.
    REQUIRE(table.rows[1] == std::vector<std::string>{"x"});
}

TEST_CASE("P69 a shared string repeated past the decoded text cap fails the worksheet") {
    // 17.000 cells of a 32.768 character shared string decode to 557 million bytes, past the
    // 512 MiB cap; one-row chunks keep the test itself small.
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto path = std::filesystem::path{tempDir.path().toStdString()} / "amplified.xlsx";
    std::string rows;
    for (int rowIndex = 1; rowIndex <= 34; ++rowIndex) {
        rows += "<row r=\"" + std::to_string(rowIndex) + "\">";
        for (int cell = 0; cell < 500; ++cell) {
            rows += "<c t=\"s\"><v>0</v></c>";
        }
        rows += "</row>";
    }
    writeSharedStringWorkbook(path, std::string(32'768, 'x'), rows);
    std::size_t rowCount = 0;
    const auto read = [&] {
        ssa::infra::importing::XlsxWorkbookReader::readSheetChunks(
            path, 1, [&](ssa::infra::importing::SpreadsheetTable chunk, const bool, const bool) {
                rowCount += chunk.rows.size();
            });
    };

    REQUIRE_THROWS_WITH(read(), "xlsx worksheet expands to too much text");
    // 512 MiB / (500 x 32.768) = 32.8: the cap trips inside row 33, while row 32 still waits
    // for the next row to be flushed.
    REQUIRE(rowCount == 31);
}

TEST_CASE("source snapshot gives back the exact file mtime for the staged copy") {
    // Devin review on GitLab MR !1 (2026-11-04): the MSVC clock_cast could already be in native
    // ticks and be scaled again, so every staged copy would be rejected.
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto path = std::filesystem::path{tempDir.path().toStdString()} / "mtime.xlsx";
    {
        std::ofstream out(path, std::ios::binary);
        out << "x";
        REQUIRE(out.good());
    }
    const auto expected = std::filesystem::last_write_time(path);

    std::error_code error;
    const auto snapshot = ssa::infra::importing::inspectSourceFileIdentity(path, error);

    REQUIRE_FALSE(error);
    REQUIRE(snapshot.has_value());
    // Parenthesized: libc++ file times count in __int128, which Catch2 cannot print (macOS CI).
    REQUIRE((snapshot->fileModificationTime() == expected));
}
