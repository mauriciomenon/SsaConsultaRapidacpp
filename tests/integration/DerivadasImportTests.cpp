#include "DerivadasImportTestAccess.h"
#include "infra/import/DerivadasSourceReader.h"
#include "infra/import/LegacySpreadsheetConverter.h"
#include "infra/sqlite/SqliteConnection.h"
#include "infra/sqlite/SqliteDerivadasPort.h"

#include <QTemporaryDir>

#include <catch2/catch_test_macros.hpp>
#include <miniz.h>

#include <filesystem>
#include <fstream>
#include <future>
#include <memory>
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

TEST_CASE("derivadas import normalizes the documented SSA number forms") {
    const Fixture fixture;
    const auto source = fixture.path("normalized.csv");
    writeText(source, "parent_ssa,numero_ssa\n 2026-00001 ,202600002.0\n202600002, 2026-00003 \n");
    ssa::infra::sqlite::SqliteDerivadasPort port(fixture.databasePath,
                                                 unavailableLegacyConverter());

    const auto result = port.importDerivations(requestFor(source));

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(fixture.sheetEdges() ==
            Rows{"202600001|202600002|<null>", "202600002|202600003|<null>"});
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

TEST_CASE("derivadas reader lists every dropped edge with its row and values") {
    const Fixture fixture;
    const auto source = fixture.path("dropped.csv");
    writeText(source, "parent_ssa,child_ssa\n202600003,202600003\nabc,202600002\n"
                      "202600001,xyz\n202600001,202600002\n");

    const auto result = ssa::infra::importing::DerivadasSourceReader::read(source);

    REQUIRE(result.ok());
    REQUIRE(result.edges.size() == 1);
    REQUIRE(result.droppedEdges ==
            Rows{"linha 2: pai='202600003' filho='202600003' (aponta para si)",
                 "linha 3: pai='abc' filho='202600002' (pai invalido)",
                 "linha 4: pai='202600001' filho='xyz' (filho invalido)"});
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

TEST_CASE("derivadas import keeps the last label of a pair repeated across files") {
    const Fixture fixture;
    const auto first = fixture.path("first.csv");
    const auto second = fixture.path("second.csv");
    const auto third = fixture.path("third.csv");
    writeText(first, "parent_ssa,child_ssa,relation_label\n202600001,202600002,Derivada da\n");
    writeText(second, "parent_ssa,child_ssa,relation_label\n202600001,202600002,Afeta a\n");
    writeText(third, "parent_ssa,child_ssa,relation_label\n202600001,202600002,\n");
    ssa::infra::sqlite::SqliteDerivadasPort port(fixture.databasePath,
                                                 unavailableLegacyConverter());

    const auto result = port.importDerivations({{first, second, third}});

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(fixture.sheetEdges() == Rows{"202600001|202600002|Afeta a"});
    REQUIRE(fixture.rows("SELECT sheet_edges, merged_edges FROM ssa_derivada_sync_run") ==
            Rows{"3|1"});
}

TEST_CASE("derivadas import deactivates sheet edges absent from the next import") {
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
    REQUIRE(fixture.sheetEdges() == Rows{"202600003|202600004|<null>"});
    REQUIRE(fixture.rows("SELECT parent_ssa, active, source_flags FROM ssa_derivada_matrix "
                         "ORDER BY parent_ssa") == Rows{"202600001|0|0", "202600003|1|2"});
    REQUIRE(fixture.rows("SELECT sync_run_id, status FROM ssa_derivada_sync_run") ==
            Rows{"1|ok", "2|ok"});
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

TEST_CASE("derivadas import rejects invalid execution options before reading") {
    const Fixture fixture;
    const auto source = fixture.path("invalid-options.csv");
    writeText(source, "parent_ssa,child_ssa\n202600001,202600002\n");
    ssa::ports::ImportDerivationsRequest request{{source}};
    request.execution.sqliteBusyWait = std::chrono::milliseconds{1};
    ssa::infra::sqlite::SqliteDerivadasPort port(fixture.databasePath,
                                                 unavailableLegacyConverter());

    const auto result = port.importDerivations(request);

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Rejected);
    REQUIRE(result.message.find("invalid_import_execution_options") != std::string::npos);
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

TEST_CASE("derivadas import observes a stopped token before changing data") {
    const Fixture fixture;
    const auto source = fixture.path("canceled.csv");
    writeText(source, "parent_ssa,child_ssa\n202600001,202600002\n");
    ssa::infra::sqlite::SqliteDerivadasPort port(fixture.databasePath,
                                                 unavailableLegacyConverter());
    std::stop_source stopSource;
    stopSource.request_stop();

    const auto result = port.importDerivations(requestFor(source), stopSource.get_token());

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Canceled);
    REQUIRE_FALSE(fixture.syncTablesExist());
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

TEST_CASE("derivadas reader cancels a single large delimited line") {
    const Fixture fixture;
    const auto source = fixture.path("single-large-line.csv");
    std::string content = "parent_ssa,numero_ssa\n";
    content.append(8U * 1024U, 'x');
    content += ",202600002\n";
    writeText(source, content);
    std::stop_source stopSource;
    std::binary_semaphore parsingEntered{0};
    std::binary_semaphore resumeAfterParsing{0};
    const auto blockAtParsingCheckpoint = [&] {
        parsingEntered.release();
        std::stop_callback resumeOnStop(stopSource.get_token(),
                                        [&] { resumeAfterParsing.release(); });
        resumeAfterParsing.acquire();
    };
    auto operation = std::async(std::launch::async, [&] {
        return ssa::infra::importing::DerivadasImportTestAccess::readWithParsingCheckpoint(
            source, stopSource.get_token(), blockAtParsingCheckpoint);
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
    REQUIRE(result.status == ssa::infra::importing::DerivadasSourceStatus::Canceled);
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
                                                 {.busyEntered = busyEntered});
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
