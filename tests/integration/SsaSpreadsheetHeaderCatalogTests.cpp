// Catch2 tests of the SSA spreadsheet header catalog and mapper: sheets, originals, rows.
#include "domain/ColumnCatalog.h"
#include "infra/import/SamSpreadsheetAdapter.h"
#include "infra/import/SsaSpreadsheetHeaderCatalog.h"
#include "infra/import/SsaSpreadsheetMapper.h"
#include "ports/OperationError.h"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

TEST_CASE("a sheet with no SSA number column is not recognized instead of rejected as incomplete") {
    using namespace ssa::infra::importing;
    SpreadsheetTable table;
    table.sheetName = "UTR points";
    table.headerRow = {"UTR", "ITEM", "RTUNO", "DESCRICAO", "Origem", "STS", "Destino"};
    table.rows = {{"UTR506", "30SK3", "ULP-18", "MOTO VENT 1/2 REC ANEL COL ANORM"}};
    const auto batch = SsaSpreadsheetMapper::map(table);
    REQUIRE(batch.mappingStatus == SpreadsheetMappingStatus::HeaderNotRecognized);
    REQUIRE(batch.rows.empty());
}

TEST_CASE("A1 mapper guarantees a raw primary number before either diagnostic path", "[A1]") {
    using namespace ssa::infra::importing;
    SpreadsheetTable table;
    table.sheetName = "Primary number";
    SECTION("a related number alone is rejected before mapping rows") {
        table.headerRow = {"numero_ssa_relacionada_1", "descricao_ssa", "data_cadastro"};
        table.rows = {{"202690001", "Description", "2026-11-04"}};
        const auto batch = SsaSpreadsheetMapper::map(table);
        REQUIRE(batch.mappingStatus == SpreadsheetMappingStatus::RequiredColumnsMissing);
        REQUIRE(batch.rows.empty());
        REQUIRE(batch.invalidNumberWarnings.empty());
        REQUIRE(batch.skippedPayloadWarnings.empty());
    }
    SECTION("the first repeated number owns the primary slot") {
        table.headerRow = {"Numero SSA", "Numero SSA", "descricao_ssa", "data_cadastro"};
        table.rows = {{"bad-primary", "202690001", "Description", "2026-11-04"}};
        const auto batch = SsaSpreadsheetMapper::map(table);
        REQUIRE(batch.mappingStatus == SpreadsheetMappingStatus::Mapped);
        REQUIRE(batch.rows.empty());
        REQUIRE(batch.invalidNumberRows == 1);
        REQUIRE(batch.invalidNumberWarnings.size() == 1);
        REQUIRE(batch.invalidNumberWarnings.front().find("numero_ssa='bad-primary'") !=
                std::string::npos);
    }
    SECTION("short rows still create the missing raw number for both warnings") {
        table.headerRow = {"setor_executor", "descricao_ssa", "data_cadastro", "numero_ssa"};
        table.rows = {{"IEE3"}, {"IEE3", "Description"}};
        table.rawRows = {{{RawCell::Kind::String, "IEE3"}},
                         {{RawCell::Kind::String, "IEE3"}, {RawCell::Kind::String, "Description"}}};
        const auto batch = SsaSpreadsheetMapper::map(table);
        REQUIRE(batch.mappingStatus == SpreadsheetMappingStatus::Mapped);
        REQUIRE(batch.skippedRows == 2);
        REQUIRE(batch.invalidNumberRows == 1);
        REQUIRE(batch.skippedPayloadWarnings.size() == 1);
        REQUIRE(batch.invalidNumberWarnings.size() == 1);
        REQUIRE(batch.skippedPayloadWarnings.front().find("numero_ssa=''") != std::string::npos);
        REQUIRE(batch.invalidNumberWarnings.front().find("numero_ssa=''") != std::string::npos);
    }
}

TEST_CASE("Q10 mapper bounds large diagnostic values without changing originals", "[Q10]") {
    using namespace ssa::infra::importing;
    SpreadsheetTable table;
    table.sheetName = "Large";
    table.headerRow = {"numero_ssa", "descricao_ssa", "data_cadastro", "desde"};
    const std::string huge(1024 * 1024, 'x');
    table.rows = {{huge, "Invalid number", "2026-11-04", ""},
                  {"202690200", "Kept", "2026-11-04", huge}};
    const auto batch = SsaSpreadsheetMapper::map(table);
    REQUIRE(batch.invalidNumberRows == 1);
    REQUIRE(batch.invalidNumberWarnings.size() == 1);
    REQUIRE(batch.invalidNumberWarnings.front().size() < 2048);
    REQUIRE(batch.invalidNumberWarnings.front().find("[truncated]") != std::string::npos);
    REQUIRE(batch.rows.size() == 1);
    REQUIRE(batch.rows.front().at("valores_originais").find(huge) != std::string::npos);
    bool sawDateWarning = false;
    for (const auto& [key, warnings] : batch.invalidFieldWarnings) {
        if (key == "desde") {
            REQUIRE(warnings.size() == 1);
            REQUIRE(warnings.front().size() < 2048);
            REQUIRE(warnings.front().find("[truncated]") != std::string::npos);
            sawDateWarning = true;
        }
    }
    REQUIRE(sawDateWarning);
}

TEST_CASE("P13 mapper keeps literal text and records invalid typed originals") {
    using namespace ssa::infra::importing;
    for (const auto* text : {"-", "NA", "N/A", "n/a", "NULL", "None", "nan", "inf", "<NA>", "#NA",
                             "-NaN", "1.#IND", "#N/A N/A"}) {
        INFO(text);
        SpreadsheetTable table;
        table.sheetName = "P13";
        table.headerRow = {"numero_ssa",      "justificativa",      "data_cadastro",
                           "semana_cadastro", "num_reprogramacoes", "descricao_ssa"};
        table.rows = {{"202600001", text, "N/A", "nan", "nan", " n/a "}};
        const auto batch = SsaSpreadsheetMapper::map(table);
        REQUIRE(batch.rows.size() == 1);
        const auto& row = batch.rows.front();
        REQUIRE(row.at("justificativa") == text);
        REQUIRE(row.at("descricao_ssa") == "n/a");
        REQUIRE_FALSE(row.contains("data_cadastro"));
        REQUIRE_FALSE(row.contains("semana_cadastro"));
        REQUIRE_FALSE(row.contains("num_reprogramacoes"));
        REQUIRE(
            row.at("valores_originais") ==
            R"({"data_cadastro":"N/A","descricao_ssa":" n/a ","num_reprogramacoes":"nan","semana_cadastro":"nan"})");
        REQUIRE(batch.missingDateWarnings.size() == 1);
        for (const auto& [key, warnings] : batch.invalidFieldWarnings) {
            if (key == "semana_cadastro" || key == "num_reprogramacoes") {
                REQUIRE(warnings.size() == 1);
                REQUIRE(warnings.front().find(key + "='nan'") != std::string::npos);
            }
        }
    }
}

TEST_CASE("P13 mapper event payload keeps TextParser null-like literals") {
    using namespace ssa::infra::importing;
    for (const auto* text : {"nan", "None", "<NA>", "NULL", "N/A", "NA", "#NA", "-NaN", "1.#IND"}) {
        INFO(text);
        SpreadsheetTable table;
        table.headerRow = {"numero_ssa", "descricao_ssa", "num_reprogramacoes", "justificativa",
                           "data_cadastro"};
        table.rows = {{"202600001", "Parent", "Re #1", "", ""}, {"", "", "Re #2", text, ""}};
        ssa::domain::SsaEventCapture events;
        static_cast<void>(SsaSpreadsheetMapper::map(table, {}, {}, {}, &events));
        const auto records = events.finish({});
        REQUIRE(records.size() == 2);
        REQUIRE(records[1].payloadJson ==
                std::string{R"({"justificativa":")"} + text + R"(","num_reprogramacoes":"Re #2"})");
    }
}

TEST_CASE("SSA spreadsheet mapper stores time window bounds as ISO timestamps") {
    // Python stores desde/ate as "YYYY-MM-DD HH:MM:SS"; raw dd/mm/yyyy text mixed both
    // formats in one column and made equal instants conflict.
    ssa::infra::importing::SpreadsheetTable table;
    table.sourcePath = "SSAs Pendentes com Execucao Parcial_20-10-2026_1127AM.xlsx";
    table.rows = {{"Numero SSA", "Descricao", "Data Cadastro", "Tempo Disponivel", "Desde", "Ate",
                   "Tempo Excedido", "Desde", "Ate", "Tempo Total", "Desde", "Ate"},
                  {"202600001", "Window", "2026-07-14", "1d", "06/02/2026 14:55:07",
                   "07/02/2026 08:00:00", "2d", "2026-02-08T09:10:11", "sem data", "3d",
                   "09/02/2026 10:00:00", "2026-02-10"}};

    const auto batch = ssa::infra::importing::SsaSpreadsheetMapper::map(table);

    REQUIRE(batch.mappingStatus == ssa::infra::importing::SpreadsheetMappingStatus::Mapped);
    REQUIRE(batch.rows.size() == 1);
    const auto& row = batch.rows.front();
    REQUIRE(row.at("desde") == "2026-02-06 14:55:07");
    REQUIRE(row.at("ate") == "2026-02-07 08:00:00");
    REQUIRE(row.at("desde_1") == "2026-02-08 09:10:11");
    REQUIRE_FALSE(row.contains("ate_1"));
    REQUIRE(row.at("desde_2") == "2026-02-09 10:00:00");
    REQUIRE(row.at("ate_2") == "2026-02-10 00:00:00");
    for (const auto* key : {"desde", "desde_1", "desde_2", "ate", "ate_1", "ate_2"}) {
        INFO(key);
        REQUIRE(ssa::domain::ColumnCatalog::find(key)->type ==
                ssa::domain::ColumnType::DateTimeText);
    }
}

TEST_CASE("SSA spreadsheet mapper resolves repeated semantic header families by position") {
    ssa::infra::importing::SpreadsheetTable table;
    table.sourcePath = "families.xlsx";
    table.rows = {
        {"Numero SSA",
         "Numero SSA",
         "Numero SSA",
         "Numero SSA",
         "Descricao",
         "Data Cadastro",
         "SN",
         "SN",
         "SN",
         "Setor Emissor",
         "Setor Emissor",
         "Setor Emissor",
         "Situacao",
         "Situacao",
         "Situacao",
         "Desde",
         "Desde",
         "Desde",
         "Ate",
         "Ate",
         "Ate"},
        {"202600001",  "202600002",  "202600003", "202600004",  "Familias",   "2026-07-14",
         "RET",        "INS",        "EXT",       "EM0",        "EM1",        "EM2",
         "APV",        "STE",        "SCA",       "2026-07-10", "2026-07-11", "2026-07-12",
         "2026-07-20", "2026-07-21", "2026-07-22"},
    };

    const auto batch = ssa::infra::importing::SsaSpreadsheetMapper::map(table);

    REQUIRE(batch.mappingStatus == ssa::infra::importing::SpreadsheetMappingStatus::Mapped);
    REQUIRE(batch.rows.size() == 1);
    const auto& imported = batch.rows.front();
    REQUIRE(imported.at("numero_ssa") == "202600001");
    REQUIRE(imported.at("numero_ssa_relacionada_1") == "202600002");
    REQUIRE(imported.at("numero_ssa_relacionada_2") == "202600003");
    REQUIRE(imported.at("numero_ssa_relacionada_3") == "202600004");
    REQUIRE(imported.at("sn_retirado") == "RET");
    REQUIRE(imported.at("sn_instalado") == "INS");
    REQUIRE(imported.at("sn_extra") == "EXT");
    REQUIRE(imported.at("setor_emissor") == "EM0");
    REQUIRE(imported.at("setor_emissor_relacionado_1") == "EM1");
    REQUIRE(imported.at("setor_emissor_relacionado_2") == "EM2");
    REQUIRE(imported.at("situacao") == "APV");
    REQUIRE(imported.at("situacao_relacionada_1") == "STE");
    REQUIRE(imported.at("situacao_relacionada_2") == "SCA");
    // Date columns: distinct valid dates prove the position, stored as date and time.
    REQUIRE(imported.at("desde") == "2026-07-10 00:00:00");
    REQUIRE(imported.at("desde_1") == "2026-07-11 00:00:00");
    REQUIRE(imported.at("desde_2") == "2026-07-12 00:00:00");
    REQUIRE(imported.at("ate") == "2026-07-20 00:00:00");
    REQUIRE(imported.at("ate_1") == "2026-07-21 00:00:00");
    REQUIRE(imported.at("ate_2") == "2026-07-22 00:00:00");
}

TEST_CASE("SSA spreadsheet mapper preserves a malformed related number for validation") {
    ssa::infra::importing::SpreadsheetTable table;
    table.sourcePath = "malformed-related-number.xlsx";
    table.rows = {{"Numero SSA", "Numero SSA", "Descricao", "Data Cadastro"},
                  {"202600001", "INVALID-REF", "Malformed relation", "2026-07-14"}};

    const auto batch = ssa::infra::importing::SsaSpreadsheetMapper::map(table);

    REQUIRE(batch.mappingStatus == ssa::infra::importing::SpreadsheetMappingStatus::Mapped);
    REQUIRE(batch.rows.size() == 1);
    REQUIRE(batch.rows.front().at("numero_ssa_relacionada_1") == "INVALID-REF");
}

TEST_CASE("SSA spreadsheet mapper identifies a derivation relation report as auxiliary") {
    ssa::infra::importing::SpreadsheetTable table;
    table.sourcePath = "SSAs Derivadas e Relacionadas.xlsx";
    table.rows = {
        {"Numero da SSA", "Localizacao", "Situacao", "Numero da SSA", "Situacao", "Relacao",
         "Numero da SSA", "Situacao"},
        {"202300227", "T075Q002", "STE", "202300204", "STE", "Derivada da", "202223156", "STE"},
    };

    const auto batch = ssa::infra::importing::SsaSpreadsheetMapper::map(table);

    REQUIRE(batch.mappingStatus ==
            ssa::infra::importing::SpreadsheetMappingStatus::HeaderNotRecognized);
    REQUIRE(batch.rows.empty());
}

TEST_CASE("SSA spreadsheet mapper omits a reschedule row label") {
    ssa::infra::importing::SpreadsheetTable table;
    table.sourcePath = "SSAsRescheduled.xlsx";
    table.rows = {{"Numero SSA", "Descricao", "Data Cadastro", "Reprogramacoes"},
                  {"202600001", "Rescheduled", "2026-07-14", "Reschedule #2"},
                  {"202600002", "Reprogramada", "2026-07-14", "Reprograma\u00e7\u00e3o #1"},
                  {"202600003", "Count", "2026-07-14", "4"}};

    const auto batch = ssa::infra::importing::SsaSpreadsheetMapper::map(table);

    REQUIRE(batch.mappingStatus == ssa::infra::importing::SpreadsheetMappingStatus::Mapped);
    REQUIRE(batch.rows.size() == 3);
    REQUIRE_FALSE(batch.rows[0].contains("num_reprogramacoes"));
    REQUIRE_FALSE(batch.rows[1].contains("num_reprogramacoes"));
    REQUIRE(batch.rows[2].at("num_reprogramacoes") == "4");
}

TEST_CASE("SSA spreadsheet mapper counts continuation rows as skipped and blank rows not") {
    ssa::infra::importing::SpreadsheetTable table;
    table.sourcePath = "SSAsRescheduled.xlsx";
    table.rows = {{"Numero SSA", "Descricao", "Data Cadastro", "Reprogramacoes"},
                  {"202600001", "Rescheduled", "2026-07-14", "Reprogramacao #1"},
                  {"", "", "2026-07-21", "Reprogramacao #2"},
                  {"", "", "", "Reprogramacao #3"},
                  {"", "", "", ""}};

    const auto batch = ssa::infra::importing::SsaSpreadsheetMapper::map(table);

    // The label alone maps to no value (it is not a count), yet the row is not blank.
    REQUIRE(batch.rows.size() == 1);
    REQUIRE(batch.invalidRows == 0);
    REQUIRE(batch.skippedRows == 2);
}

TEST_CASE("SSA spreadsheet mapper keeps numbered incomplete legacy summary rows") {
    ssa::infra::importing::SpreadsheetTable table;
    table.sourcePath = "Todas as SSAs - 14-07-2022.xlsx";
    table.rows = {
        {"Numero da SSA", "Situacao", "Descricao da SSA", "Emitida Em", "Semana de Cadastro"},
        {"202213482", "SCC", "", "", "202223"}};

    const auto batch = ssa::infra::importing::SsaSpreadsheetMapper::map(table);

    REQUIRE(batch.mappingStatus == ssa::infra::importing::SpreadsheetMappingStatus::Mapped);
    REQUIRE(batch.rows.size() == 1);
    REQUIRE(batch.invalidRows == 0);
    REQUIRE(batch.invalidDescriptionRows == 1);
    REQUIRE(batch.invalidDateRows == 1);
    REQUIRE(batch.skippedRows == 0);
}

// Owner 2026-12-17 (P184 "b"): SCC, ASE and ADI without data_cadastro are counted apart.
TEST_CASE("SSA spreadsheet mapper counts apart the undated SSAs in SCC, ASE or ADI") {
    ssa::infra::importing::SpreadsheetTable table;
    table.sourcePath = "Consulta SSA.xlsx";
    table.rows = {{"Numero da SSA", "Situacao", "Descricao da SSA", "Emitida Em"},
                  {"202600001", "SCC", "Cancelada", ""},
                  {"202600002", " ase ", "Aguardando setor", ""},
                  {"202600003", "ADI", "Aguardando divisao", ""},
                  {"202600004", "SPG", "Sem data por erro", ""},
                  {"202600005", "ASE", "Com data", "2026-07-14"}};

    const auto batch = ssa::infra::importing::SsaSpreadsheetMapper::map(table);

    REQUIRE(batch.rows.size() == 5);
    REQUIRE(batch.invalidDateRows == 4);
    // Trimmed and without case, as the stage counts read situacao.
    REQUIRE(batch.expectedNoDateRows == 3);
}

// cubic review of PR #22: only a blank date is the expected absence; a malformed date in SCC,
// ASE or ADI ("N/A", emptied by the normalization) stays a warning of the file.
TEST_CASE("SSA spreadsheet mapper keeps a malformed date of SCC, ASE or ADI as a warning") {
    ssa::infra::importing::SpreadsheetTable table;
    table.sourcePath = "Consulta SSA.xlsx";
    table.rows = {{"Numero da SSA", "Situacao", "Descricao da SSA", "Emitida Em"},
                  {"202600011", "SCC", "Cancelada", "N/A"},
                  {"202600012", "ADI", "Aguardando divisao", ""}};

    const auto batch = ssa::infra::importing::SsaSpreadsheetMapper::map(table);

    REQUIRE(batch.rows.size() == 2);
    REQUIRE(batch.invalidDateRows == 2);
    REQUIRE(batch.expectedNoDateRows == 1);
}

TEST_CASE("SSA spreadsheet mapper rejects duplicate non-positional header aliases") {
    ssa::infra::importing::SpreadsheetTable table;
    table.rows = {
        {"Numero SSA", "Nº SSA", "Descricao", "Descricao da SSA", "Data Cadastro"},
        {"", "202600010", "", "Valor complementar", "2026-07-14"},
    };

    const auto batch = ssa::infra::importing::SsaSpreadsheetMapper::map(table);

    REQUIRE(batch.mappingStatus ==
            ssa::infra::importing::SpreadsheetMappingStatus::AmbiguousHeaders);
    REQUIRE(batch.rows.empty());
}

TEST_CASE("SSA spreadsheet mapper coerces counts and backfills only a present primary column") {
    using namespace ssa::infra::importing;
    for (const auto& [primary, expected] :
         std::vector<std::pair<std::string, std::string>>{{"Reprogramacao #2", "7"},
                                                          {"0", "0"},
                                                          {"3.0", "3"},
                                                          {"-2", "-2"},
                                                          {"", "7"},
                                                          {"NaN", "7"}}) {
        INFO(primary);
        SpreadsheetTable table;
        table.headerRow = {"Numero SSA", "Descricao", "Data Cadastro", "num_reprogramacoes",
                           "total_de_reprogramacoes"};
        table.rows = {{"202600001", "Counts", "2026-07-14", primary, "7"}};
        const auto batch = SsaSpreadsheetMapper::map(table);
        REQUIRE(batch.rows.size() == 1);
        REQUIRE(batch.rows.front().at("num_reprogramacoes") == expected);
        REQUIRE(batch.rows.front().at("total_de_reprogramacoes") == "7");
    }
    SpreadsheetTable table;
    table.headerRow = {"Numero SSA", "Descricao", "Data Cadastro", "total_de_reprogramacoes"};
    table.rows = {{"202600001", "Counts", "2026-07-14", "7"}};
    const auto absent = SsaSpreadsheetMapper::map(table);
    REQUIRE(absent.rows.size() == 1);
    REQUIRE_FALSE(absent.rows.front().contains("num_reprogramacoes"));
    REQUIRE(absent.rows.front().at("total_de_reprogramacoes") == "7");

    // A short row omits the primary cell, but the header still contains the column.
    table.headerRow.push_back("num_reprogramacoes");
    const auto empty = SsaSpreadsheetMapper::map(table);
    REQUIRE(empty.rows.size() == 1);
    REQUIRE(empty.rows.front().at("num_reprogramacoes") == "7");
    table.rows.front()[3] = "0";
    const auto zero = SsaSpreadsheetMapper::map(table);
    REQUIRE(zero.rows.size() == 1);
    REQUIRE(zero.rows.front().at("num_reprogramacoes") == "0");
}

TEST_CASE("P88 SSA spreadsheet mapper stores an invalid integer count empty and keeps the file") {
    using namespace ssa::infra::importing;
    for (const auto* key : {"num_reprogramacoes", "total_de_reprogramacoes", "numero_desvios"}) {
        for (const auto* text : {"2.5", "9223372036854775808"}) {
            INFO(key);
            INFO(text);
            SpreadsheetTable table;
            table.headerRow = {"Numero SSA",
                               "Descricao",
                               "Data Cadastro",
                               "num_reprogramacoes",
                               "total_de_reprogramacoes",
                               "numero_desvios"};
            table.rows = {{"202600001", "Valid", "2026-07-14", "3", "7", "0"},
                          {"202600002", "Invalid", "2026-07-14", "3", "7", "0"}};
            const auto column = key == std::string_view{"num_reprogramacoes"}        ? 3
                                : key == std::string_view{"total_de_reprogramacoes"} ? 4
                                                                                     : 5;
            table.rows.back()[column] = text;

            const auto batch = SsaSpreadsheetMapper::map(table);

            REQUIRE(batch.rows.size() == 2);
            REQUIRE(batch.rows.front().at(key) == table.rows.front()[column]);
            // Not backfilled from the total: an invalid count is not an empty one.
            REQUIRE_FALSE(batch.rows.back().contains(key));
            REQUIRE(batch.invalidCountWarnings.size() == 1);
            REQUIRE(batch.invalidCountWarnings.front().ends_with(std::string{" "} + key + "='" +
                                                                 text + "'"));
        }
    }
}

// P103: the row fingerprint identifies the row content under its header, whatever the file.
TEST_CASE("P103 row fingerprint depends only on the header and the cells", "[P103]") {
    using namespace ssa::infra::importing;
    const auto fingerprints = [](const std::vector<std::string>& header,
                                 const std::vector<std::vector<std::string>>& rows,
                                 const std::string& sha, const std::string& timestamp) {
        SpreadsheetTable table;
        table.sheetName = "Sheet1";
        table.headerRow = header;
        table.rows = rows;
        SsaSpreadsheetMapper::FileMetadata metadata;
        metadata.sourceFilename = sha + ".xlsx";
        metadata.sourceTimestamp = timestamp;
        metadata.contentSha256 = sha;
        ssa::domain::SsaSourceValueSet values;
        static_cast<void>(SsaSpreadsheetMapper::map(table, metadata, {}, {}, nullptr, &values));
        std::vector<std::pair<std::string, std::string>> result;
        for (const auto& [at, row] : values.rows()) {
            result.emplace_back(row.numeroSsa, row.fingerprint);
        }
        return result;
    };
    const std::vector<std::string> header{"numero_ssa", "descricao_ssa", "data_cadastro", "Obs"};
    const std::vector<std::vector<std::string>> rows{{"202600001", "A", "2026-07-14", "x"},
                                                     {"202600002", "B", "2026-07-14", ""},
                                                     {"invalid", "C", "2026-07-14", ""}};
    const auto day1 = fingerprints(header, rows, "aa", "2026-07-14 08:00:00");
    REQUIRE(day1.size() == 2); // the invalid number is not an accepted row
    REQUIRE(day1[0].first == "202600001");
    REQUIRE(day1[0].second.size() == 40); // Blake2b-160 in hex
    REQUIRE(day1[0].second != day1[1].second);
    REQUIRE(fingerprints(header, rows, "bb", "2026-07-15 08:00:00") == day1);

    auto changed = rows;
    changed[1][3] = " ";
    const auto day2 = fingerprints(header, changed, "cc", "2026-07-16 08:00:00");
    REQUIRE(day2[0] == day1[0]);
    REQUIRE(day2[1].second != day1[1].second);

    auto renamed = header;
    renamed[3] = "Observacao";
    const auto otherHeader = fingerprints(renamed, rows, "dd", "2026-07-17 08:00:00");
    REQUIRE(otherHeader[0].second != day1[0].second);
}

TEST_CASE("P129 SAM refresh rows use the app situation catalog: ALE, ASL and SCC pass, AIP fails") {
    // The real database has ALE 9, ASL 297 and SCC 1.156 SSAs and no AIP or ASI (2026-11-30).
    const std::vector<std::string> header{"ssa_number",      "localization",      "description",
                                          "issue_datetime",  "emission_datetime", "emitter_sector",
                                          "executor_sector", "year_week",         "situation_desc",
                                          "process_status",  "detail_present"};
    const auto samRow = [](const std::string& number, const std::string& situation) {
        return std::vector<std::string>{number,
                                        "LOC",
                                        "Descricao",
                                        "2026-07-15T08:00:00Z",
                                        "2026-07-15T09:00:00Z",
                                        "IEE2",
                                        "IEE3",
                                        "202629",
                                        situation,
                                        "",
                                        "true"};
    };
    const auto adapt = [&](std::vector<std::vector<std::string>> rows) {
        ssa::infra::importing::SpreadsheetTable sheet;
        sheet.rows.push_back(header);
        const auto count = rows.size();
        for (auto& row : rows) {
            sheet.rows.push_back(std::move(row));
        }
        ssa::ports::SamArtifact artifact;
        artifact.executorSector = "IEE3";
        artifact.manifestRows = count;
        artifact.detailRows = count;
        return ssa::infra::importing::SamSpreadsheetAdapter::adapt({sheet}, artifact);
    };

    const auto accepted = adapt({samRow("202600001", "ALE - AGUARDANDO LIBERACAO DO EQUIPAMENTO"),
                                 samRow("202600002", "AGUARDANDO SERVICOS DE LABORATORIO"),
                                 samRow("202600003", "SCC")});
    REQUIRE(accepted.ok());
    REQUIRE(accepted.table.rows.size() == 4);
    CHECK(accepted.table.rows[1][7] == "ALE");
    CHECK(accepted.table.rows[2][7] == "ASL");
    CHECK(accepted.table.rows[3][7] == "SCC");

    const auto refused = adapt({samRow("202600004", "AIP - AGUARDANDO LIBERACAO DE PECAS")});
    CHECK(refused.rejectionReason == "sam_row_contract_invalid");
}

namespace {

    // One SAM row through the adapter: its situation code, or the rejection reason.
    std::string adaptedSamSituation(const std::string& situation,
                                    const std::string& artifactSector = "IEE3") {
        ssa::infra::importing::SpreadsheetTable sheet;
        sheet.rows.push_back({"ssa_number", "localization", "description", "issue_datetime",
                              "emission_datetime", "emitter_sector", "executor_sector", "year_week",
                              "situation_desc", "process_status", "detail_present"});
        sheet.rows.push_back({"202600001", "LOC", "Descricao", "2026-07-15T08:00:00Z",
                              "2026-07-15T09:00:00Z", "IEE2", "IEE3", "202629", situation, "",
                              "true"});
        ssa::ports::SamArtifact artifact;
        artifact.executorSector = artifactSector;
        artifact.manifestRows = 1;
        artifact.detailRows = 1;
        const auto result = ssa::infra::importing::SamSpreadsheetAdapter::adapt({sheet}, artifact);
        return result.ok() ? result.table.rows.at(1).at(7) : result.rejectionReason;
    }

} // namespace

// Owner 2026-12-04: the emission date of a SAM refresh row is plant local time and is kept as
// written, whatever the zone suffix and the zone of the machine: 22:30 never becomes the next day.
TEST_CASE("SAM refresh rows keep the emission date and time as SAM writes them") {
    const auto adaptedDate = [](const std::string& emission) {
        ssa::infra::importing::SpreadsheetTable sheet;
        sheet.rows.push_back({"ssa_number", "localization", "description", "issue_datetime",
                              "emission_datetime", "emitter_sector", "executor_sector", "year_week",
                              "situation_desc", "process_status", "detail_present"});
        sheet.rows.push_back({"202600001", "LOC", "Descricao", "", emission, "IEE2", "IEE3",
                              "202629", "SCC", "", "true"});
        ssa::ports::SamArtifact artifact;
        artifact.executorSector = "IEE3";
        artifact.manifestRows = 1;
        artifact.detailRows = 1;
        const auto result = ssa::infra::importing::SamSpreadsheetAdapter::adapt({sheet}, artifact);
        REQUIRE(result.ok());
        return result.table.rows.at(1).at(3);
    };
    CHECK(adaptedDate("2026-07-15T22:30:00-03:00") == "2026-07-15 22:30:00");
    CHECK(adaptedDate("2026-07-15T22:30:00Z") == "2026-07-15 22:30:00");
    CHECK(adaptedDate("2026-07-15T22:30:00") == "2026-07-15 22:30:00");
}

TEST_CASE("SAM refresh rows read the situation code before \" - \" whatever the spaces") {
    CHECK(adaptedSamSituation("ALE  - AGUARDANDO LIBERACAO DO EQUIPAMENTO") == "ALE");
    CHECK(adaptedSamSituation("ALE\t- AGUARDANDO LIBERACAO DO EQUIPAMENTO") == "ALE");
}

TEST_CASE("SAM refresh rows match accented situation descriptions to the catalog") {
    // UTF-8 "Servico Terminado" with c-cedilla, and "SERVICO EM EXECUCAO" with C-cedilla and
    // A-tilde, written without the code.
    CHECK(adaptedSamSituation("Servi\xC3\xA7o Terminado") == "STE");
    CHECK(adaptedSamSituation("SERVI\xC3\x87O EM EXECU\xC3\x87\xC3\x83O") == "SEE");
    CHECK(adaptedSamSituation("AGUARDANDO LIBERA\xC3\x87\xC3\x83O DO EQUIPAMENTO") == "ALE");
}

TEST_CASE("SAM refresh rows compare the executor sector without case") {
    CHECK(adaptedSamSituation("ALE", "iee3") == "ALE");
    CHECK(adaptedSamSituation("ALE", "IEE4") == "sam_row_contract_invalid");
}
