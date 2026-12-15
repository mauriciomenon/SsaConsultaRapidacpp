// Conversion of a list of UTF-8 std::string values to a QStringList, in the same order.
#pragma once

#include <QString>
#include <QStringList>
#include <QtGlobal>

#include <string>
#include <vector>

namespace ssa::qt {

    [[nodiscard]] inline QStringList toQStringList(const std::vector<std::string>& values) {
        QStringList list;
        list.reserve(static_cast<qsizetype>(values.size()));
        for (const auto& value : values) {
            list.push_back(QString::fromStdString(value));
        }
        return list;
    }

} // namespace ssa::qt
