#include "domain/SsaFieldRanks.h"

#include <catch2/catch_test_macros.hpp>

#include <string>

namespace {

    using ssa::domain::FieldOwner;
    using ssa::domain::FieldOwners;
    using ssa::domain::SsaFieldRanks;
    using Values = ssa::domain::SsaImportPolicy::Values;

    Values storedRow() {
        return {
            {"numero_ssa", "202600100"},    {"situacao", "STE"},
            {"descricao_ssa", "Done"},      {"prazo_limite", "2026-07-30"},
            {"semana_executada", "202630"}, {"valores_originais", R"({"descricao_ssa":" Done "})"},
            {"campos_rank", "ignored"}};
    }

    FieldOwners twoObservations() {
        const FieldOwner terminal{"2026-07-10 20260710"};
        const FieldOwner open{"2026-07-12 20260712"};
        return {{"numero_ssa", terminal},
                {"situacao", terminal},
                {"descricao_ssa", terminal},
                {"prazo_limite", open},
                {"semana_executada", open}};
    }

} // namespace

TEST_CASE("field ranks round trip the owner of every field that holds a value") {
    const auto row = storedRow();
    const auto text = SsaFieldRanks::encode(twoObservations(), row);

    const auto decoded = SsaFieldRanks::decode(text, row);

    REQUIRE(decoded.has_value());
    REQUIRE(*decoded == twoObservations());
}

TEST_CASE("field ranks round trip the owner of an empty cell that keeps an original") {
    auto row = storedRow();
    row["valores_originais"] = R"({"solicitante":"-","descricao_ssa":" Done "})";
    auto owners = twoObservations();
    owners["solicitante"] = FieldOwner{"2026-07-12 20260712"};

    const auto decoded = SsaFieldRanks::decode(SsaFieldRanks::encode(owners, row), row);

    REQUIRE(decoded.has_value());
    REQUIRE(*decoded == owners);
    REQUIRE(SsaFieldRanks::ownersOfRow(row).contains("solicitante"));
}

TEST_CASE("field ranks of one observation store no per-field entry") {
    const FieldOwner only{"2026-07-10 20260710"};
    FieldOwners owners;
    for (const auto* key :
         {"numero_ssa", "situacao", "descricao_ssa", "prazo_limite", "semana_executada"}) {
        owners.emplace(key, only);
    }
    const auto text = SsaFieldRanks::encode(owners, storedRow());

    REQUIRE(text.find("\ne\t") == std::string::npos);
    REQUIRE(SsaFieldRanks::decode(text, storedRow()) == owners);
}

TEST_CASE("field ranks are stale once another writer changes the row") {
    auto row = storedRow();
    const auto text = SsaFieldRanks::encode(twoObservations(), row);

    row["semana_executada"] = "202631";

    bool stale = false;
    REQUIRE_FALSE(SsaFieldRanks::decode(text, row, &stale).has_value());
    REQUIRE(stale);
}

TEST_CASE("field ranks damaged text is never reported as merely stale") {
    const auto row = storedRow();
    const std::string wrongHash = "v1\t0000000000000000\n";
    bool stale = true;

    // Well formed but for another content: stale.
    REQUIRE_FALSE(SsaFieldRanks::decode(wrongHash + "o\t0\tp\n", row, &stale).has_value());
    REQUIRE(stale);
    // A wrong hash does not hide a damaged body.
    for (const auto* damage : {"x\n", "o\t1\tp\n", "o\t0\tp\ne\tprazo_limite\t0\n",
                               "o\t0\tp\ne\tfuture_field\t0\n", "o\t0\tp\ne\tcampos_rank\t1\n"}) {
        stale = true;
        REQUIRE_FALSE(SsaFieldRanks::decode(wrongHash + damage, row, &stale).has_value());
        REQUIRE_FALSE(stale);
    }
}

TEST_CASE("field ranks ignore the columns that are not ranked and the stored text itself") {
    auto row = storedRow();
    const auto text = SsaFieldRanks::encode(twoObservations(), row);

    row["campos_rank"] = text;
    row["id"] = "7";
    row["derivada_de"] = "202500001";

    REQUIRE(SsaFieldRanks::decode(text, row).has_value());
    for (const auto* key : {"campos_rank", "valores_originais", "id", "derivada_de"}) {
        REQUIRE_FALSE(SsaFieldRanks::isRankedField(key));
    }
    REQUIRE(SsaFieldRanks::isRankedField("prazo_limite"));
}

TEST_CASE("field ranks are stale once another writer changes only an original spelling") {
    auto row = storedRow();
    const auto text = SsaFieldRanks::encode(twoObservations(), row);

    row["valores_originais"] = R"({"descricao_ssa":"other"})";

    REQUIRE_FALSE(SsaFieldRanks::decode(text, row).has_value());
}

TEST_CASE("field ranks reject null, empty, unknown version, unknown field and damaged text") {
    const auto row = storedRow();
    const auto text = SsaFieldRanks::encode(twoObservations(), row);

    REQUIRE_FALSE(SsaFieldRanks::decode("", row).has_value());
    REQUIRE_FALSE(SsaFieldRanks::decode("not a rank\n", row).has_value());
    auto otherVersion = text;
    otherVersion.replace(0, 2, "v9");
    REQUIRE_FALSE(SsaFieldRanks::decode(otherVersion, row).has_value());
    const auto unknownField = text + "e\tfuture_field\t1\n";
    REQUIRE_FALSE(SsaFieldRanks::decode(unknownField, row).has_value());
    const auto emptyField = text + "e\tsolicitante\t1\n";
    REQUIRE_FALSE(SsaFieldRanks::decode(emptyField, row).has_value());
    const auto badIndex = text + "e\tdescricao_ssa\t7\n";
    REQUIRE_FALSE(SsaFieldRanks::decode(badIndex, row).has_value());
    REQUIRE_FALSE(SsaFieldRanks::decode(text.substr(0, text.size() - 1), row).has_value());
}

TEST_CASE("field ranks keep tabs, newlines and backslashes of a precedence text") {
    const FieldOwner odd{"2026-07-10\\sub\tname\n20260710"};
    FieldOwners owners{{"numero_ssa", odd}, {"situacao", odd}};
    const Values row{{"numero_ssa", "202600100"}, {"situacao", "ADM"}};

    const auto decoded = SsaFieldRanks::decode(SsaFieldRanks::encode(owners, row), row);

    REQUIRE(decoded.has_value());
    REQUIRE(*decoded == owners);
}

TEST_CASE("field ranks hash does not depend on the spelling of a value") {
    Values spelled{
        {"numero_ssa", "202600100"}, {"setor_executor", "mel1"}, {"semana_executada", "1.0"}};
    Values other{
        {"numero_ssa", "202600100"}, {"setor_executor", "MEL1"}, {"semana_executada", "1"}};

    REQUIRE(SsaFieldRanks::rowHash(spelled) == SsaFieldRanks::rowHash(other));
    other["semana_executada"] = "2";
    REQUIRE(SsaFieldRanks::rowHash(spelled) != SsaFieldRanks::rowHash(other));
}
