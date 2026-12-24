// Implementation of the column value priority rule: priority rank and the columns that use it.
#include "domain/ColumnValuePriorityPolicy.h"

#include "domain/AsciiText.h"

#include <algorithm>
#include <array>

namespace ssa::domain {
    namespace {
        constexpr int kNoPriorityRank = 100;
        constexpr std::array<std::string_view, 2> kLegacyPriorityPrefixes{"SMIN", "SMME"};
        bool matchesAsciiCodeSegmentCaseInsensitive(const std::string_view value,
                                                    const std::string_view prefix) {
            if (value.size() < prefix.size()) {
                return false;
            }
            for (std::size_t index = 0; index < prefix.size(); ++index) {
                if (ascii::toUpper(value[index]) != ascii::toUpper(prefix[index])) {
                    return false;
                }
            }
            return value.size() == prefix.size() || !ascii::isAlnum(value[prefix.size()]);
        }

        int priorityRank(const std::string_view value) {
            for (std::size_t index = 0; index < kOrderedPriorityValues.size(); ++index) {
                if (matchesAsciiCodeSegmentCaseInsensitive(value, kOrderedPriorityValues[index])) {
                    return static_cast<int>(index);
                }
            }
            return kNoPriorityRank;
        }
    } // namespace

    bool isPriorityColumnValue(const std::string_view value) {
        if (priorityRank(value) != kNoPriorityRank) {
            return true;
        }
        return std::ranges::any_of(kLegacyPriorityPrefixes, [value](const auto prefix) {
            return matchesAsciiCodeSegmentCaseInsensitive(value, prefix);
        });
    }

    bool usesPriorityValueOrder(const std::string_view columnKey) {
        return columnKey == "setor_emissor" || columnKey == "setor_executor" ||
               columnKey == "responsavel_programacao" || columnKey == "responsavel_execucao";
    }

} // namespace ssa::domain
