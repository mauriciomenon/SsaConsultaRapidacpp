// Implementation of ColumnSettingsModel: column list, visibility, width, order and list filtering.
#include "presentation/ColumnSettingsModel.h"

#include "ports/UserPreferenceDefaults.h"
#include "presentation/SsaColumnDisplayCatalog.h"

#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ssa::presentation {
    namespace {
        using ports::kMaxColumnWidth;
        using ports::kMinColumnWidth;

        // Lower case without accents: the labels carry them on screen (owner 2026-12-15, P174)
        // and the column search finds a label typed with or without them.
        [[nodiscard]] std::string searchText(const QString& text) {
            auto folded = text.toLower().normalized(QString::NormalizationForm_D);
            folded.removeIf([](const QChar c) { return c.category() == QChar::Mark_NonSpacing; });
            return folded.toStdString();
        }

        [[nodiscard]] std::string searchText(const std::string_view text) {
            return searchText(QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size())));
        }

        // Some default widths are below the narrowest width a user can set: they stay, or
        // applying any other column option would widen those columns of the table.
        [[nodiscard]] int boundedWidth(const int width, const int defaultWidth) {
            return std::clamp(width, std::min(kMinColumnWidth, defaultWidth), kMaxColumnWidth);
        }

    } // namespace

    ColumnSettingsModel::ColumnSettingsModel(QObject* parent) : QAbstractListModel(parent) {
        const SsaColumnDisplayCatalog catalog;
        for (const auto& column : catalog.all()) {
            const auto wholeLabel = catalog.wholeLabel(column.key);
            columns_.push_back(
                ColumnItem{column.key, column.label, wholeLabel, searchText(column.key),
                           searchText(column.label), searchText(wholeLabel), column.defaultVisible,
                           column.defaultVisible, column.defaultWidth, column.defaultWidth});
            if (column.defaultVisible) {
                ++visibleCount_;
            }
        }
        rebuildFilteredRows();
    }

    int ColumnSettingsModel::rowCount(const QModelIndex& parent) const {
        return parent.isValid() ? 0 : static_cast<int>(filteredRows_.size());
    }

    QVariant ColumnSettingsModel::data(const QModelIndex& index, const int role) const {
        if (!index.isValid() || index.row() < 0) {
            return {};
        }
        const auto row = sourceRowFromModelRow(index.row());
        if (row < 0) {
            return {};
        }
        const auto& column = columns_[static_cast<std::size_t>(row)];
        switch (role) {
        case KeyRole:
            return QString::fromStdString(column.key);
        case LabelRole:
            return QString::fromStdString(column.label);
        case WholeLabelRole:
            return QString::fromStdString(column.wholeLabel);
        case VisibleRole:
            return column.visible;
        case WidthRole:
            return column.width;
        case DefaultWidthRole:
            return column.defaultWidth;
        case VisibilityChangeEnabledRole:
            return column.key != domain::kSsaNumberColumnKey &&
                   (!column.visible || visibleCount() > 1);
        default:
            return {};
        }
    }

    QHash<int, QByteArray> ColumnSettingsModel::roleNames() const {
        return {{KeyRole, "columnKey"},
                {LabelRole, "columnLabel"},
                {WholeLabelRole, "columnWholeLabel"},
                {VisibleRole, "columnVisible"},
                {WidthRole, "columnWidth"},
                {DefaultWidthRole, "columnDefaultWidth"},
                {VisibilityChangeEnabledRole, "columnVisibilityChangeEnabled"}};
    }

    int ColumnSettingsModel::minColumnWidth() const {
        return kMinColumnWidth;
    }

    int ColumnSettingsModel::maxColumnWidth() const {
        return kMaxColumnWidth;
    }

    bool ColumnSettingsModel::setColumnVisibleBySourceRow(const std::size_t sourceRow,
                                                          const bool visible) {
        if (sourceRow >= columns_.size()) {
            return false;
        }
        auto& column = columns_[sourceRow];
        if (column.visible == visible) {
            return true;
        }
        const int previousVisibleCount = visibleCount();
        if (!visible && (previousVisibleCount == 1 || column.key == domain::kSsaNumberColumnKey)) {
            const auto modelRow = modelRowFromSourceRow(sourceRow);
            if (modelRow >= 0) {
                emit dataChanged(this->index(modelRow), this->index(modelRow), {VisibleRole});
            }
            return false;
        }
        column.visible = visible;
        visibleCount_ += visible ? 1 : -1;
        const auto modelRow = modelRowFromSourceRow(sourceRow);
        if (modelRow >= 0) {
            emit dataChanged(this->index(modelRow), this->index(modelRow),
                             {VisibleRole, VisibilityChangeEnabledRole});
        }
        if ((previousVisibleCount <= 1) != (visibleCount() <= 1) && rowCount() > 0) {
            emit dataChanged(this->index(0), this->index(rowCount() - 1),
                             {VisibilityChangeEnabledRole});
        }
        emit changed();
        return true;
    }

    std::vector<ColumnSettingsModel::ColumnItem>::iterator
    ColumnSettingsModel::findColumn(const std::string_view key) {
        return std::ranges::find_if(columns_,
                                    [&key](const ColumnItem& column) { return column.key == key; });
    }

    std::vector<ColumnSettingsModel::ColumnItem>::const_iterator
    ColumnSettingsModel::findColumn(const std::string_view key) const {
        return std::ranges::find_if(columns_,
                                    [&key](const ColumnItem& column) { return column.key == key; });
    }

    bool ColumnSettingsModel::setColumnVisibleByKey(const QString& columnKey, const bool visible) {
        const auto key = columnKey.toStdString();
        const auto item = findColumn(key);
        if (item == columns_.end()) {
            return false;
        }
        return setColumnVisibleBySourceRow(
            static_cast<std::size_t>(std::distance(columns_.begin(), item)), visible);
    }

    bool ColumnSettingsModel::setColumnWidth(const QString& columnKey, const int width) {
        const auto key = columnKey.toStdString();
        const auto item = findColumn(key);
        if (item == columns_.end()) {
            return false;
        }
        const int bounded = boundedWidth(width, item->defaultWidth);
        if (item->width == bounded) {
            return true;
        }
        item->width = bounded;
        emitRowChanged(static_cast<int>(std::distance(columns_.begin(), item)));
        emit changed();
        return true;
    }

    std::optional<int> ColumnSettingsModel::boundedColumnWidth(const std::string_view columnKey,
                                                               const int width) const {
        const auto item = findColumn(columnKey);
        if (item == columns_.end()) {
            return std::nullopt;
        }
        return boundedWidth(width, item->defaultWidth);
    }

    bool ColumnSettingsModel::moveColumn(const int fromRow, const int toRow) {
        if (fromRow < 0 || toRow < 0 || fromRow == toRow) {
            return false;
        }
        const auto fromSource = sourceRowFromModelRow(fromRow);
        const auto toSource = sourceRowFromModelRow(toRow);
        if (fromSource < 0 || toSource < 0) {
            return false;
        }
        const auto fromIdx = static_cast<std::size_t>(fromSource);
        const auto toIdx = static_cast<std::size_t>(toSource);

        const int destRow = (fromRow < toRow) ? toRow + 1 : toRow;
        if (!beginMoveRows(QModelIndex(), fromRow, fromRow, QModelIndex(), destRow)) {
            return false;
        }
        if (fromIdx < toIdx) {
            std::rotate(columns_.begin() + static_cast<std::ptrdiff_t>(fromIdx),
                        columns_.begin() + static_cast<std::ptrdiff_t>(fromIdx + 1),
                        columns_.begin() + static_cast<std::ptrdiff_t>(toIdx + 1));
        } else {
            std::rotate(columns_.begin() + static_cast<std::ptrdiff_t>(toIdx),
                        columns_.begin() + static_cast<std::ptrdiff_t>(fromIdx),
                        columns_.begin() + static_cast<std::ptrdiff_t>(fromIdx + 1));
        }
        rebuildFilteredRows();
        endMoveRows();
        emit changed();
        return true;
    }

    void ColumnSettingsModel::setFilterText(const QString& filterText) {
        const auto normalized = searchText(filterText);
        if (normalized == filterTextLower_) {
            return;
        }
        beginResetModel();
        filterTextLower_ = normalized;
        rebuildFilteredRows();
        endResetModel();
    }

    void ColumnSettingsModel::resetDefaults() {
        std::vector<ColumnItem> reordered;
        reordered.reserve(columns_.size());
        for (const auto& definition : SsaColumnDisplayCatalog{}.all()) {
            const auto current = findColumn(definition.key);
            if (current != columns_.end()) {
                reordered.push_back(*current);
            }
        }
        columns_ = std::move(reordered);
        // The shown columns in the order of the table of a new profile, which is not the order of
        // the catalog; the hidden ones follow in that one.
        applyPreferences(domain::ColumnCatalog::defaultVisibleKeys(), {});
    }

    void ColumnSettingsModel::selectAll() {
        beginResetModel();
        for (auto& column : columns_) {
            column.visible = true;
        }
        visibleCount_ = static_cast<int>(columns_.size());
        rebuildFilteredRows();
        endResetModel();
        emit changed();
    }

    void ColumnSettingsModel::applyPreferences(const std::vector<std::string>& visibleColumns,
                                               const std::map<std::string, int>& widthByColumn) {
        std::set<std::string> visible(visibleColumns.begin(), visibleColumns.end());
        if (visible.empty()) {
            for (const auto& column : columns_) {
                if (column.defaultVisible) {
                    visible.insert(column.key);
                }
            }
        }
        visible.insert(std::string{domain::kSsaNumberColumnKey});

        std::vector<ColumnItem> reordered;
        reordered.reserve(columns_.size());
        std::set<std::string> added;

        // Saved keys without the SSA number still show it first, as BrowseQueryState does.
        auto orderedKeys = visibleColumns;
        if (const std::string ssaKey{domain::kSsaNumberColumnKey};
            !orderedKeys.empty() && std::ranges::find(orderedKeys, ssaKey) == orderedKeys.end()) {
            orderedKeys.insert(orderedKeys.begin(), ssaKey);
        }
        for (const auto& key : orderedKeys) {
            if (added.contains(key)) {
                continue;
            }
            auto columnEntry = std::ranges::find_if(
                columns_, [&key](const ColumnItem& column) { return column.key == key; });
            if (columnEntry != columns_.end()) {
                reordered.push_back(*columnEntry);
                added.insert(key);
            }
        }
        for (const auto& column : columns_) {
            if (!added.contains(column.key)) {
                reordered.push_back(column);
                added.insert(column.key);
            }
        }

        beginResetModel();
        columns_ = std::move(reordered);
        visibleCount_ = 0;
        for (auto& column : columns_) {
            column.visible = visible.contains(column.key);
            if (column.visible) {
                ++visibleCount_;
            }
            const auto width = widthByColumn.find(column.key);
            column.width = width == widthByColumn.end()
                               ? column.defaultWidth
                               : boundedWidth(width->second, column.defaultWidth);
        }
        if (visibleCount() == 0 && !columns_.empty()) {
            columns_.front().visible = true;
            visibleCount_ = 1;
        }
        rebuildFilteredRows();
        endResetModel();
        emit changed();
    }

    void ColumnSettingsModel::applyPreferences(const ports::UserPreferencesSnapshot& snapshot) {
        if (snapshot.visibleColumns.empty() && snapshot.columnWidths.empty()) {
            resetDefaults();
            return;
        }

        auto visibleColumns = snapshot.visibleColumns;
        if (visibleColumns.empty()) {
            visibleColumns = visibleKeys();
        }
        auto widthByColumn = snapshot.columnWidths;
        if (widthByColumn.empty()) {
            widthByColumn = columnWidths();
        }
        applyPreferences(visibleColumns, widthByColumn);
    }

    std::vector<std::string> ColumnSettingsModel::visibleKeys() const {
        std::vector<std::string> keys;
        for (const auto& column : columns_) {
            if (column.visible) {
                keys.push_back(column.key);
            }
        }
        return keys;
    }

    std::map<std::string, int> ColumnSettingsModel::columnWidths() const {
        std::map<std::string, int> widths;
        for (const auto& column : columns_) {
            widths[column.key] = column.width;
        }
        return widths;
    }

    int ColumnSettingsModel::visibleCount() const {
        return visibleCount_;
    }

    bool ColumnSettingsModel::matchesFilter(const ColumnItem& column) const {
        if (filterTextLower_.empty()) {
            return true;
        }
        return column.keyLower.find(filterTextLower_) != std::string::npos ||
               column.labelLower.find(filterTextLower_) != std::string::npos ||
               column.wholeLabelLower.find(filterTextLower_) != std::string::npos;
    }

    int ColumnSettingsModel::sourceRowFromModelRow(const int modelRow) const {
        if (modelRow < 0 || modelRow >= static_cast<int>(filteredRows_.size())) {
            return -1;
        }
        return filteredRows_[static_cast<std::size_t>(modelRow)];
    }

    int ColumnSettingsModel::modelRowFromSourceRow(const std::size_t sourceRow) const {
        if (sourceRow >= columns_.size()) {
            return -1;
        }
        const int modelRow = sourceToModelRow_[sourceRow];
        if (modelRow < 0) {
            return -1;
        }
        return modelRow;
    }

    void ColumnSettingsModel::rebuildFilteredRows() {
        filteredRows_.clear();
        filteredRows_.reserve(columns_.size());
        sourceToModelRow_.assign(columns_.size(), -1);
        for (std::size_t idx = 0; idx < columns_.size(); ++idx) {
            if (matchesFilter(columns_[idx])) {
                sourceToModelRow_[idx] = static_cast<int>(filteredRows_.size());
                filteredRows_.push_back(static_cast<int>(idx));
            }
        }
    }

    void ColumnSettingsModel::emitRowChanged(const int row) {
        const int modelRow = modelRowFromSourceRow(static_cast<std::size_t>(row));
        if (modelRow < 0) {
            return;
        }
        const QModelIndex itemIndex = index(modelRow);
        emit dataChanged(itemIndex, itemIndex, {WidthRole});
    }

} // namespace ssa::presentation
