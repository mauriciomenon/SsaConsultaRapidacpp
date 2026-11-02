#include "domain/SsaEventRecords.h"

#include <catch2/catch_test_macros.hpp>

#include <stdexcept>
#include <string>
#include <vector>

namespace {

    using ssa::domain::SsaEventCapture;
    using ssa::domain::SsaEventRecord;
    using ssa::domain::SsaEventRecordSet;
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

    SsaEventRecord record(std::string number, std::string payload, std::string snapshot,
                          std::string file, const long long order = 1) {
        return {.numeroSsa = std::move(number),
                .recordType = kType,
                .recordOrder = order,
                .recordLabel = "R #1",
                .payloadJson = std::move(payload),
                .arquivoOrigem = std::move(file),
                .dataPlanilha = std::move(snapshot),
                .dataArquivoOrigem = "",
                .sourceSheet = "S",
                .sourceRow = 2};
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

TEST_CASE("event capture keeps only the marker key without child events") {
    const auto records = capture({
        {2, {{"numero_ssa", "202100006"}, {kType, "Reprogramacao #1"}, {"semana", "202212"}}},
        {3, {{"numero_ssa", "202100007"}, {kType, "A #1"}}},     // one-character stem
        {4, {{"numero_ssa", "202100008"}, {kType, "Desvio#1"}}}, // no space before '#'
        {5, {{"numero_ssa", "202100009"}, {kType, "Desvio # 11"}}},
    });

    REQUIRE(records.size() == 1);
    REQUIRE(records[0].payloadJson == R"({"num_reprogramacoes":"Reprogramacao #1"})");
}

TEST_CASE("event capture restarts groups on a new sheet") {
    SsaEventCapture events;
    events.addRow("A", 2, {{"numero_ssa", "202100006"}, {kType, "Re #1"}});
    events.addRow("B", 2, {{kType, "Re #2"}});
    const auto records = events.finish({"f.xlsx", "", ""});

    REQUIRE(records.size() == 1);
    REQUIRE(records[0].sourceSheet == "A");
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

TEST_CASE("event record set keeps the best rank per key in key order") {
    SsaEventRecordSet events;
    events.add(record("202100010", "{}", "2026-07-15T08:00:00", "a.xlsx", 10));
    events.add(record("202100010", "{}", "2026-07-15T08:00:00", "a.xlsx", 9));
    events.add(record("202100010", "{}", "2026-07-16T08:00:00", "z.xlsx", 10)); // newer wins
    events.add(record("202100010", "{}", "2026-07-15T08:00:00", "0.xlsx", 9));  // smaller file
    events.add(record("202100010", "{}", "2026-07-14T08:00:00", "0.xlsx", 10)); // older loses

    REQUIRE(events.error().empty());
    std::vector<std::pair<long long, std::string>> stored;
    for (const auto& event : events.records()) {
        stored.emplace_back(event.recordOrder, event.arquivoOrigem);
    }
    REQUIRE(stored ==
            std::vector<std::pair<long long, std::string>>{{9, "0.xlsx"}, {10, "z.xlsx"}});
}

TEST_CASE("event record set rejects the round on an invalid number or snapshot") {
    SsaEventRecordSet badNumber;
    badNumber.add(record("123", "{}", "2026-07-15T08:00:00", "a.xlsx"));
    REQUIRE_FALSE(badNumber.error().empty());
    REQUIRE(badNumber.records().empty());

    SsaEventRecordSet badSnapshot;
    badSnapshot.add(record("202100010", "{}", "2026-07-15 08:00:00", "a.xlsx"));
    REQUIRE_FALSE(badSnapshot.error().empty());
}
