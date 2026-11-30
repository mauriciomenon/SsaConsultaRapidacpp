// Implementation of SsaImportGroup: row ranking, per-field folding and interned column keys.
#include "domain/SsaImportGroup.h"

#include "domain/WhitespaceTrim.h"

#include <algorithm>
#include <array>
#include <functional>
#include <mutex>
#include <string_view>
#include <tuple>
#include <unordered_set>

namespace ssa::domain {

    namespace {

        // Column names are interned so a field key is one pointer shared by every group of
        // the process (the set is node based: its elements never move).
        struct KeyPool final {
            std::mutex mutex;
            std::unordered_set<std::string> names;
        };

        KeyPool& keyPool() {
            static KeyPool pool;
            return pool;
        }

        const std::string* internKey(const std::string& name) {
            auto& pool = keyPool();
            const std::scoped_lock lock{pool.mutex};
            return &*pool.names.insert(name).first;
        }

        // Null when no field was ever stored under this name.
        const std::string* lookupKey(const std::string& name) {
            auto& pool = keyPool();
            const std::scoped_lock lock{pool.mutex};
            const auto found = pool.names.find(name);
            return found == pool.names.end() ? nullptr : &*found;
        }

        std::shared_ptr<const std::string> originalSpelling(const std::string& original) {
            return std::make_shared<const std::string>(original);
        }

        // The fields that date a row and name it in a warning.
        constexpr std::array<std::string_view, 7> kDatingFields{
            "numero_ssa",          "situacao",
            "data_planilha",       "arquivo_origem",
            "data_arquivo_origem", "data_criacao_arquivo",
            "data_cadastro"};

        SsaImportPolicy::Values datingFields(const SsaImportPolicy::Values& row) {
            SsaImportPolicy::Values dating;
            for (const auto key : kDatingFields) {
                if (const auto found = row.find(std::string{key}); found != row.end()) {
                    dating.insert(*found);
                }
            }
            return dating;
        }

        std::string datingText(const SsaImportPolicy::Values& values) {
            std::string text;
            for (const auto key : kDatingFields) {
                const auto found = values.find(std::string{key});
                text += (found == values.end() ? std::string{} : found->second) + '';
            }
            return text;
        }

        // The state of the SSA and where it came from: decided by one row, never mixed.
        constexpr std::array<std::string_view, 5> kDecidedFields{
            "situacao", "arquivo_origem", "data_planilha", "data_arquivo_origem",
            "data_criacao_arquivo"};

        bool isDecidedField(const std::string& key) {
            return std::ranges::find(kDecidedFields, key) != kDecidedFields.end();
        }

        bool isTerminalRow(const SsaImportPolicy::Values& row) {
            const auto status = row.find("situacao");
            return status != row.end() && SsaImportPolicy::isTerminalStatus(status->second);
        }

    } // namespace

    bool SsaImportGroup::Rank::operator<(const Rank& other) const {
        return std::tie(precedence, content, sourceName) <
               std::tie(other.precedence, other.content, other.sourceName);
    }

    SsaImportGroup::Field& SsaImportGroup::Fold::fieldFor(const Key key) {
        const auto at = std::ranges::lower_bound(
            fields, key, std::less<Key>{},
            [](const std::pair<Key, Field>& entry) { return entry.first; });
        if (at != fields.end() && at->first == key) {
            return at->second;
        }
        return fields.emplace(at, key, Field{})->second;
    }

    const SsaImportGroup::Field* SsaImportGroup::Fold::find(const Key key) const {
        const auto at = std::ranges::lower_bound(
            fields, key, std::less<Key>{},
            [](const std::pair<Key, Field>& entry) { return entry.first; });
        return at != fields.end() && at->first == key ? &at->second : nullptr;
    }

    void SsaImportGroup::Fold::add(const Values& row, const std::shared_ptr<const Rank>& rank) {
        const auto originals = SsaImportPolicy::originalValues(row);
        if (fields.empty()) {
            fields.reserve(row.size()); // the first row sizes the fold; later rows rarely add keys
        }
        // Tracks only the leading precedence: a newer one starts over.
        if (top && top->precedence == rank->precedence && top->content != rank->content) {
            resolvedByContent = true;
        } else if (top && top->precedence < rank->precedence) {
            resolvedByContent = false;
        }
        if (!top || *top < *rank) {
            top = rank;
        }
        for (const auto& [key, raw] : row) {
            if (key == "valores_originais") {
                continue;
            }
            auto value = trimWhitespace(raw);
            if (value.empty()) {
                continue;
            }
            auto& field = fieldFor(internKey(key));
            // An equal rank is the same row read twice: the larger spelling keeps the result
            // independent of the read order.
            if (!field.rank || field.value.empty() || *field.rank < *rank ||
                (!(*rank < *field.rank) && field.value < value)) {
                const auto original = originals.find(key);
                field = {rank, std::move(value),
                         original == originals.end() ? nullptr
                                                     : originalSpelling(original->second)};
            }
        }
        for (const auto& [key, original] : originals) {
            if (!row.contains(key) && !ColumnCatalog::contains(key)) {
                continue;
            }
            const auto source = row.find(key);
            if (source != row.end() && !trimWhitespace(source->second).empty()) {
                continue;
            }
            auto& field = fieldFor(internKey(key));
            if (field.value.empty() && (!field.rank || *field.rank < *rank)) {
                field = {rank, {}, originalSpelling(original)};
            }
        }
    }

    void SsaImportGroup::keepExtreme(std::shared_ptr<const Rank>& kept, Values& dating,
                                     const std::shared_ptr<const Rank>& rank, const Values& row,
                                     const bool newest) {
        const bool beats = !kept || (newest ? *kept < *rank : *rank < *kept);
        // An equal rank (the same row spelled twice): the larger dating fields, in any order.
        const bool tie = kept && !(*kept < *rank) && !(*rank < *kept);
        if (!beats && !tie) {
            return;
        }
        auto candidate = datingFields(row);
        if (beats || (tie && datingText(dating) < datingText(candidate))) {
            kept = rank;
            dating = std::move(candidate);
        }
    }

    void SsaImportGroup::add(const Values& row, const std::size_t source,
                             const std::string& sourceName) {
        ++rows_;
        const auto rank = std::make_shared<const Rank>(Rank{SsaImportPolicy::precedenceKey(row),
                                                            SsaImportPolicy::contentKey(row),
                                                            sourceName, source});
        // Every row feeds the field values, terminal or not: a terminal row never reopens but
        // the other fields keep following the newest row that has them. The two folds below only
        // decide the state, where it came from, and the diagnostics.
        values_.add(row, rank);
        if (!isTerminalRow(row)) {
            if (!terminal_.top) {
                open_.add(row, rank); // open rows no longer count once a terminal row exists
            }
            keepExtreme(newestOpenRank_, newestOpen_, rank, row, true);
            return;
        }
        keepExtreme(oldestTerminalRank_, oldestTerminal_, rank, row, false);
        open_ = {};
        if (terminal_.top && rank->precedence < terminal_.top->precedence) {
            return; // an older terminal row never counts
        }
        if (terminal_.top && terminal_.top->precedence < rank->precedence) {
            terminal_ = {};
        }
        terminal_.add(row, rank);
    }

    SsaImportGroup::Values SsaImportGroup::values() const {
        const auto& decided = terminal_.top ? terminal_ : open_;
        Values result;
        SsaImportPolicy::OriginalValues originals;
        const auto take = [&](const std::string& key, const Field& field) {
            if (!field.value.empty()) {
                result.emplace(key, field.value);
            }
            if (field.original) {
                originals.emplace(key, *field.original);
            }
        };
        for (const auto& [key, field] : values_.fields) {
            if (!isDecidedField(*key)) {
                take(*key, field);
            }
        }
        // The state and its provenance come from the row that decides the state.
        for (const auto key : kDecidedFields) {
            if (const auto* field = decided.find(lookupKey(std::string{key}))) {
                take(std::string{key}, *field);
            }
        }
        SsaImportPolicy::setOriginalValues(result, originals);
        return result;
    }

    FieldOwners SsaImportGroup::fieldOwners() const {
        const auto& decided = terminal_.top ? terminal_ : open_;
        FieldOwners owners;
        const auto take = [&](const std::string& key, const Field& field) {
            // A field that is empty but keeps the original spelling of its cell is owned too.
            if (field.rank && (!field.value.empty() || field.original) &&
                SsaFieldRanks::isRankedField(key)) {
                owners.emplace(key, FieldOwner{field.rank->precedence});
            }
        };
        for (const auto& [key, field] : values_.fields) {
            if (!isDecidedField(*key)) {
                take(*key, field);
            }
        }
        for (const auto key : kDecidedFields) {
            if (const auto* field = decided.find(lookupKey(std::string{key}))) {
                take(std::string{key}, *field);
            }
        }
        return owners;
    }

    std::size_t SsaImportGroup::winnerSource() const {
        const auto& top = terminal_.top ? terminal_.top : open_.top;
        return top ? top->source : 0;
    }

    std::size_t SsaImportGroup::rows() const noexcept {
        return rows_;
    }

    const std::string& SsaImportGroup::leadingPrecedence() const noexcept {
        static const std::string kNone;
        const auto& top = terminal_.top ? terminal_.top : open_.top;
        return top ? top->precedence : kNone;
    }

    bool SsaImportGroup::resolvedByContent() const noexcept {
        return terminal_.top ? terminal_.resolvedByContent : open_.resolvedByContent;
    }

    bool SsaImportGroup::hasRepeatDifference(const Values& row) const {
        const auto& fold = terminal_.top ? terminal_ : open_;
        for (const auto& [key, raw] : row) {
            if (key == "valores_originais" || key == "situacao" || key == "arquivo_origem" ||
                key == "data_planilha" || key == "data_criacao_arquivo" ||
                key == "data_arquivo_origem") {
                continue;
            }
            const auto* field = fold.find(lookupKey(key));
            if (field == nullptr || field->value.empty()) {
                continue;
            }
            const auto value = trimWhitespace(raw);
            if (!value.empty() && !SsaImportPolicy::sameValue(key, value, field->value)) {
                return true;
            }
        }
        return false;
    }

    const SsaImportGroup::Values& SsaImportGroup::newestOpen() const noexcept {
        return newestOpen_;
    }

    const SsaImportGroup::Values& SsaImportGroup::oldestTerminal() const noexcept {
        return oldestTerminal_;
    }

} // namespace ssa::domain
