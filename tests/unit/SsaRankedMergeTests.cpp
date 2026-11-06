#include "domain/SsaRankedMerge.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <map>
#include <numeric>
#include <string>
#include <vector>

namespace {

    using ssa::domain::FieldOwners;
    using ssa::domain::SsaFieldRanks;
    using ssa::domain::SsaImportPolicy;
    using ssa::domain::SsaRankedMerge;
    using Values = SsaImportPolicy::Values;

    struct Observation {
        Values row;
        std::string file; // only names the observation in a failure message
    };

    struct Stored {
        Values values;
        FieldOwners owners;
        bool operator==(const Stored&) const = default;
    };

    Values rowAt(const std::string& situacao, const std::string& date) {
        return {{"numero_ssa", "202600100"},
                {"situacao", situacao},
                {"descricao_ssa", "Description"},
                {"data_planilha", date},
                {"arquivo_origem", "SSA_" + date + ".xlsx"}};
    }

    // What the database keeps of a row: the transient file creation time is never stored.
    Values persisted(Values row) {
        row.erase("data_criacao_arquivo");
        return row;
    }

    Stored insert(const Observation& observation) {
        return {persisted(observation.row), SsaFieldRanks::ownersOfRow(observation.row)};
    }

    SsaRankedMerge::Result apply(const Stored& stored, const Observation& observation) {
        return SsaRankedMerge::merge(stored.values, stored.owners, observation.row,
                                     SsaFieldRanks::ownersOfRow(observation.row));
    }

    std::string precedence(const Values& row) {
        return SsaImportPolicy::precedenceKey(row);
    }

    // Imports the observations one at a time in every order and requires one stored row.
    Stored importInEveryOrder(const std::vector<Observation>& observations) {
        std::vector<std::size_t> order(observations.size());
        std::iota(order.begin(), order.end(), std::size_t{0});
        const auto run = [&](const std::vector<std::size_t>& sequence) {
            auto stored = insert(observations[sequence.front()]);
            for (std::size_t position = 1; position < sequence.size(); ++position) {
                const auto result = apply(stored, observations[sequence[position]]);
                stored = {persisted(result.merge.values), result.owners};
            }
            return stored;
        };
        const auto describe = [](const Stored& stored) {
            std::map<std::string, std::string> sorted(stored.values.begin(), stored.values.end());
            std::string text;
            for (const auto& [key, value] : sorted) {
                text += key + "=" + value + " [" +
                        (stored.owners.contains(key) ? stored.owners.at(key).precedence : "-") +
                        "]\n";
            }
            return text;
        };
        const auto first = run(order);
        while (std::ranges::next_permutation(order).found) {
            const auto other = run(order);
            INFO("first:\n" << describe(first) << "other:\n" << describe(other));
            REQUIRE(other == first);
        }
        return first;
    }

} // namespace

TEST_CASE("ranked merge lets a terminal row receive the executed week of a newer open row") {
    auto terminal = rowAt("STE", "2026-07-10");
    terminal["setor_executor"] = "MEL1";
    auto open = rowAt("ADM", "2026-07-12");
    open["semana_executada"] = "202630";
    open["prazo_limite"] = "2026-07-30";

    const auto stored = importInEveryOrder({{terminal, "t.xlsx"}, {open, "o.xlsx"}});

    REQUIRE(stored.values.at("semana_executada") == "202630");
    REQUIRE(stored.values.at("prazo_limite") == "2026-07-30");
    REQUIRE(stored.values.at("setor_executor") == "MEL1");
    // The state and where it came from stay with the terminal row.
    REQUIRE(stored.values.at("situacao") == "STE");
    REQUIRE(stored.values.at("data_planilha") == "2026-07-10");
    REQUIRE(stored.values.at("arquivo_origem") == "SSA_2026-07-10.xlsx");
    REQUIRE(stored.owners.at("situacao").precedence == precedence(terminal));
    REQUIRE(stored.owners.at("prazo_limite").precedence == precedence(open));
}

TEST_CASE("ranked merge keeps the rank of a newer observation that carries the same value") {
    auto a = rowAt("ADM", "2026-07-03");
    a["prazo_limite"] = "2026-08-01";
    auto b = rowAt("ADM", "2026-07-05");
    b["prazo_limite"] = "2026-08-01";
    auto c = rowAt("ADM", "2026-07-04");
    c["prazo_limite"] = "2026-09-01";

    const auto afterB = apply(insert({a, "a.xlsx"}), {b, "b.xlsx"});
    // Same business value, newer owner: the row must still be written to remember it.
    REQUIRE(afterB.rankChanged);
    REQUIRE(afterB.owners.at("prazo_limite").precedence == precedence(b));

    const auto stored = importInEveryOrder({{a, "a.xlsx"}, {b, "b.xlsx"}, {c, "c.xlsx"}});
    REQUIRE(stored.values.at("prazo_limite") == "2026-08-01");
    REQUIRE(stored.owners.at("prazo_limite").precedence == precedence(b));
}

TEST_CASE("ranked merge gives one row for three observations with crossed dates in any order") {
    auto first = rowAt("ADM", "2026-07-03");
    first["semana_executada"] = "202603";
    const auto terminal = rowAt("STE", "2026-07-05");
    auto middle = rowAt("ADM", "2026-07-04");
    middle["semana_executada"] = "202604";

    const auto stored =
        importInEveryOrder({{first, "a.xlsx"}, {terminal, "b.xlsx"}, {middle, "c.xlsx"}});

    REQUIRE(stored.values.at("semana_executada") == "202604");
    REQUIRE(stored.values.at("situacao") == "STE");
    REQUIRE(stored.values.at("data_planilha") == "2026-07-05");
    REQUIRE(stored.owners.at("semana_executada").precedence == precedence(middle));
}

TEST_CASE("ranked merge lets an older observation fill an empty field only") {
    auto stored = rowAt("ADM", "2026-07-10");
    stored["setor_executor"] = "MEL1";
    auto older = rowAt("ADM", "2026-07-01");
    older["setor_executor"] = "MEL2";
    older["prazo_limite"] = "2026-07-20";

    const auto result = importInEveryOrder({{stored, "new.xlsx"}, {older, "old.xlsx"}});

    REQUIRE(result.values.at("setor_executor") == "MEL1");
    REQUIRE(result.values.at("prazo_limite") == "2026-07-20");
    REQUIRE(result.owners.at("prazo_limite").precedence == precedence(older));
}

TEST_CASE("ranked merge never erases a value with an empty one") {
    auto older = rowAt("ADM", "2026-07-01");
    older["prazo_limite"] = "2026-07-20";
    auto newer = rowAt("ADM", "2026-07-10");
    newer["prazo_limite"] = "";

    const auto result = importInEveryOrder({{older, "a.xlsx"}, {newer, "b.xlsx"}});

    REQUIRE(result.values.at("prazo_limite") == "2026-07-20");
}

TEST_CASE("ranked merge lets the newest terminal row decide the state in any order") {
    const auto ste = rowAt("STE", "2026-06-11");
    const auto sca = rowAt("SCA", "2026-07-01");
    auto open = rowAt("ADM", "2026-07-20");
    open["prazo_limite"] = "2026-07-30";

    const auto result =
        importInEveryOrder({{ste, "jun.xlsx"}, {sca, "jul.xlsx"}, {open, "o.xlsx"}});

    REQUIRE(result.values.at("situacao") == "SCA");
    REQUIRE(result.values.at("data_planilha") == "2026-07-01");
    REQUIRE(result.values.at("prazo_limite") == "2026-07-30");
}

TEST_CASE("ranked merge takes the spelling and original of the newer owner") {
    auto older = rowAt("ADM", "2026-07-03");
    older["setor_executor"] = "MEL1";
    older["valores_originais"] = R"({"setor_executor":" MEL1 "})";
    auto newer = rowAt("ADM", "2026-07-05");
    newer["setor_executor"] = "mel1";
    newer["valores_originais"] = R"({"setor_executor":"mel1"})";

    const auto result = importInEveryOrder({{older, "a.xlsx"}, {newer, "b.xlsx"}});

    REQUIRE(result.values.at("setor_executor") == "mel1");
    REQUIRE(result.values.at("valores_originais") == R"({"setor_executor":"mel1"})");
    REQUIRE(result.owners.at("setor_executor").precedence == precedence(newer));
}

TEST_CASE("ranked merge decides the state by the stored owner, not by recomputing the row") {
    // Two open rows dated only by the file creation time, which the database does not keep:
    // the stored row would look undated and lose to anything.
    const auto undated = [](const std::string& description, const std::string& createdAt) {
        return Values{{"numero_ssa", "202600100"},
                      {"situacao", "ADM"},
                      {"descricao_ssa", description},
                      {"data_criacao_arquivo", createdAt}};
    };

    const auto stored = importInEveryOrder({{undated("Newer file", "2026-07-03 10:00:00"), "a"},
                                            {undated("Older file", "2026-07-02 10:00:00"), "b"}});

    REQUIRE(stored.values.at("descricao_ssa") == "Newer file");
}

TEST_CASE("ranked merge keeps the original of an empty cell from its newest owner in any order") {
    auto older = rowAt("ADM", "2026-07-03");
    older["valores_originais"] = R"({"solicitante":"N/A"})";
    auto newer = rowAt("ADM", "2026-07-05");
    newer["valores_originais"] = R"({"solicitante":"-"})";
    auto newest = rowAt("ADM", "2026-07-07");

    const auto result = importInEveryOrder({{older, "a"}, {newer, "b"}, {newest, "c"}});

    REQUIRE(result.values.at("valores_originais") == R"({"solicitante":"-"})");
    REQUIRE(result.owners.at("solicitante").precedence == precedence(newer));
}

TEST_CASE("ranked merge of the same observation twice changes nothing") {
    auto row = rowAt("STE", "2026-07-10");
    row["prazo_limite"] = "2026-07-30";
    const auto stored = insert({row, "t.xlsx"});

    const auto again = apply(stored, {row, "t.xlsx"});

    REQUIRE_FALSE(again.merge.changed);
    REQUIRE_FALSE(again.rankChanged);
    REQUIRE(again.merge.values == stored.values);
    REQUIRE(again.owners == stored.owners);
}

TEST_CASE("ranked merge flags a newer open row dated after a terminal row but keeps the state") {
    const auto terminal = rowAt("STE", "2026-07-10");
    auto open = rowAt("ADM", "2026-07-12");
    open["prazo_limite"] = "2026-07-30";

    const auto result = apply(insert({terminal, "t.xlsx"}), {open, "o.xlsx"});

    REQUIRE(result.merge.openAfterTerminal);
    REQUIRE(result.merge.changed);
    REQUIRE(result.merge.values.at("situacao") == "STE");
    REQUIRE(result.merge.values.at("prazo_limite") == "2026-07-30");
}
