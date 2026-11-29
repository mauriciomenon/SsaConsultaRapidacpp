// Catch2 tests of SSA field ranks: owner round trip, stale and damaged rank text, value hash.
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
