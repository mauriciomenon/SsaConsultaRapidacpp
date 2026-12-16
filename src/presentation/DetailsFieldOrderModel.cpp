// Implementation of DetailsFieldOrderModel: ordered and remaining field rows, move and include.
#include "presentation/DetailsFieldOrderModel.h"

#include "domain/ColumnCatalog.h"
#include "presentation/DetailsFieldsModel.h"
#include "presentation/SsaColumnDisplayCatalog.h"

#include <algorithm>
#include <iterator>
#include <utility>

namespace ssa::presentation {

    DetailsFieldOrderModel::DetailsFieldOrderModel(QObject* parent) : QAbstractListModel(parent) {
        setOrder({});
    }

    int DetailsFieldOrderModel::rowCount(const QModelIndex& parent) const {
        return parent.isValid() ? 0 : static_cast<int>(rows_.size());
    }

    QVariant DetailsFieldOrderModel::data(const QModelIndex& index, const int role) const {
        if (!index.isValid() || index.row() < 0) {
            return {};
        }
        const auto row = static_cast<std::size_t>(index.row());
        if (row >= rows_.size()) {
            return {};
        }
        if (role == KeyRole) {
            return QString::fromStdString(rows_[row]);
        }
        if (role == LabelRole) {
            return DetailsFieldsModel::labelFor(rows_[row]);
        }
        if (role == WholeLabelRole) {
            return QString::fromStdString(SsaColumnDisplayCatalog{}.wholeLabel(rows_[row]));
        }
        if (role == OrderedRole) {
            return row < orderedCount_;
        }
        return {};
    }

    QHash<int, QByteArray> DetailsFieldOrderModel::roleNames() const {
        return {{KeyRole, "fieldKey"},
                {LabelRole, "fieldLabel"},
                {OrderedRole, "fieldOrdered"},
                {WholeLabelRole, "fieldWholeLabel"}};
    }

    std::vector<std::string> DetailsFieldOrderModel::order() const {
        return {rows_.begin(), rows_.begin() + static_cast<std::ptrdiff_t>(orderedCount_)};
    }

    QStringList DetailsFieldOrderModel::orderedKeys() const {
        QStringList keys;
        keys.reserve(static_cast<qsizetype>(orderedCount_));
        for (std::size_t row = 0; row < orderedCount_; ++row) {
            keys.push_back(QString::fromStdString(rows_[row]));
        }
        return keys;
    }

    int DetailsFieldOrderModel::orderedCount() const {
        return static_cast<int>(orderedCount_);
    }

    bool DetailsFieldOrderModel::setOrder(std::vector<std::string> keys) {
        auto ordered = domain::ColumnCatalog::normalizedDetailsFieldKeys(std::move(keys));
        if (!rows_.empty() && ordered == order()) {
            return false;
        }
        beginResetModel();
        rows_ = std::move(ordered);
        orderedCount_ = rows_.size();
        for (const auto& column : domain::ColumnCatalog::all()) {
            if (column.key != "id" && std::ranges::find(rows_, column.key) == rows_.end()) {
                rows_.push_back(column.key);
            }
        }
        endResetModel();
        emit orderChanged();
        return true;
    }

    bool DetailsFieldOrderModel::move(const int fromRow, const int toRow) {
        const auto count = orderedCount();
        if (fromRow < 0 || toRow < 0 || fromRow >= count || toRow >= count || fromRow == toRow) {
            return false;
        }
        if (!beginMoveRows(QModelIndex(), fromRow, fromRow, QModelIndex(),
                           fromRow < toRow ? toRow + 1 : toRow)) {
            return false;
        }
        const auto from = rows_.begin() + fromRow;
        const auto to = rows_.begin() + toRow;
        if (fromRow < toRow) {
            std::rotate(from, std::next(from), std::next(to));
        } else {
            std::rotate(to, from, std::next(from));
        }
        endMoveRows();
        emit orderChanged();
        return true;
    }

    bool DetailsFieldOrderModel::include(const int row) {
        const auto firstFree = orderedCount();
        if (row < firstFree || row >= rowCount()) {
            return false;
        }
        if (row != firstFree) {
            if (!beginMoveRows(QModelIndex(), row, row, QModelIndex(), firstFree)) {
                return false;
            }
            const auto from = rows_.begin() + row;
            std::rotate(rows_.begin() + firstFree, from, std::next(from));
            endMoveRows();
        }
        ++orderedCount_;
        emit dataChanged(index(firstFree, 0), index(firstFree, 0), {OrderedRole});
        emit orderChanged();
        return true;
    }

} // namespace ssa::presentation
