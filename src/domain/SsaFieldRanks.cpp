// Implementation of SsaFieldRanks: rank text encoding, decoding with the stale check and row hash.
#include "domain/SsaFieldRanks.h"

#include "domain/Fnv1a.h"
#include "domain/WhitespaceTrim.h"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <map>
#include <set>
#include <vector>

namespace ssa::domain {

    namespace {

        constexpr std::string_view kVersion = "v1";

        std::string escaped(const std::string_view text) {
            std::string out;
            for (const char character : text) {
                switch (character) {
                case '\\':
                    out += "\\\\";
                    break;
                case '\t':
                    out += "\\t";
                    break;
                case '\n':
                    out += "\\n";
                    break;
                case '\r':
                    out += "\\r";
                    break;
                default:
                    out += character;
                }
            }
            return out;
        }

        std::optional<std::string> unescaped(const std::string_view text) {
            std::string out;
            for (std::size_t index = 0; index < text.size(); ++index) {
                if (text[index] != '\\') {
                    out += text[index];
                    continue;
                }
                if (++index >= text.size()) {
                    return std::nullopt;
                }
                switch (text[index]) {
                case '\\':
                    out += '\\';
                    break;
                case 't':
                    out += '\t';
                    break;
                case 'n':
                    out += '\n';
                    break;
                case 'r':
                    out += '\r';
                    break;
                default:
                    return std::nullopt;
                }
            }
            return out;
        }

        std::vector<std::string_view> splitTabs(const std::string_view line) {
            std::vector<std::string_view> parts;
            std::size_t start = 0;
            while (true) {
                const auto tab = line.find('\t', start);
                if (tab == std::string_view::npos) {
                    parts.push_back(line.substr(start));
                    return parts;
                }
                parts.push_back(line.substr(start, tab - start));
                start = tab + 1;
            }
        }

        std::optional<std::size_t> parseIndex(const std::string_view text) {
            std::size_t value = 0;
            const auto [end, error] =
                std::from_chars(text.data(), text.data() + text.size(), value);
            if (error != std::errc{} || end != text.data() + text.size()) {
                return std::nullopt;
            }
            return value;
        }

    } // namespace

    bool SsaFieldRanks::isRankedField(const std::string_view key) {
        // derivada_de is a relation F4 will own (the orphan check only counts it since
        // 2026-11-11); it keeps the older row-level merge and is outside the rank and its hash.
        // data_criacao_arquivo is the transient file timestamp the merge never compares. Only
        // columns the table stores are ranked (not a stray key, nor the derived count).
        return key != "id" && key != "valores_originais" && key != "campos_rank" &&
               key != "derivada_de" && key != "data_criacao_arquivo" &&
               ColumnCatalog::contains(key) && !ColumnCatalog::isComputedColumn(key);
    }

    std::vector<std::string> SsaFieldRanks::ownedFields(const SsaImportPolicy::Values& row) {
        std::set<std::string> keys;
        for (const auto& [key, value] : row) {
            if (isRankedField(key) && !trimWhitespace(value).empty()) {
                keys.insert(key);
            }
        }
        for (const auto& [key, original] : SsaImportPolicy::originalValues(row)) {
            if (isRankedField(key)) {
                keys.insert(key);
            }
        }
        return {keys.begin(), keys.end()};
    }

    FieldOwners SsaFieldRanks::ownersOfRow(const SsaImportPolicy::Values& row) {
        const FieldOwner owner{SsaImportPolicy::precedenceKey(row)};
        FieldOwners owners;
        for (const auto& key : ownedFields(row)) {
            owners.emplace(key, owner);
        }
        return owners;
    }

    // FNV-1a over (1) the canonical content of the ranked fields (the same content that orders
    // rows of equal precedence: sorted keys, canonical numbers, dates and coded values, empty
    // fields dropped, UTF-8 JSON) and (2) the stored original spellings, which take part in the
    // owner's rank. The hash version is the `v` of the text that carries it.
    std::string SsaFieldRanks::rowHash(const SsaImportPolicy::Values& row) {
        SsaImportPolicy::Values business;
        std::string originals;
        for (const auto& [key, value] : row) {
            if (isRankedField(key)) {
                business.emplace(key, value);
            } else if (key == "valores_originais") {
                originals = trimWhitespace(value);
            }
        }
        const auto content = SsaImportPolicy::contentKey(business);
        Fnv1a fnv;
        for (const char character : content.json + '\n' + originals) {
            fnv.byte(static_cast<unsigned char>(character));
        }
        std::uint64_t hash = fnv.hash;
        constexpr std::string_view kHex = "0123456789abcdef";
        std::string text(16, '0');
        for (int digit = 15; digit >= 0; --digit) {
            text[static_cast<std::size_t>(digit)] = kHex[hash & 0xFU];
            hash >>= 4U;
        }
        return text;
    }

    std::string SsaFieldRanks::encode(const FieldOwners& owners,
                                      const SsaImportPolicy::Values& row) {
        // The fields the row owns are ranked; the owner seen most often is the base, so a row
        // written by one observation stores no per-field entry at all.
        std::map<std::string, FieldOwner> ranked;
        std::map<FieldOwner, std::size_t> counts;
        for (const auto& key : ownedFields(row)) {
            const auto owner = owners.find(key);
            if (owner == owners.end()) {
                continue;
            }
            ranked.emplace(key, owner->second);
            ++counts[owner->second];
        }
        std::vector<FieldOwner> observations;
        for (const auto& [owner, count] : counts) {
            observations.push_back(owner);
        }
        std::ranges::stable_sort(
            observations, [&](const FieldOwner& left, const FieldOwner& right) {
                const auto leftCount = counts.at(left);
                const auto rightCount = counts.at(right);
                return leftCount != rightCount ? leftCount > rightCount : left < right;
            });
        const auto indexOf = [&](const FieldOwner& owner) {
            return static_cast<std::size_t>(std::ranges::find(observations, owner) -
                                            observations.begin());
        };
        std::string text = std::string{kVersion} + '\t' + rowHash(row) + '\n';
        for (std::size_t index = 0; index < observations.size(); ++index) {
            text += "o\t" + std::to_string(index) + '\t' + escaped(observations[index].precedence) +
                    '\n';
        }
        for (const auto& [key, owner] : ranked) {
            if (const auto index = indexOf(owner); index != 0) {
                text += "e\t" + escaped(key) + '\t' + std::to_string(index) + '\n';
            }
        }
        return text;
    }

    std::optional<FieldOwners> SsaFieldRanks::decode(const std::string_view text,
                                                     const SsaImportPolicy::Values& row,
                                                     bool* const stale) {
        if (stale != nullptr) {
            *stale = false;
        }
        std::vector<FieldOwner> observations;
        std::map<std::string, std::size_t> exceptions;
        std::string_view storedHash;
        bool header = false;
        std::size_t start = 0;
        // The whole text is checked for damage first; only a well formed text can be stale.
        while (start < text.size()) {
            auto end = text.find('\n', start);
            if (end == std::string_view::npos) {
                return std::nullopt; // every line ends with a newline
            }
            const auto parts = splitTabs(text.substr(start, end - start));
            start = end + 1;
            if (!header) {
                if (parts.size() != 2 || parts[0] != kVersion) {
                    return std::nullopt;
                }
                storedHash = parts[1];
                header = true;
            } else if (parts[0] == "o" && parts.size() == 3) {
                const auto index = parseIndex(parts[1]);
                const auto precedence = unescaped(parts[2]);
                if (!index || *index != observations.size() || !precedence) {
                    return std::nullopt;
                }
                observations.push_back({*precedence});
            } else if (parts[0] == "e" && parts.size() == 3) {
                const auto key = unescaped(parts[1]);
                const auto index = parseIndex(parts[2]);
                if (!key || !index || !exceptions.emplace(*key, *index).second) {
                    return std::nullopt;
                }
            } else {
                return std::nullopt;
            }
        }
        if (!header || observations.empty()) {
            return std::nullopt;
        }
        for (const auto& [key, index] : exceptions) {
            if (index == 0 || index >= observations.size() || !isRankedField(key)) {
                return std::nullopt; // base spelled as an exception, bad index or unknown field
            }
        }
        if (storedHash != rowHash(row)) {
            if (stale != nullptr) {
                *stale = true;
            }
            return std::nullopt;
        }
        const auto owned = ownedFields(row);
        for (const auto& [key, index] : exceptions) {
            if (!std::ranges::binary_search(owned, key)) {
                return std::nullopt; // the hash matches, so an owner for no field of the row is
                                     // damage
            }
        }
        FieldOwners owners;
        for (const auto& key : owned) {
            const auto exception = exceptions.find(key);
            owners.emplace(key,
                           observations[exception == exceptions.end() ? 0 : exception->second]);
        }
        return owners;
    }

} // namespace ssa::domain
