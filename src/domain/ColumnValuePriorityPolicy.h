// Domain rule for the display order of column values: the priority sector codes, in their order,
// and the columns that use it. The order itself is written in SQL (query/SqlQueryBuilder.cpp).
#pragma once

#include <array>
#include <string_view>

namespace ssa::domain {

    inline constexpr std::array<std::string_view, 8> kOrderedPriorityValues{
        "IEE3", "IEE1", "IEE2", "IEE4", "MEL1", "MEL2", "MEL3", "MEL4"};

    [[nodiscard]] bool isPriorityColumnValue(std::string_view value);
    [[nodiscard]] bool usesPriorityValueOrder(std::string_view columnKey);

} // namespace ssa::domain
