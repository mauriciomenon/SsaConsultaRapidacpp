// Catch2 tests of SSA event records: capture grouping, payload boundaries, JSON, structure.
#include "domain/SsaEventRecords.h"

#include "domain/JsonString.h"

#include <catch2/catch_test_macros.hpp>

#include <stdexcept>
#include <string>
#include <vector>

namespace {

    using ssa::domain::SsaEventCapture;
    using ssa::domain::SsaEventRecord;
    using Texts = SsaEventCapture::Texts;

    constexpr const char* kType = "num_reprogramacoes";

    std::vector<SsaEventRecord> capture(const std::vector<std::pair<long long, Texts>>& rows,
                                        const std::string& sheet = " Sheet ") {
        SsaEventCapture events;
        for (const auto& [row, texts] : rows) {
            events.addRow(sheet, row, texts);
        }
        return events.finish({"file.xlsx", "2026-07-16T08:49:00", "2026-07-16 08:49:00"});
    }

} // namespace

TEST_CASE("event capture groups children under the parent and numbers them per group") {
    const auto records = capture({
        {3, {{"descricao_ssa", "before any SSA"}, {kType, "orphan #2"}}},
        {4, {{"numero_ssa", "202100006.0"}, {kType, "Reprogramacao #1"}, {"semana", "202212"}}},
        {5, {{kType, "Reprogramacao #2"}, {"data", "2022-03-21 00:00:00"}, {"blank", "nan"}}},
        {6, {{"numero_ssa", "202207778"}, {kType, "Reprogramacao final"}}},
        {7, {{kType, "Reprogramacao final"}}},
        {8, {{"numero_ssa", "202300001"}, {kType, "2"}}},
        {9, {{kType, "3"}}},
        {10, {{"descricao_ssa", "no number"}, {kType, "Reprogramacao #1"}}},
        {11, {{kType, "Reprogramacao #2"}}},
    });

    // Groups without "#1" on the parent need a textual parent and child; the last group has
    // no SSA number. The payload keys are the child columns of the whole file.
    REQUIRE(records.size() == 4);
    REQUIRE(records[0].numeroSsa == "202100006");
    REQUIRE(records[0].recordOrder == 1);
    REQUIRE(records[0].sourceRow == 4);
    REQUIRE(records[0].sourceSheet == "Sheet");
    REQUIRE(records[0].payloadJson ==
            R"({"blank":null,"data":null,"num_reprogramacoes":"Reprogramacao #1"})");
    REQUIRE(records[1].recordOrder == 2);
    REQUIRE(
        records[1].payloadJson ==
        R"({"blank":"nan","data":"2022-03-21 00:00:00","num_reprogramacoes":"Reprogramacao #2"})");
    REQUIRE(records[2].numeroSsa == "202207778");
    REQUIRE(records[2].recordOrder == 1);
    REQUIRE(records[3].recordOrder == 2);
    REQUIRE(records[3].recordLabel == "Reprogramacao final");
    REQUIRE(records[3].arquivoOrigem == "file.xlsx");
    REQUIRE(records[3].dataPlanilha == "2026-07-16T08:49:00");
}

TEST_CASE("P13 event capture preserves literal payload and description boundaries") {
    for (const auto* text : {"nan", "None", "<NA>", "NULL", "N/A", "NA", "-", "#NA", "-NaN"}) {
        INFO(text);
        const auto records = capture({
            {2, {{"numero_ssa", "202600001"}, {kType, "Re #1"}}},
            {3, {{kType, "Re #2"}, {"payload", text}, {"empty", " \t "}}},
            {4, {{"descricao_ssa", text}}},
            {5, {{kType, "Re #3"}}},
        });
        REQUIRE(records.size() == 2);
        REQUIRE(records[1].payloadJson ==
                std::string{R"({"num_reprogramacoes":"Re #2","payload":")"} + text + "\"}");
    }
}

TEST_CASE("event capture rejects a non-integral SSA number as pandas Int64 does") {
    SsaEventCapture events;
    REQUIRE_THROWS_AS(events.addRow("A", 2, {{"numero_ssa", "202100006.5"}}),
                      std::invalid_argument);
}

TEST_CASE("event payload JSON escapes like Python ensure_ascii") {
    const std::string text = "a\xc3\xa7/\"\\\n\t\x01\x7f\xf0\x9f\x98\x80";
    REQUIRE(ssa::domain::pythonJsonObject({{"b", std::nullopt}, {"a", text}}) ==
            R"({"a":"a\u00e7/\"\\\n\t\u0001\u007f\ud83d\ude00","b":null})");
}

TEST_CASE("JSON string without ensure_ascii copies UTF-8 and 0x7f like Python") {
    // json.dumps(text, ensure_ascii=False), as the derivation edges and valores_originais use it.
    std::string json;
    ssa::domain::appendJsonString(json, "a\xc3\xa7/\"\\\n\t\x01\x7f\xf0\x9f\x98\x80", false);
    REQUIRE(json == "\"a\xc3\xa7/\\\"\\\\\\n\\t\\u0001\x7f\xf0\x9f\x98\x80\"");
}

TEST_CASE("P7 structural events require matching sequences and reject ambiguous tails") {
    const auto records = capture({
        {2, {{"numero_ssa", "202600001"}, {"justificativa", "Stage #1"}}},
        {3, {{"justificativa", "stage #2"}, {"situacao", "APV"}}},
        {4, {{"justificativa", "Other #3"}}},
        {5, {{"justificativa", "STAGE #4"}}},
    });
    REQUIRE(records.size() == 3);
    REQUIRE(records[0].recordType == "justificativa");
    REQUIRE(records[0].payloadJson == R"({"justificativa":"Stage #1","situacao":null})");
    REQUIRE(records[2].recordOrder == 3);
    REQUIRE(records[2].sourceRow == 5);
    REQUIRE_THROWS_AS(capture({
                          {2, {{"numero_ssa", "202600001"}, {"justificativa", "Stage #1"}}},
                          {3, {{"justificativa", "Stage #2"}}},
                          {4, {{"justificativa", "Stage final"}}},
                      }),
                      std::invalid_argument);
    REQUIRE_THROWS_AS(capture({
                          {2,
                           {{"numero_ssa", "202600001"},
                            {"justificativa", "Stage #1"},
                            {"situacao", "State #1"}}},
                          {3, {{"justificativa", "Stage #2"}, {"situacao", "State #2"}}},
                      }),
                      std::invalid_argument);
}
