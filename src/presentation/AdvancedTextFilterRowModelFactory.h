// AdvancedTextFilterRowModelFactory: builds the rows (key, label, short label) of the advanced
// text filter cards from the column catalog.
#pragma once

#include <QVariantList>

namespace ssa::presentation {

    class AdvancedTextFilterRowModelFactory final {
      public:
        [[nodiscard]] QVariantList buildRows() const;
    };

} // namespace ssa::presentation
