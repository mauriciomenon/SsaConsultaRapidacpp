// SsaRecordValueFormatter: converts a stored SSA field value to the value shown, by column type
// (integers as numbers, dates as dd/MM/yyyy, other values as text).
#pragma once

#include "domain/ColumnCatalog.h"
#include "domain/SsaTypes.h"

#include <QVariant>

#include <string>
#include <string_view>

namespace ssa::presentation {

    class SsaRecordValueFormatter final {
      public:
        [[nodiscard]] static QVariant valueFor(const domain::SsaRecord& record,
                                               const std::string& columnKey,
                                               domain::ColumnType columnType);
        [[nodiscard]] static QVariant valueFor(std::string_view value,
                                               domain::ColumnType columnType);
    };

} // namespace ssa::presentation
