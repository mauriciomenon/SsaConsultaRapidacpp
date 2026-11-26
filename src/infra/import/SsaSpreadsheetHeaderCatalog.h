// SsaSpreadsheetHeaderCatalog: maps spreadsheet header text to the canonical SSA column and to
// the source column key stored with the source values.

#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace ssa::infra::importing {

    class SsaSpreadsheetHeaderCatalog final {
      public:
        [[nodiscard]] static std::optional<std::string>
        canonicalColumnForHeader(const std::string& header);
        // Lowercase, accent-free, single-spaced header text used for every header match.
        [[nodiscard]] static std::string normalizedHeader(std::string_view header);
        // Source meaning of one cell in ssa_source_values: `appKey` (empty when the app has no
        // column for it), except where the header text alone means something else than its app
        // column: "Justificativa sem APR", and a repeated "Desde"/"Ate" under a time header.
        [[nodiscard]] static std::string sourceColumnKey(const std::string& header,
                                                         const std::string& context,
                                                         const std::string& appKey);
        [[nodiscard]] static std::size_t sourceLabelCount();
    };

} // namespace ssa::infra::importing
