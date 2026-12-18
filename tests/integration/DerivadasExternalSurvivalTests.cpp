// Catch2 test of the derivadas edges brought by "Importar derivadas" across the next rescan.
#include "SqliteSsaImportWriterTestAccess.h"
#include "domain/ColumnCatalog.h"
#include "infra/import/LegacySpreadsheetConverter.h"
#include "infra/import/SpreadsheetImportWorkflowPort.h"
#include "infra/sqlite/SqliteConnection.h"
#include "infra/sqlite/SqliteDerivadasPort.h"
#include "infra/sqlite/SqliteSsaImportWriter.h"
#include "qt/FilesystemPath.h"

#include <QTemporaryDir>

#include <catch2/catch_test_macros.hpp>
#include <miniz.h>

#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {

    // A one-sheet workbook with the parent_ssa/child_ssa header and one edge row.
    void writeDerivadasWorkbook(const std::filesystem::path& path, const std::string& parent,
                                const std::string& child) {
        const auto cell = [](const std::string& reference, const std::string& value) {
            return "<c r=\"" + reference + "\" t=\"inlineStr\"><is><t>" + value + "</t></is></c>";
        };
        const auto rows = "<row r=\"1\">" + cell("A1", "parent_ssa") + cell("B1", "child_ssa") +
                          "</row><row r=\"2\">" + cell("A2", parent) + cell("B2", child) + "</row>";
        const std::vector<std::pair<std::string, std::string>> entries{
            {"xl/workbook.xml", R"xml(<?xml version="1.0" encoding="UTF-8"?>
<workbook xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main"
xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships">
<sheets><sheet name="Sheet1" sheetId="1" r:id="rId1"/></sheets></workbook>)xml"},
            {"xl/_rels/workbook.xml.rels", R"xml(<?xml version="1.0" encoding="UTF-8"?>
<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">
<Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet" Target="worksheets/sheet1.xml"/>
</Relationships>)xml"},
            {"xl/worksheets/sheet1.xml", R"xml(<?xml version="1.0" encoding="UTF-8"?>
<worksheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main"><sheetData>)xml" +
                                             rows + "</sheetData></worksheet>"}};
        mz_zip_archive zip{};
        const auto utf8Path = ssa::qt::toUtf8(path);
        REQUIRE(mz_zip_writer_init_file(&zip, utf8Path.c_str(), 0) != 0);
        for (const auto& [name, content] : entries) {
            REQUIRE(mz_zip_writer_add_mem(&zip, name.c_str(), content.data(), content.size(),
                                          MZ_BEST_COMPRESSION) != 0);
        }
        REQUIRE(mz_zip_writer_finalize_archive(&zip) != 0);
        REQUIRE(mz_zip_writer_end(&zip) != 0);
    }

    // Active pairs of the derivation matrix as "parent>child", read as the P65 test does.
    std::vector<std::string> activeEdges(const std::filesystem::path& databasePath) {
        ssa::infra::sqlite::SqliteConnection connection(databasePath);
        ssa::infra::sqlite::SqliteStatement active(
            connection.handle(), "SELECT parent_ssa || '>' || child_ssa FROM ssa_derivada_matrix "
                                 "WHERE active = 1 ORDER BY 1");
        std::vector<std::string> edges;
        while (active.step()) {
            edges.push_back(active.columnText(0));
        }
        return edges;
    }

} // namespace

// The risk was CONFIRMED on 2026-12-17 15h5x (after the rescan only "202600003>202600004" was
// active); fixed the same day by keeping relation report edges additive (SqliteDerivadasSync).
TEST_CASE("derivadas imported from a file outside docs_entrada survive the next incremental "
          "rescan") {
    // Owner 2026-12-17 (P189 d): "antes, um teste confirma ou descarta o risco". Risk read in the
    // code: every sheet edge has the source name sheet_derivadas (DerivadasSourceReader.cpp), and
    // a sync that receives sheets deactivates that source and reactivates only the edges of its
    // own sheets (SqliteDerivadasSync.cpp, writeSources). The rescan re-reads docs_entrada only.
    const QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto input = root / "docs_entrada";
    const auto external = root / "external";
    const auto dbPath = root / "data" / "ssas.db";
    for (const auto& folder : {input, external, dbPath.parent_path()}) {
        std::filesystem::create_directories(folder);
    }
    const auto columns = ssa::domain::ColumnCatalog::schemaColumns();
    ssa::infra::importing::ResolvedSsaImportRows seed;
    for (const auto* number : {"202600001", "202600002", "202600003", "202600004"}) {
        seed.rows.push_back({{"numero_ssa", number}, {"descricao_ssa", "Seed"}});
    }
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(
        ssa::infra::sqlite::SqliteSsaImportWriterTestAccess::access(), dbPath, columns);
    REQUIRE(writer.write(seed, 1, 0, false).rowsWritten == 4);

    // "Importar derivadas": a sheet the user picks outside docs_entrada, with A -> B.
    const auto picked = external / "SSAs Derivadas e Relacionadas_01-06-2026.xlsx";
    writeDerivadasWorkbook(picked, "202600001", "202600002");
    ssa::infra::sqlite::SqliteDerivadasPort derivadasPort(
        dbPath, std::make_shared<ssa::infra::importing::LegacySpreadsheetConverter>(
                    std::filesystem::path{}, nullptr));
    const auto imported = derivadasPort.importDerivations({.files = {picked}});
    INFO(imported.message);
    INFO(imported.diagnostic);
    REQUIRE(imported.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(activeEdges(dbPath) == std::vector<std::string>{"202600001>202600002"});

    // "Atualizar dados": an incremental rescan reads the C -> D sheet kept in docs_entrada.
    writeDerivadasWorkbook(input / "SSAs Derivadas e Relacionadas_01-07-2026.xlsx", "202600003",
                           "202600004");
    ssa::infra::importing::SpreadsheetImportWorkflowPort importPort(input, dbPath, columns);
    const auto rescanned = importPort.rescan({ssa::ports::RescanMode::Incremental});
    INFO(rescanned.message);
    INFO(rescanned.diagnostic);
    REQUIRE(rescanned.ok());
    REQUIRE(activeEdges(dbPath) ==
            std::vector<std::string>{"202600001>202600002", "202600003>202600004"});
}

TEST_CASE("relations of the SSA reports and of the relation report stay together after a rescan") {
    // Owner 2026-12-17 (P189 d): "as relacoes extraidas de reports comuns x report de relacoes
    // ... devem ser complementares". A -> B comes from the derivada_de column of the SSA rows (the
    // common reports), C -> D from the relation report kept in docs_entrada; a rescan whose
    // relation report lacks A -> B must keep it.
    const QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto input = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    for (const auto& folder : {input, dbPath.parent_path()}) {
        std::filesystem::create_directories(folder);
    }
    const auto columns = ssa::domain::ColumnCatalog::schemaColumns();
    ssa::infra::importing::ResolvedSsaImportRows seed;
    seed.rows.push_back({{"numero_ssa", "202600001"}, {"descricao_ssa", "Seed"}});
    seed.rows.push_back(
        {{"numero_ssa", "202600002"}, {"descricao_ssa", "Seed"}, {"derivada_de", "202600001"}});
    seed.rows.push_back({{"numero_ssa", "202600003"}, {"descricao_ssa", "Seed"}});
    seed.rows.push_back({{"numero_ssa", "202600004"}, {"descricao_ssa", "Seed"}});
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(
        ssa::infra::sqlite::SqliteSsaImportWriterTestAccess::access(), dbPath, columns);
    REQUIRE(writer.write(seed, 1, 0, false).rowsWritten == 4);

    writeDerivadasWorkbook(input / "SSAs Derivadas e Relacionadas_01-07-2026.xlsx", "202600003",
                           "202600004");
    ssa::infra::importing::SpreadsheetImportWorkflowPort importPort(input, dbPath, columns);
    const auto first = importPort.rescan({ssa::ports::RescanMode::Incremental});
    INFO(first.message);
    INFO(first.diagnostic);
    REQUIRE(first.ok());
    REQUIRE(activeEdges(dbPath) ==
            std::vector<std::string>{"202600001>202600002", "202600003>202600004"});

    // The next run reads the same relation report again: nothing from either side is lost.
    const auto second = importPort.rescan({ssa::ports::RescanMode::Incremental});
    INFO(second.message);
    REQUIRE(second.ok());
    REQUIRE(activeEdges(dbPath) ==
            std::vector<std::string>{"202600001>202600002", "202600003>202600004"});
}
