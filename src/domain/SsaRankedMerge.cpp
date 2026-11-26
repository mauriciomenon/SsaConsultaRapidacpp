// Implementation of SsaRankedMerge: per-field owner comparison and the rule for the state fields.
#include "domain/SsaRankedMerge.h"

#include "domain/WhitespaceTrim.h"

#include <algorithm>
#include <array>
#include <set>
#include <string_view>

namespace ssa::domain {

    namespace {

        using Values = SsaImportPolicy::Values;

        // The state of the SSA and where it came from: decided by one row, never mixed.
        constexpr std::array<std::string_view, 5> kStateFields{
            "situacao", "arquivo_origem", "data_planilha", "data_arquivo_origem",
            "data_criacao_arquivo"};

        bool isStateField(const std::string_view key) {
            return std::ranges::find(kStateFields, key) != kStateFields.end();
        }

        std::string valueOf(const Values& values, const std::string& key) {
            const auto found = values.find(key);
            return found == values.end() ? std::string{} : trimWhitespace(found->second);
        }

        FieldOwner ownerOf(const FieldOwners& owners, const std::string& key, const Values& row) {
            const auto found = owners.find(key);
            return found == owners.end() ? FieldOwner{SsaImportPolicy::precedenceKey(row)}
                                         : found->second;
        }

        // Which row decides the state: a terminal row over an open one whatever the dates,
        // otherwise the newest; nullopt when both have the same precedence and kind, which the
        // row-level merge settles by content as it always did. The precedence of the stored row
        // is the one its state was written with: recomputing it from the stored columns would
        // lose what is not stored (the file creation time).
        std::optional<bool> stateFromIncoming(const Values& existing,
                                              const FieldOwners& existingOwners,
                                              const Values& incoming,
                                              const FieldOwners& incomingOwners) {
            const bool existingTerminal =
                SsaImportPolicy::isTerminalStatus(valueOf(existing, "situacao"));
            const bool incomingTerminal =
                SsaImportPolicy::isTerminalStatus(valueOf(incoming, "situacao"));
            if (existingTerminal != incomingTerminal) {
                return incomingTerminal;
            }
            const auto existingPrecedence =
                ownerOf(existingOwners, "situacao", existing).precedence;
            const auto incomingPrecedence =
                ownerOf(incomingOwners, "situacao", incoming).precedence;
            if (existingPrecedence == incomingPrecedence) {
                return std::nullopt;
            }
            // A row without a date never wins over a dated one (Python parity), except as a
            // terminal row over an open one, handled above.
            if (incomingPrecedence.empty()) {
                return false;
            }
            return incomingPrecedence > existingPrecedence;
        }

    } // namespace

    SsaRankedMerge::Result SsaRankedMerge::merge(const Values& existing,
                                                 const FieldOwners& existingOwners,
                                                 const Values& incoming,
                                                 const FieldOwners& incomingOwners) {
        Result result;
        // Flags (repeat, open after terminal) and the fields that carry no rank come from the
        // row-level merge.
        result.merge = SsaImportPolicy::merge(existing, incoming);
        const auto rowLevel = result.merge.values;

        Values merged = existing;
        FieldOwners owners;
        const auto existingOriginals = SsaImportPolicy::originalValues(existing);
        const auto incomingOriginals = SsaImportPolicy::originalValues(incoming);
        auto originals = existingOriginals;

        const auto decider = stateFromIncoming(existing, existingOwners, incoming, incomingOwners);
        for (const auto key : kStateFields) {
            const std::string name{key};
            const auto fromExisting = valueOf(existing, name);
            const auto fromIncoming = valueOf(incoming, name);
            const auto fromRowLevel = valueOf(rowLevel, name);
            merged.erase(name);
            std::string value;
            bool takenFromIncoming = false;
            if (!decider) {
                value = fromRowLevel;
                takenFromIncoming = !value.empty() && value != fromExisting;
            } else if (*decider) {
                value = fromIncoming;
                takenFromIncoming = true;
            } else {
                value = fromExisting;
            }
            if (value.empty()) {
                originals.erase(name);
                continue;
            }
            merged[name] = value;
            if (!SsaFieldRanks::isRankedField(name)) {
                continue; // carried along, never ranked
            }
            owners[name] = takenFromIncoming ? ownerOf(incomingOwners, name, incoming)
                                             : ownerOf(existingOwners, name, existing);
            if (takenFromIncoming) {
                if (const auto original = incomingOriginals.find(name);
                    original != incomingOriginals.end()) {
                    originals[name] = original->second;
                } else {
                    originals.erase(name);
                }
            }
        }

        std::set<std::string> keys;
        for (const auto* row : {&existing, &incoming}) {
            for (const auto& entry : *row) {
                keys.insert(entry.first);
            }
        }
        for (const auto* recorded : {&existingOriginals, &incomingOriginals}) {
            for (const auto& entry : *recorded) {
                keys.insert(entry.first);
            }
        }
        for (const auto& key : keys) {
            if (isStateField(key) || key == "valores_originais") {
                continue;
            }
            if (!SsaFieldRanks::isRankedField(key)) {
                // Not ranked (derivada_de, id): as the row-level merge decided.
                if (const auto found = rowLevel.find(key); found != rowLevel.end()) {
                    merged[key] = found->second;
                }
                continue;
            }
            const auto existingValue = valueOf(existing, key);
            const auto incomingValue = valueOf(incoming, key);
            bool takeIncoming = false;
            if (!incomingValue.empty()) {
                if (existingValue.empty()) {
                    takeIncoming = true;
                } else {
                    const auto incomingOwner = ownerOf(incomingOwners, key, incoming);
                    const auto existingOwner = ownerOf(existingOwners, key, existing);
                    if (incomingOwner != existingOwner) {
                        takeIncoming = incomingOwner > existingOwner;
                    } else {
                        // The same observation twice: keep the stored spelling of an equal value,
                        // otherwise the larger text, so the result never depends on read order.
                        takeIncoming =
                            !SsaImportPolicy::sameValue(key, incomingValue, existingValue) &&
                            incomingValue > existingValue;
                    }
                }
            }
            if (takeIncoming) {
                merged[key] = incomingValue;
                owners[key] = ownerOf(incomingOwners, key, incoming);
                if (const auto original = incomingOriginals.find(key);
                    original != incomingOriginals.end()) {
                    originals[key] = original->second;
                } else {
                    originals.erase(key);
                }
            } else if (!existingValue.empty()) {
                owners[key] = ownerOf(existingOwners, key, existing);
            } else {
                // No value on either side: the original spelling of the empty cell follows the
                // newest owner, so it does not depend on which file came first.
                const auto incomingOriginal = incomingOriginals.find(key);
                const bool existingKeeps = existingOriginals.contains(key);
                const bool incomingKeeps = incomingOriginal != incomingOriginals.end();
                if (incomingKeeps &&
                    (!existingKeeps || ownerOf(incomingOwners, key, incoming) >
                                           ownerOf(existingOwners, key, existing))) {
                    originals[key] = incomingOriginal->second;
                    owners[key] = ownerOf(incomingOwners, key, incoming);
                } else if (existingKeeps) {
                    owners[key] = ownerOf(existingOwners, key, existing);
                }
            }
        }
        SsaImportPolicy::setOriginalValues(merged, originals);

        const auto change = SsaImportPolicy::classifyChange(existing, merged);
        auto& flags = result.merge;
        flags.values = merged;
        flags.changed = change != SsaImportPolicy::StoredChange::Unchanged;
        flags.metadataOnly = change == SsaImportPolicy::StoredChange::Verified;

        FieldOwners stored;
        for (const auto& key : SsaFieldRanks::ownedFields(existing)) {
            if (const auto owner = existingOwners.find(key); owner != existingOwners.end()) {
                stored.emplace(key, owner->second);
            }
        }
        const bool spellingChanged = std::ranges::any_of(owners, [&](const auto& entry) {
            return valueOf(merged, entry.first) != valueOf(existing, entry.first);
        });
        // A change of an original spelling alone is not one (it never writes, as before).
        result.rankChanged = owners != stored || spellingChanged;
        result.owners = std::move(owners);
        return result;
    }

} // namespace ssa::domain
