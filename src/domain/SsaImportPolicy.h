// SsaImportPolicy: domain rules of the SSA import - value normalization (numbers, dates, counts),
// row validation, source profile, row precedence and merge. Contract: docs/contracts/ssa-import.md.
#pragma once

#include "domain/ColumnCatalog.h"

#include <array>
#include <compare>
#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ssa::domain {

    // Owner 2026-12-17 (P184 "b"): an SSA without data_cadastro in one of these states is counted
    // but is no warning of its file (the only states without the date in the database that day:
    // SCC 850, ADI 35, ASE 12).
    inline constexpr std::array<std::string_view, 3> kStatesWithoutRegistrationDate{"SCC", "ASE",
                                                                                    "ADI"};

    class SsaImportPolicy final {
      public:
        using Values = std::unordered_map<std::string, std::string>;
        // Scalar JSON fragments, keyed by the final storage column. No Qt in the domain.
        using OriginalValues = std::map<std::string, std::string>;
        [[nodiscard]] static OriginalValues originalValues(const Values& row);
        static void setOriginalValues(Values& row, const OriginalValues& originals);
        [[nodiscard]] static bool numericOriginalEquals(const std::string& raw,
                                                        const std::string& stored);

        enum class RowValidationIssue {
            None,
            InvalidNumber,
            MissingDescription,
            MissingDate,
            MissingWeek,
            InvalidDate,
        };

        enum class SourceProfile {
            Geral,
            Executadas,
            DerivadasRelacionadas,
            Desvios,
        };

        struct MergeResult {
            Values values;
            bool changed = false;
            bool conflict = false;
            std::string conflictField; // first differing field, for diagnostics
            // Two rows of equal precedence disagreed on a business field and were resolved by
            // content (more non-empty fields, then the larger canonical serialization), never
            // by read order. Journaled; `conflict` is never set by merge().
            bool repeatDiscarded = false;
            // Only source metadata (arquivo_origem, data_arquivo_origem, data_criacao_arquivo,
            // data_planilha) differs: the row is rewritten but counted as verified, not updated.
            bool metadataOnly = false;
            // An open row is dated after a terminal (STE/SCA) row of the same SSA. The terminal
            // row still wins; real data never shows this, so it flags a stale file or a wrong
            // file date and is reported as a warning.
            bool openAfterTerminal = false;
        };

        // An SSA number (the SAM SerialNumber) is exactly 9 ASCII digits: the one rule of the app,
        // for the import, the SAM page and the browser hand-off alike.
        [[nodiscard]] static bool isValidNumber(std::string_view value);
        [[nodiscard]] static std::string normalizeNumber(const std::string& value);
        // Python normalize_strict (shared/numero_ssa.py), used by its derivadas sync: 9 digits with
        // year 1980..2050; only digits, '-' and Unicode whitespace; "YYYY-" with five identical
        // trailing digits is rejected. Empty when invalid.
        [[nodiscard]] static std::string normalizeStrictNumber(std::string_view value);
        // Python str.strip(): removes the Unicode whitespace (str.isspace) at both ends.
        [[nodiscard]] static std::string_view stripPythonWhitespace(std::string_view value);
        // Empty text is null; nullopt is a numeric value that cannot become int64.
        [[nodiscard]] static std::optional<std::string>
        normalizeIntegerCount(const std::string& value);
        [[nodiscard]] static std::string normalizeExceededTime(const std::string& value);
        [[nodiscard]] static std::string normalizeDateText(const std::string& value);
        // Python UPSERT_DATE_COLUMNS, independent of the visual ColumnType.
        [[nodiscard]] static bool isUpsertDateColumn(std::string_view key);
        // Canonical storage timestamp; empty means null, including invalid non-empty text.
        [[nodiscard]] static std::string normalizeUpsertDate(const std::string& value);
        // Legacy type-based normalization for columns outside UPSERT_DATE_COLUMNS:
        // DateTimeText uses whole seconds; DateText keeps ISO as typed. Empty on invalid text.
        [[nodiscard]] static std::string normalizeDateValue(ColumnType type,
                                                            const std::string& value);
        [[nodiscard]] static std::string normalizeSnapshotTimestamp(const std::string& value);
        [[nodiscard]] static std::string normalizeFilenameTimestamp(const std::string& filename);
        [[nodiscard]] static bool isTerminalStatus(const std::string& status);
        // Total precedence of a row: its snapshot, then its file date. Empty when the row
        // has no date, so it sorts before any dated row.
        [[nodiscard]] static std::string precedenceKey(const Values& row);
        // Order of rows of equal precedence: more non-empty fields, then the larger
        // canonical serialization (Python json.dumps of the canonical row).
        struct ContentKey {
            std::size_t fields = 0;
            std::string json;
            auto operator<=>(const ContentKey&) const = default;
        };
        [[nodiscard]] static ContentKey contentKey(const Values& row);
        // Field equality used by merging and the repeated-row diagnostic gate.
        [[nodiscard]] static bool sameValue(std::string_view key, const std::string& left,
                                            const std::string& right);
        enum class StoredChange { Unchanged, Verified, Updated };
        // A stored row against its previous version, with the merge comparison: Updated when a
        // business field differs, Verified when only source metadata does.
        [[nodiscard]] static StoredChange classifyChange(const Values& previous,
                                                         const Values& current);
        // An open row dated after a terminal (STE/SCA) one: a stale file or a wrong date.
        [[nodiscard]] static bool isOpenAfterTerminal(const Values& open, const Values& terminal);
        [[nodiscard]] static SourceProfile classifySourceProfile(const std::string& filename);
        [[nodiscard]] static RowValidationIssue validateRow(const Values& row);
        enum class ImportedRowIssue { None, InvalidNumber, InvalidInteger };
        // Header presence is required: an absent row key can also mean an empty cell.
        // A number that is not a 64-bit integer (2.5, 1e30) rejects the row, unless invalidKeys
        // is given: then the count becomes empty, is not backfilled and its key is listed (P88).
        [[nodiscard]] static ImportedRowIssue
        normalizeImportedCounts(Values& row, bool hasReprogrammingColumn,
                                std::vector<std::string>* invalidKeys = nullptr);
        // Canonical numero_ssa, numero_desvios (dropped when not a count) and SSA references
        // (derivada_de, numero_ssa_relacionada_N) of an imported row, in place; every Integer
        // column of the catalog must then hold a 64-bit integer.
        [[nodiscard]] static ImportedRowIssue normalizeImportedRow(Values& row);
        // Trims every value and drops only empty text: a null is an absent key, never "".
        static void dropNullValues(Values& row);
        // The whole value is a base-10 64-bit integer.
        [[nodiscard]] static bool parseInteger(std::string_view value, long long& parsed);
        // The whole value is a decimal number as std::from_chars reads a double: no leading
        // '+' or whitespace, "inf", "infinity" and "nan" in any case. Apple libc++ only ships the
        // floating-point from_chars from macOS 26, so it is read with the classic locale (Qt
        // sets LC_NUMERIC from the user locale on Unix, so strtod would want a comma).
        [[nodiscard]] static bool parseDouble(std::string_view value, double& parsed);
        [[nodiscard]] static bool isValidRow(const Values& row);
        [[nodiscard]] static MergeResult merge(const Values& existing, const Values& incoming);
        // One-line log text for a conflicting or discarded-repeat merge; values are clipped to
        // keep logs bounded.
        [[nodiscard]] static std::string
        describeConflict(const Values& existing, const Values& incoming, const MergeResult& result);
    };

} // namespace ssa::domain
