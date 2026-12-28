// Catch2 tests of the derivadas import: TXT, TSV and XLSX sources, Python rules, edge sync.
#include "DerivadasImportTestAccess.h"
#include "infra/import/DerivadasSourceReader.h"
#include "infra/import/LegacySpreadsheetConverter.h"
#include "infra/import/SourceFileCapture.h"
#include "infra/sqlite/SqliteConnection.h"
#include "infra/sqlite/SqliteDatabaseWriteLock.h"
#include "infra/sqlite/SqliteDerivadasPort.h"

#include <QCoreApplication>
#include <QTemporaryDir>

#include <catch2/catch_test_macros.hpp>
#include <miniz.h>

#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <future>
#include <map>
#include <memory>
#include <optional>
#include <semaphore>
#include <stop_token>
#include <string>
#include <vector>

namespace {

    std::shared_ptr<ssa::infra::importing::LegacySpreadsheetConverter>
    unavailableLegacyConverter() {
        return std::make_shared<ssa::infra::importing::LegacySpreadsheetConverter>(
            std::filesystem::path{}, nullptr);
    }

    struct Fixture {
        QTemporaryDir directory;
        std::filesystem::path databasePath;

        Fixture() {
            REQUIRE(directory.isValid());
            databasePath = std::filesystem::path{directory.path().toStdString()} / "ssa.sqlite";
            ssa::infra::sqlite::SqliteConnection connection(
                databasePath, ssa::infra::sqlite::SqliteOpenMode::ReadWriteCreate);
            REQUIRE(sqlite3_exec(connection.handle(),
                                 "CREATE TABLE ssa_table ("
                                 "numero_ssa TEXT PRIMARY KEY, derivada_de TEXT);"
                                 "INSERT INTO ssa_table VALUES"
                                 "('202600001', NULL),"
                                 "('202600002', NULL),"
                                 "('202600003', NULL),"
                                 "('202600004', NULL);",
                                 nullptr, nullptr, nullptr) == SQLITE_OK);
        }

        [[nodiscard]] std::filesystem::path path(const std::string& name) const {
            return std::filesystem::path{directory.path().toStdString()} / name;
        }

        [[nodiscard]] std::string parentOf(const std::string& child) const {
            ssa::infra::sqlite::SqliteConnection connection(databasePath);
            ssa::infra::sqlite::SqliteStatement statement(
                connection.handle(), "SELECT COALESCE(derivada_de, '') FROM ssa_table "
                                     "WHERE numero_ssa = ?");
            statement.bindTextOneBased(1, child);
            REQUIRE(statement.step());
            return statement.columnText(0);
        }

        void setParent(const std::string& child, const std::string& parent) const {
            ssa::infra::sqlite::SqliteConnection connection(
                databasePath, ssa::infra::sqlite::SqliteOpenMode::ReadWrite);
            ssa::infra::sqlite::SqliteStatement statement(
                connection.handle(), "UPDATE ssa_table SET derivada_de = ? WHERE numero_ssa = ?");
            statement.bindTextOneBased(1, parent);
            statement.bindTextOneBased(2, child);
            statement.executeAndReset();
        }

        // One text row per result row, columns joined by '|' and NULL as "<null>".
        [[nodiscard]] std::vector<std::string> rows(const std::string& sql) const {
            ssa::infra::sqlite::SqliteConnection connection(databasePath);
            ssa::infra::sqlite::SqliteStatement statement(connection.handle(), sql);
            std::vector<std::string> result;
            while (statement.step()) {
                std::string row;
                for (int column = 0; column < statement.columnCount(); ++column) {
                    row += column == 0 ? "" : "|";
                    row += sqlite3_column_type(statement.handle(), column) == SQLITE_NULL
                               ? "<null>"
                               : statement.columnText(column);
                }
                result.push_back(std::move(row));
            }
            return result;
        }

        [[nodiscard]] std::vector<std::string> sheetEdges() const {
            return rows("SELECT parent_ssa, child_ssa, relation_raw_label FROM ssa_derivada_source "
                        "WHERE source_name = 'sheet_derivadas' AND is_active = 1 "
                        "ORDER BY parent_ssa, child_ssa");
        }

        [[nodiscard]] bool syncTablesExist() const {
            return !rows("SELECT name FROM sqlite_master WHERE name = 'ssa_derivada_sync_run'")
                        .empty();
        }
    };

    void writeText(const std::filesystem::path& path, const std::string& text) {
        std::ofstream output(path, std::ios::binary);
        REQUIRE(output.is_open());
        output << text;
        REQUIRE(output.good());
    }

    void addZipEntry(mz_zip_archive& zip, const std::string& path, const std::string& content) {
        REQUIRE(mz_zip_writer_add_mem(&zip, path.c_str(), content.data(), content.size(),
                                      MZ_BEST_COMPRESSION) != 0);
    }

    std::string inlineCell(const std::string& reference, const std::string& value) {
        return "<c r=\"" + reference + "\" t=\"inlineStr\"><is><t>" + value + "</t></is></c>";
    }

    std::string sheetXml(const std::vector<std::vector<std::string>>& rows) {
        std::string xml = R"xml(<?xml version="1.0" encoding="UTF-8"?>
<worksheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main"><sheetData>)xml";
        for (std::size_t rowIndex = 0; rowIndex < rows.size(); ++rowIndex) {
            xml += "<row r=\"" + std::to_string(rowIndex + 1) + "\">";
            for (std::size_t column = 0; column < rows[rowIndex].size(); ++column) {
                xml += inlineCell(std::string(1, static_cast<char>('A' + column)) +
                                      std::to_string(rowIndex + 1),
                                  rows[rowIndex][column]);
            }
            xml += "</row>";
        }
        return xml + "</sheetData></worksheet>";
    }

    void writeWorkbook(const std::filesystem::path& path,
                       const std::vector<std::vector<std::vector<std::string>>>& sheets) {
        mz_zip_archive zip{};
        REQUIRE(mz_zip_writer_init_file(&zip, path.string().c_str(), 0) != 0);
        addZipEntry(zip, "[Content_Types].xml",
                    R"xml(<?xml version="1.0" encoding="UTF-8"?>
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
            workbook += "<sheet name=\"Sheet" + number + "\" sheetId=\"" + number +
                        "\" r:id=\"rId" + number + "\"/>";
            relationships +=
                "<Relationship Id=\"rId" + number +
                "\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/"
                "worksheet\" Target=\"worksheets/sheet" +
                number + ".xml\"/>";
            addZipEntry(zip, "xl/worksheets/sheet" + number + ".xml", sheetXml(sheets[index]));
        }
        addZipEntry(zip, "xl/workbook.xml", workbook + "</sheets></workbook>");
        addZipEntry(zip, "xl/_rels/workbook.xml.rels", relationships + "</Relationships>");
        REQUIRE(mz_zip_writer_finalize_archive(&zip) != 0);
        REQUIRE(mz_zip_writer_end(&zip) != 0);
    }

    ssa::ports::ImportDerivationsRequest requestFor(const std::filesystem::path& path) {
        return {{path}};
    }

    using Rows = std::vector<std::string>;

} // namespace

TEST_CASE("derivadas import stores sheet edges as a sync source without writing derivada_de") {
    const Fixture fixture;
    const auto source = fixture.path("derivadas.csv");
    writeText(source, "ssa_mae,ssa_filha\n202699999,202600001\n202699999,202600001\n");
    ssa::infra::sqlite::SqliteDerivadasPort port(fixture.databasePath,
                                                 unavailableLegacyConverter());

    const auto result = port.importDerivations(requestFor(source));

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(fixture.sheetEdges() == Rows{"202699999|202600001|<null>"});
    REQUIRE(fixture.parentOf("202600001").empty());
    REQUIRE(fixture.rows("SELECT sync_run_id, mode, actor, managed_sources, status, db_edges, "
                         "sheet_edges, merged_edges, active_edges, orphan_parent_count, "
                         "message = '{\"graph_fingerprint\": \"' || graph_fingerprint || '\"}' "
                         "FROM ssa_derivada_sync_run") ==
            Rows{"1|sync|importer-derivadas-sync|db_field,sheet_derivadas|ok|0|1|1|1|1|1"});
}

// Review of PR #22: with the database write lock held past the wait, the result carries the
// code the screen turns into "espere terminar e tente de novo", with the holder, and writes
// nothing.
TEST_CASE("derivadas import reports a held database lock with the code the screen recognizes") {
    const Fixture fixture;
    const auto source = fixture.path("derivadas.csv");
    writeText(source, "ssa_mae,ssa_filha\n202699999,202600001\n");
    const ssa::infra::sqlite::SqliteDatabaseWriteLock heldLock(fixture.databasePath);
    REQUIRE(heldLock.acquired());
    ssa::infra::sqlite::SqliteDerivadasPort port(fixture.databasePath,
                                                 unavailableLegacyConverter());

    const auto result = port.importDerivations(requestFor(source));

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(result.message == "database_write_lock_failed holder_pid=" +
                                  std::to_string(QCoreApplication::applicationPid()));
    REQUIRE_FALSE(fixture.syncTablesExist());
}

TEST_CASE("derivadas import merges the derivada_de field with the sheet edges") {
    const Fixture fixture;
    fixture.setParent("202600004", "202600003");
    fixture.setParent("202600002", "202600001");
    const auto source = fixture.path("partial.csv");
    writeText(source, "parent_ssa,child_ssa,relation_label\n202600001,202600002,Derivada da\n");
    ssa::infra::sqlite::SqliteDerivadasPort port(fixture.databasePath,
                                                 unavailableLegacyConverter());

    const auto result = port.importDerivations(requestFor(source));

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(fixture.rows("SELECT parent_ssa, child_ssa, source_flags, relation_type, "
                         "relation_raw_label FROM ssa_derivada_matrix WHERE active = 1 "
                         "ORDER BY parent_ssa") ==
            Rows{"202600001|202600002|3|2|Derivada da", "202600003|202600004|1|1|<null>"});
    REQUIRE(fixture.rows("SELECT ancestor_ssa, descendant_ssa FROM ssa_derivada_closure "
                         "ORDER BY ancestor_ssa") ==
            Rows{"202600001|202600002", "202600003|202600004"});
    REQUIRE(fixture.rows("SELECT COUNT(*) FROM ssa_derivada_summary") == Rows{"4"});
}

TEST_CASE("derivadas import keeps typed null words as relation labels") {
    // P16: pandas turned "nan" or "None" typed in the sheet into a missing label.
    for (const auto* label : {"nan", "None", "<NA>", "NULL", "-", "N/A"}) {
        INFO(label);
        const Fixture fixture;
        const auto source = fixture.path("literal.csv");
        writeText(source, std::string{"parent_ssa,child_ssa,relation_label\n202600001,202600002,"} +
                              label + "\n");
        ssa::infra::sqlite::SqliteDerivadasPort port(fixture.databasePath,
                                                     unavailableLegacyConverter());
        REQUIRE(port.importDerivations(requestFor(source)).ok());
        REQUIRE(fixture.sheetEdges() == Rows{std::string{"202600001|202600002|"} + label});
    }
}

TEST_CASE("derivadas import reads TXT and TSV as explicit sources") {
    const Fixture fixture;
    const auto txt = fixture.path("first.txt");
    const auto tsv = fixture.path("second.tsv");
    writeText(txt, "\xEF\xBB\xBFparent_ssa,child_ssa\n\n202600001,202600002\n");
    writeText(tsv, "numero_ssa_mae\tnumero_ssa_filha\n202600002\t202600003\n");
    ssa::infra::sqlite::SqliteDerivadasPort port(fixture.databasePath,
                                                 unavailableLegacyConverter());

    const auto result = port.importDerivations({{txt, tsv}});

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(fixture.sheetEdges() ==
            Rows{"202600001|202600002|<null>", "202600002|202600003|<null>"});
}

// External review 2026-12-28: a line break inside quotes refused the whole file; pandas reads it.
TEST_CASE("derivadas import reads a quoted cell with a line break and refuses an open quote") {
    const Fixture fixture;
    const auto source = fixture.path("quoted.csv");
    writeText(source, "parent_ssa,child_ssa,observacao\r\n202600001,202600002,\"duas\r\n\r\nlinhas "
                      "\"\"x\"\"\"\r\n202600002,202600003,\r\n");
    ssa::infra::sqlite::SqliteDerivadasPort port(fixture.databasePath,
                                                 unavailableLegacyConverter());

    REQUIRE(port.importDerivations(requestFor(source)).status ==
            ssa::ports::WorkflowStatus::Succeeded);
    const Rows edges{"202600001|202600002|<null>", "202600002|202600003|<null>"};
    REQUIRE(fixture.sheetEdges() == edges);

    writeText(source, "parent_ssa,child_ssa\n202600004,\"202600005\n202600006,202600007\n");
    REQUIRE_FALSE(port.importDerivations(requestFor(source)).ok());
    REQUIRE(fixture.sheetEdges() == edges);
}

TEST_CASE("derivadas import refuses a text file over the size limit of a spreadsheet") {
    const Fixture fixture;
    const auto source = fixture.path("huge.csv");
    writeText(source, "parent_ssa,child_ssa\n202600001,202600002\n");
    std::filesystem::resize_file(source, ssa::infra::importing::kMaxSourceFileBytes + 1);
    ssa::infra::sqlite::SqliteDerivadasPort port(fixture.databasePath,
                                                 unavailableLegacyConverter());

    const auto result = port.importDerivations(requestFor(source));

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Rejected);
    REQUIRE(result.message == "file_too_large max_bytes=134217728");
    REQUIRE_FALSE(fixture.syncTablesExist());
}

TEST_CASE("derivadas import reads every worksheet from XLSX and XLSM") {
    const Fixture fixture;
    const auto xlsx = fixture.path("first.xlsx");
    const auto xlsm = fixture.path("second.xlsm");
    writeWorkbook(xlsx, {{{"cover"}}, {{"parent_ssa", "child_ssa"}, {"202600001", "202600002"}}});
    writeWorkbook(xlsm, {{{"ssa_pai", "ssa_derivada", "Tipo Rela\xC3\xA7\xC3\xA3o"},
                          {"202600002", "202600003", " Complementa a "}}});
    ssa::infra::sqlite::SqliteDerivadasPort port(fixture.databasePath,
                                                 unavailableLegacyConverter());

    const auto result = port.importDerivations({{xlsx, xlsm}});

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(fixture.sheetEdges() ==
            Rows{"202600001|202600002|<null>", "202600002|202600003|Complementa a"});
}

TEST_CASE("derivadas import reads every relation of the visual matrix used by Python") {
    const Fixture fixture;
    const auto source = fixture.path("SSAs Derivadas e Relacionadas.xlsx");
    writeWorkbook(source, {{{"SSAs Derivadas e Relacionadas", "", ""},
                            {"N\xC3\xBAmero da SSA",
                             "Rela\xC3\xA7"
                             "ao",
                             "N\xC3\xBAmero da SSA"},
                            {"202600001", "", ""},
                            {"202600002", "Derivada da", "202600001"},
                            {"202600003", "Complementa a", "202600002"},
                            {"202600004", "", "202600001"},
                            {"202600004", "Consequ\xC3\xAAncia a", ""}}});
    ssa::infra::sqlite::SqliteDerivadasPort port(fixture.databasePath,
                                                 unavailableLegacyConverter());

    const auto result = port.importDerivations(requestFor(source));

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(fixture.sheetEdges() == Rows{"202600001|202600002|Derivada da",
                                         "202600001|202600004|<null>",
                                         "202600002|202600003|Complementa a"});
    REQUIRE(fixture.parentOf("202600002").empty());
}

TEST_CASE("derivadas reader matches the Python sheet file name rule") {
    using ssa::infra::importing::DerivadasSourceReader;
    REQUIRE(DerivadasSourceReader::isDerivadasSheetFile(
        "SSAs Derivadas e Relacionadas_24-07-2026_0829AM__1.xlsx"));
    REQUIRE(DerivadasSourceReader::isDerivadasSheetFile(" ssas derivadas e relacionadas.XLSX "));
    REQUIRE_FALSE(DerivadasSourceReader::isDerivadasSheetFile("SSAs Derivadas.xlsx"));
    REQUIRE_FALSE(
        DerivadasSourceReader::isDerivadasSheetFile("SSAs Derivadas e Relacionadas.xlsm"));
}

TEST_CASE("derivadas import skips invalid rows and self loops as Python") {
    const Fixture fixture;
    const auto source = fixture.path("mixed.csv");
    writeText(source, "parent_ssa,child_ssa\n202600003,202600003\nabc,202600002\n"
                      "202600001,202600002\n197900001,202600004\n");
    ssa::infra::sqlite::SqliteDerivadasPort port(fixture.databasePath,
                                                 unavailableLegacyConverter());

    const auto result = port.importDerivations(requestFor(source));

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(fixture.sheetEdges() == Rows{"202600001|202600002|<null>"});
}

TEST_CASE("derivadas import keeps every parent of a child as Python") {
    const Fixture fixture;
    const auto source = fixture.path("multiparent.csv");
    writeText(source, "parent_ssa,child_ssa\n202600001,202600003\n202600002,202600003\n");
    ssa::infra::sqlite::SqliteDerivadasPort port(fixture.databasePath,
                                                 unavailableLegacyConverter());

    const auto result = port.importDerivations(requestFor(source));

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(fixture.sheetEdges() ==
            Rows{"202600001|202600003|<null>", "202600002|202600003|<null>"});
    REQUIRE(fixture.rows("SELECT multiparent_count FROM ssa_derivada_sync_run") == Rows{"1"});
}

// Owner 2026-12-17 (P189 d): a relation report can be partial, so an edge it lacks is not taken
// as removed; the edges of every load add up. Replaces "derivadas import deactivates sheet edges
// absent from the next import" (docs/development/approved-test-removals.md, 2026-12-17).
TEST_CASE("derivadas import keeps sheet edges absent from a later import") {
    const Fixture fixture;
    const auto first = fixture.path("first.csv");
    const auto second = fixture.path("second.csv");
    writeText(first, "parent_ssa,child_ssa\n202600001,202600002\n");
    writeText(second, "parent_ssa,child_ssa\n202600003,202600004\n");
    ssa::infra::sqlite::SqliteDerivadasPort port(fixture.databasePath,
                                                 unavailableLegacyConverter());
    REQUIRE(port.importDerivations(requestFor(first)).ok());

    const auto result = port.importDerivations(requestFor(second));

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(fixture.sheetEdges() ==
            Rows{"202600001|202600002|<null>", "202600003|202600004|<null>"});
    REQUIRE(fixture.rows("SELECT parent_ssa, active, source_flags FROM ssa_derivada_matrix "
                         "ORDER BY parent_ssa") == Rows{"202600001|1|2", "202600003|1|2"});
    REQUIRE(fixture.rows("SELECT sync_run_id, status FROM ssa_derivada_sync_run") ==
            Rows{"1|ok", "2|ok"});
}

// Owner 2026-12-17 (P191): "Substituir relacoes pela planilha" first shows what would leave and
// writes nothing; the replacement then turns off the sheet edges the file lacks, and a relation
// the derivada_de field keeps stays.
TEST_CASE("derivadas replacement previews what would leave and replaces only the sheet edges") {
    const Fixture fixture;
    fixture.setParent("202600004", "202600003");
    const auto first = fixture.path("first.csv");
    // Only the SAM relation report can replace (owner 2026-12-18: it must hold after a rescan).
    const auto second = fixture.path("SSAs Derivadas e Relacionadas_02-12-2026.xlsx");
    writeText(first, "parent_ssa,child_ssa\n202600001,202600002\n202600003,202600004\n");
    writeWorkbook(second, {{{"parent_ssa", "child_ssa"}, {"202600002", "202600003"}}});
    ssa::infra::sqlite::SqliteDerivadasPort port(fixture.databasePath,
                                                 unavailableLegacyConverter());
    REQUIRE(port.importDerivations(requestFor(first)).ok());
    auto notAReport = requestFor(first);
    notAReport.mode = ssa::ports::DerivationsSheetMode::PreviewReplace;
    REQUIRE(port.importDerivations(notAReport).status == ssa::ports::WorkflowStatus::Rejected);
    const auto sheetBefore = fixture.sheetEdges();
    const auto runsBefore = fixture.rows("SELECT COUNT(*) FROM ssa_derivada_sync_run");

    auto preview = requestFor(second);
    preview.mode = ssa::ports::DerivationsSheetMode::PreviewReplace;
    const auto previewed = port.importDerivations(preview);

    REQUIRE(previewed.status == ssa::ports::WorkflowStatus::NoChanges);
    REQUIRE(previewed.derivationsReplacement.has_value());
    // 202600001 > 202600002 leaves; 202600003 > 202600004 stays through derivada_de; the file
    // brings 202600002 > 202600003.
    REQUIRE(previewed.derivationsReplacement->removed ==
            std::vector<std::pair<std::string, std::string>>{{"202600001", "202600002"}});
    REQUIRE(previewed.derivationsReplacement->kept == 1);
    REQUIRE(previewed.derivationsReplacement->added == 1);
    REQUIRE(fixture.sheetEdges() == sheetBefore);
    REQUIRE(fixture.rows("SELECT COUNT(*) FROM ssa_derivada_sync_run") == runsBefore);

    auto replace = requestFor(second);
    replace.mode = ssa::ports::DerivationsSheetMode::Replace;
    const auto replaced = port.importDerivations(replace);

    REQUIRE(replaced.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(fixture.sheetEdges() == Rows{"202600002|202600003|<null>"});
    REQUIRE(fixture.rows("SELECT parent_ssa, child_ssa FROM ssa_derivada_matrix WHERE active = 1 "
                         "ORDER BY parent_ssa") ==
            Rows{"202600002|202600003", "202600003|202600004"});
}

// Owner 2026-12-18 (P191, preview split by relation type): the relations that would leave are
// also counted by the relation type of the report; one stored without type counts under "".
TEST_CASE("derivadas replacement preview counts the relations that would leave by type") {
    const Fixture fixture;
    const auto first = fixture.path("first.csv");
    const auto report = fixture.path("SSAs Derivadas e Relacionadas_03-12-2026.xlsx");
    writeText(first, "parent_ssa,child_ssa,relation_label\n202600001,202600002,Derivada da\n"
                     "202600002,202600003,Derivada da\n202600003,202600004,Complementa a\n"
                     "202600004,202600005,\n202600005,202600006,Derivada da\n");
    writeWorkbook(report, {{{"parent_ssa", "child_ssa"}, {"202600005", "202600006"}}});
    ssa::infra::sqlite::SqliteDerivadasPort port(fixture.databasePath,
                                                 unavailableLegacyConverter());
    REQUIRE(port.importDerivations(requestFor(first)).ok());

    auto preview = requestFor(report);
    preview.mode = ssa::ports::DerivationsSheetMode::PreviewReplace;
    const auto previewed = port.importDerivations(preview);

    REQUIRE(previewed.derivationsReplacement.has_value());
    REQUIRE(previewed.derivationsReplacement->removed.size() == 4);
    REQUIRE(previewed.derivationsReplacement->removedByType ==
            std::map<std::string, std::size_t>{{"", 1}, {"Complementa a", 1}, {"Derivada da", 2}});
}

// Owner 2026-12-17 (P191 (1), "estamos perdendo rastreabilidade"): the files of an import of
// derivadas are kept in docs_entrada - a relation report under its SAM name in docs_entrada
// itself, another name in docs_entrada/derivadas; the same file is not copied twice, and another
// file of the same name gets _2.
TEST_CASE("derivadas import keeps each chosen file in docs_entrada") {
    const Fixture fixture;
    const auto input = fixture.path("docs_entrada");
    const auto external = fixture.path("externo");
    std::filesystem::create_directories(external);
    const auto report = external / "SSAs Derivadas e Relacionadas_01-12-2026.xlsx";
    writeWorkbook(report, {{{"parent_ssa", "child_ssa"}, {"202600001", "202600002"}}});
    const auto other = external / "relacoes.csv";
    writeText(other, "parent_ssa,child_ssa\n202600002,202600003\n");
    ssa::infra::sqlite::SqliteDerivadasPort port(fixture.databasePath, unavailableLegacyConverter(),
                                                 input);
    const auto filesIn = [](const std::filesystem::path& folder) {
        std::vector<std::string> names;
        for (const auto& entry : std::filesystem::directory_iterator(folder)) {
            if (entry.is_regular_file()) {
                names.push_back(entry.path().filename().string());
            }
        }
        std::ranges::sort(names);
        return names;
    };

    REQUIRE(port.importDerivations({{report, other}}).ok());
    REQUIRE(filesIn(input) == Rows{"SSAs Derivadas e Relacionadas_01-12-2026.xlsx"});
    REQUIRE(filesIn(input / "derivadas") == Rows{"relacoes.csv"});

    REQUIRE(port.importDerivations({{report, other}}).ok());
    writeText(other, "parent_ssa,child_ssa\n202600003,202600004\n");
    REQUIRE(port.importDerivations(requestFor(other)).ok());

    REQUIRE(filesIn(input) == Rows{"SSAs Derivadas e Relacionadas_01-12-2026.xlsx"});
    REQUIRE(filesIn(input / "derivadas") == Rows{"relacoes.csv", "relacoes_2.csv"});
}

// Owner 2026-12-18 ("Reimportar tudo" brought back what "Substituir relacoes" removed): after a
// replacement the other relation reports of docs_entrada and processadas sit in
// docs_entrada/derivadas/substituidos, which no rescan reads; the preview counts them first. An
// import that only adds moves nothing.
TEST_CASE("derivadas replacement moves the other relation reports out of the rescan folders") {
    const Fixture fixture;
    const auto input = fixture.path("docs_entrada");
    const auto processed = input / "processadas";
    const auto external = fixture.path("externo");
    std::filesystem::create_directories(processed);
    std::filesystem::create_directories(external);
    const auto oldTop = input / "SSAs Derivadas e Relacionadas_01-11-2026.xlsx";
    const auto oldProcessed = processed / "SSAs Derivadas e Relacionadas_01-10-2026.xlsx";
    const auto replacing = external / "SSAs Derivadas e Relacionadas_01-12-2026.xlsx";
    writeWorkbook(oldTop, {{{"parent_ssa", "child_ssa"}, {"202600001", "202600002"}}});
    writeWorkbook(oldProcessed, {{{"parent_ssa", "child_ssa"}, {"202600001", "202600003"}}});
    writeWorkbook(replacing, {{{"parent_ssa", "child_ssa"}, {"202600002", "202600003"}}});
    ssa::infra::sqlite::SqliteDerivadasPort port(fixture.databasePath, unavailableLegacyConverter(),
                                                 input);
    const auto retired = input / "derivadas" / "substituidos";

    REQUIRE(port.importDerivations(requestFor(oldTop)).ok());
    REQUIRE_FALSE(std::filesystem::exists(retired));

    auto preview = requestFor(replacing);
    preview.mode = ssa::ports::DerivationsSheetMode::PreviewReplace;
    const auto previewed = port.importDerivations(preview);
    REQUIRE(previewed.derivationsReplacement.has_value());
    REQUIRE(previewed.derivationsReplacement->reportsRetired == 2);
    REQUIRE(std::filesystem::exists(oldTop));

    auto replace = requestFor(replacing);
    replace.mode = ssa::ports::DerivationsSheetMode::Replace;
    REQUIRE(port.importDerivations(replace).ok());

    REQUIRE(std::filesystem::exists(input / replacing.filename()));
    REQUIRE_FALSE(std::filesystem::exists(oldTop));
    REQUIRE_FALSE(std::filesystem::exists(oldProcessed));
    REQUIRE(std::filesystem::exists(retired / oldTop.filename()));
    REQUIRE(std::filesystem::exists(retired / oldProcessed.filename()));
    REQUIRE(fixture.sheetEdges() == Rows{"202600002|202600003|<null>"});
}

TEST_CASE("derivadas import rejects sources without parent and child columns") {
    const Fixture fixture;
    const auto empty = fixture.path("empty.csv");
    const auto unknown = fixture.path("unknown.csv");
    const auto other = fixture.path("other.xlsx");
    writeText(empty, "");
    writeText(unknown, "other,value\na,b\n");
    writeWorkbook(other, {{{"other", "value"}, {"a", "b"}}});
    ssa::infra::sqlite::SqliteDerivadasPort port(fixture.databasePath,
                                                 unavailableLegacyConverter());

    for (const auto& source : {empty, unknown, other}) {
        const auto result = port.importDerivations(requestFor(source));
        REQUIRE(result.status == ssa::ports::WorkflowStatus::Rejected);
        REQUIRE_FALSE(fixture.syncTablesExist());
    }
}

TEST_CASE("derivadas import accepts a workbook without data rows as no relations") {
    const Fixture fixture;
    const auto cover = fixture.path("cover.xlsx");
    writeWorkbook(cover, {{{"SSAs Derivadas e Relacionadas"}}});
    ssa::infra::sqlite::SqliteDerivadasPort port(fixture.databasePath,
                                                 unavailableLegacyConverter());

    const auto result = port.importDerivations(requestFor(cover));

    REQUIRE(result.ok());
    REQUIRE(result.warning);
    REQUIRE(result.message.find("1 source without derivation relations") != std::string::npos);
    REQUIRE(fixture.sheetEdges().empty());
}

TEST_CASE("derivadas import writes nothing when a later source is invalid") {
    const Fixture fixture;
    const auto valid = fixture.path("valid.csv");
    const auto unsupported = fixture.path("unsupported.json");
    writeText(valid, "parent_ssa,child_ssa\n202600001,202600002\n");
    writeText(unsupported, "{}\n");
    ssa::infra::sqlite::SqliteDerivadasPort port(fixture.databasePath,
                                                 unavailableLegacyConverter());

    const auto result = port.importDerivations({{valid, unsupported}});

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Rejected);
    REQUIRE_FALSE(fixture.syncTablesExist());
}

TEST_CASE("derivadas import writes no new run when the graph is already stored") {
    const Fixture fixture;
    const auto source = fixture.path("same.csv");
    writeText(source, "parent_ssa,child_ssa\n202600001,202600002\n");
    ssa::infra::sqlite::SqliteDerivadasPort port(fixture.databasePath,
                                                 unavailableLegacyConverter());
    REQUIRE(port.importDerivations(requestFor(source)).ok());

    const auto result = port.importDerivations(requestFor(source));

    REQUIRE(result.status == ssa::ports::WorkflowStatus::NoChanges);
    REQUIRE(fixture.rows("SELECT COUNT(*) FROM ssa_derivada_sync_run") == Rows{"1"});
}

TEST_CASE("derivadas import reports one row per sheet and the active derivations") {
    // 2026-11-16: an import of a derivadas sheet only left the import window empty (no summary,
    // no file row, no errors section) because this result had no import summary.
    const Fixture fixture;
    const auto source = fixture.path("relations.csv");
    writeText(source, "parent_ssa,child_ssa\n202600001,202600002\n202600003,202600003\n"
                      "abc,202600004\n202600002,202600004\n");
    ssa::infra::sqlite::SqliteDerivadasPort port(fixture.databasePath,
                                                 unavailableLegacyConverter());

    const auto first = port.importDerivations(requestFor(source));

    REQUIRE(first.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(first.importSummary.has_value());
    REQUIRE(first.importSummary->discovered == 1);
    REQUIRE(first.importSummary->accepted == 1);
    REQUIRE(first.importSummary->activeDerivations == std::optional<std::size_t>{2});
    REQUIRE(first.importSummary->files.size() == 1);
    const auto& file = first.importSummary->files.front();
    REQUIRE(file.source == "relations.csv");
    REQUIRE(file.status == ssa::ports::ImportFileStatus::Applied);
    REQUIRE(file.derivadas.has_value());
    REQUIRE(file.derivadas->acceptedEdges == 2);
    REQUIRE(file.derivadas->droppedEdges == 2);

    // The same graph again: nothing written, the stored count is still reported.
    const auto second = port.importDerivations(requestFor(source));

    REQUIRE(second.status == ssa::ports::WorkflowStatus::NoChanges);
    REQUIRE(second.importSummary.has_value());
    REQUIRE(second.importSummary->activeDerivations == std::optional<std::size_t>{2});
    REQUIRE(second.importSummary->files.front().status == ssa::ports::ImportFileStatus::NoChanges);
}

TEST_CASE("derivadas import of a real SAM sheet reports its rows and active derivations") {
    // Local validation with a real "SSAs Derivadas e Relacionadas" export (not in Git).
    const char* sheetPath = std::getenv("SSA_DERIVADAS_REAL_SHEET");
    if (sheetPath == nullptr || *sheetPath == '\0') {
        SKIP("SSA_DERIVADAS_REAL_SHEET is not set");
    }
    const Fixture fixture;
    const std::filesystem::path sheet{
        std::u8string{reinterpret_cast<const char8_t*>(sheetPath),
                      reinterpret_cast<const char8_t*>(sheetPath) + std::strlen(sheetPath)}};
    ssa::infra::sqlite::SqliteDerivadasPort port(fixture.databasePath,
                                                 unavailableLegacyConverter());

    const auto first = port.importDerivations(requestFor(sheet));

    INFO(first.message);
    INFO(first.diagnostic);
    REQUIRE(first.ok());
    REQUIRE(first.importSummary.has_value());
    REQUIRE(first.importSummary->files.size() == 1);
    const auto& file = first.importSummary->files.front();
    REQUIRE(file.derivadas.has_value());
    REQUIRE(file.derivadas->acceptedEdges > 0);
    REQUIRE(first.importSummary->activeDerivations.has_value());
    REQUIRE(*first.importSummary->activeDerivations > 0);
    WARN("real sheet: " << file.derivadas->acceptedEdges << " accepted, "
                        << file.derivadas->droppedEdges << " dropped, "
                        << *first.importSummary->activeDerivations << " active");

    const auto second = port.importDerivations(requestFor(sheet));

    REQUIRE(second.status == ssa::ports::WorkflowStatus::NoChanges);
    REQUIRE(second.importSummary->activeDerivations == first.importSummary->activeDerivations);
}

TEST_CASE("derivadas import cancels at a parsing checkpoint and leaves the database reusable") {
    const Fixture fixture;
    const auto source = fixture.path("large.csv");
    writeText(source, "parent_ssa,child_ssa\n" + std::string(8'192, 'x') + ",202600002\n");
    std::stop_source stopSource;
    std::binary_semaphore parsingEntered{0};
    std::binary_semaphore resumeAfterParsing{0};
    const auto blockAtParsingCheckpoint = [&] {
        parsingEntered.release();
        std::stop_callback resumeOnStop(stopSource.get_token(),
                                        [&] { resumeAfterParsing.release(); });
        resumeAfterParsing.acquire();
    };
    ssa::infra::sqlite::SqliteDerivadasPort port(fixture.databasePath,
                                                 unavailableLegacyConverter());
    auto operation = std::async(std::launch::async, [&] {
        return ssa::infra::importing::DerivadasImportTestAccess::importWithCheckpoints(
            port, requestFor(source), stopSource.get_token(), blockAtParsingCheckpoint);
    });

    const bool parsingObserved = parsingEntered.try_acquire_for(std::chrono::seconds{1});
    stopSource.request_stop();
    const bool canceledPromptly =
        operation.wait_for(std::chrono::milliseconds{500}) == std::future_status::ready;
    if (!canceledPromptly) {
        REQUIRE(operation.wait_for(std::chrono::seconds{1}) == std::future_status::ready);
    }
    const auto result = operation.get();
    REQUIRE(parsingObserved);
    REQUIRE(canceledPromptly);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Canceled);
    REQUIRE_FALSE(fixture.syncTablesExist());

    writeText(source, "parent_ssa,child_ssa\n202600001,202600002\n");
    REQUIRE(port.importDerivations(requestFor(source)).status ==
            ssa::ports::WorkflowStatus::Succeeded);
}

TEST_CASE("derivadas import cancels while waiting for SQLite and remains reusable") {
    const Fixture fixture;
    const auto source = fixture.path("locked.csv");
    writeText(source, "parent_ssa,child_ssa\n202600001,202600002\n");
    ssa::infra::sqlite::SqliteConnection blocker(fixture.databasePath,
                                                 ssa::infra::sqlite::SqliteOpenMode::ReadWrite);
    REQUIRE(sqlite3_exec(blocker.handle(), "BEGIN EXCLUSIVE", nullptr, nullptr, nullptr) ==
            SQLITE_OK);
    const auto busyEntered =
        std::make_shared<ssa::infra::sqlite::SqliteDerivadasPort::SynchronizationSemaphore>(0);
    ssa::infra::sqlite::SqliteDerivadasPort port(fixture.databasePath, unavailableLegacyConverter(),
                                                 {}, {.busyEntered = busyEntered});
    std::stop_source stopSource;
    auto operation = std::async(std::launch::async, [&] {
        return port.importDerivations(requestFor(source), stopSource.get_token());
    });

    const bool busyObserved = busyEntered->try_acquire_for(std::chrono::seconds{1});
    stopSource.request_stop();
    const bool canceledPromptly =
        operation.wait_for(std::chrono::milliseconds{500}) == std::future_status::ready;
    REQUIRE(sqlite3_exec(blocker.handle(), "ROLLBACK", nullptr, nullptr, nullptr) == SQLITE_OK);
    if (!canceledPromptly) {
        REQUIRE(operation.wait_for(std::chrono::seconds{1}) == std::future_status::ready);
    }
    const auto result = operation.get();
    REQUIRE(busyObserved);
    REQUIRE(canceledPromptly);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Canceled);
    REQUIRE_FALSE(fixture.syncTablesExist());
    REQUIRE(port.importDerivations(requestFor(source)).status ==
            ssa::ports::WorkflowStatus::Succeeded);
}

TEST_CASE("derivadas legacy XLS import exposes converter preflight") {
    const Fixture fixture;
    const auto source = fixture.path("legacy.xls");
    writeText(source, "legacy fixture");
    auto converter = std::make_shared<ssa::infra::importing::LegacySpreadsheetConverter>(
        fixture.path("missing-soffice"), nullptr);
    ssa::infra::sqlite::SqliteDerivadasPort port(fixture.databasePath, converter);

    REQUIRE_FALSE(port.legacySpreadsheetConverterAvailable());
    const auto result = port.importDerivations(requestFor(source));

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Rejected);
    REQUIRE(result.message.find("LibreOffice") != std::string::npos);
    REQUIRE_FALSE(fixture.syncTablesExist());
}
