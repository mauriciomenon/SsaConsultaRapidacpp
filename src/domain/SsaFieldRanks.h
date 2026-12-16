// FieldOwner, FieldOwners and SsaFieldRanks: which observation owns each field of a stored row and
// the text that records it, with a hash of the row, in the campos_rank column. Domain layer.
#pragma once

#include "domain/SsaImportPolicy.h"

#include <algorithm>
#include <array>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ssa::domain {

    // The state of the SSA and where it came from: decided by one row, never mixed.
    inline constexpr std::array<std::string_view, 5> kStateFields{
        "situacao", "arquivo_origem", "data_planilha", "data_arquivo_origem",
        "data_criacao_arquivo"};

    [[nodiscard]] inline bool isStateField(const std::string_view key) {
        return std::ranges::find(kStateFields, key) != kStateFields.end();
    }

    // The observation (one row of one file) that owns the value of a field, identified by its
    // precedence (sheet date, then file date). A file path is not part of it: staged copies and
    // moved files change the path, and the same observation must stay the same. Two
    // observations with the same precedence are settled by the text of the value, so the value
    // that wins a field never depends on the order the rows were imported in.
    struct FieldOwner {
        std::string precedence; // SsaImportPolicy::precedenceKey of the observation
        auto operator<=>(const FieldOwner&) const = default;
    };

    // Column key -> owner, for the non-empty business fields of one stored row.
    using FieldOwners = std::map<std::string, FieldOwner>;

    // The text kept in the campos_rank column: who owns each field of the stored row, plus a
    // hash of the row content it describes. Another writer that changes the row invalidates
    // it (the hash no longer matches), so a stale rank is never trusted.
    class SsaFieldRanks final {
      public:
        // The owners of the fields that hold a value in `row`; entries for other fields are
        // ignored.
        [[nodiscard]] static std::string encode(const FieldOwners& owners,
                                                const SsaImportPolicy::Values& row);
        // Every non-empty business field of `row` with its owner; nullopt when the text is
        // not a rank of exactly this row content (bad syntax, unknown version, unknown field,
        // hash mismatch).
        // `stale` is set when the text is well formed but describes another content of the row
        // (a program that does not keep the rank changed it).
        [[nodiscard]] static std::optional<FieldOwners>
        decode(std::string_view text, const SsaImportPolicy::Values& row, bool* stale = nullptr);
        // Business fields of a row that carry a rank: the catalog columns except id,
        // valores_originais, campos_rank and derivada_de.
        [[nodiscard]] static bool isRankedField(std::string_view key);
        // The ranked fields a row owns: the ones with a value, and the empty ones that keep the
        // original spelling of their cell (valores_originais), whose owner decides which
        // spelling survives.
        [[nodiscard]] static std::vector<std::string>
        ownedFields(const SsaImportPolicy::Values& row);
        // A single observation owning every non-empty ranked field of `row`: what a row that
        // reached the writer without a resolver is taken to be.
        [[nodiscard]] static FieldOwners ownersOfRow(const SsaImportPolicy::Values& row);
        [[nodiscard]] static std::string rowHash(const SsaImportPolicy::Values& row);
    };

} // namespace ssa::domain
