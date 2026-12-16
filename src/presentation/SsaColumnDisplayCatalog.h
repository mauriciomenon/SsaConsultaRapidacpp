// SsaColumnDisplayCatalog: display metadata of the SSA columns (labels, type, default visibility
// and width) for the table and the advanced filter cards.
#pragma once

#include "domain/ColumnCatalog.h"

#include <string>
#include <string_view>
#include <vector>

namespace ssa::presentation {

    inline constexpr int kDefaultDisplayColumnWidth = 132;

    struct SsaDisplayColumn {
        std::string key;
        std::string label;
        std::string labelFull;
        domain::ColumnType type{domain::ColumnType::Text};
        bool defaultVisible{false};
        int defaultWidth{kDefaultDisplayColumnWidth};
    };

    class SsaColumnDisplayCatalog final {
      public:
        [[nodiscard]] SsaDisplayColumn resolve(const std::string& key) const;
        [[nodiscard]] std::vector<SsaDisplayColumn>
        resolveAll(const std::vector<std::string>& keys) const;
        [[nodiscard]] std::vector<SsaDisplayColumn> all() const;
        // The whole name where there is room for it (details, per-column filter lines): labelFull,
        // else label, without a trailing colon; the short label is for the table headers.
        [[nodiscard]] std::string wholeLabel(const std::string& key) const;
        [[nodiscard]] std::string advancedFilterLabel(std::string_view key) const;
        [[nodiscard]] std::string advancedFilterShortLabel(std::string_view key) const;
    };

} // namespace ssa::presentation
