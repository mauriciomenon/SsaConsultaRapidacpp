// ColumnSettingsModel: list model of the table column settings. Visibility, width and order of
// each column, with a text filter over the list.
#pragma once

#include "ports/IUserPreferencesStore.h"

#include <QAbstractListModel>
#include <QString>

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ssa::presentation {

    inline constexpr int kDefaultColumnSettingsWidth = 132;

    class ColumnSettingsModel final : public QAbstractListModel {
        Q_OBJECT
        Q_PROPERTY(int minColumnWidth READ minColumnWidth CONSTANT)
        Q_PROPERTY(int maxColumnWidth READ maxColumnWidth CONSTANT)

      public:
        enum Role : std::uint16_t {
            KeyRole = Qt::UserRole + 1,
            LabelRole,
            VisibleRole,
            WidthRole,
            VisibilityChangeEnabledRole,
            // The whole name of the column, as the details show it (P179 (7), owner 2026-12-16).
            WholeLabelRole,
            // The width the column has when the user never set one: the table widens it with the
            // font size option (rule 40), and the width box shows the same width.
            DefaultWidthRole,
        };

        explicit ColumnSettingsModel(QObject* parent = nullptr);

        [[nodiscard]] int rowCount(const QModelIndex& parent = QModelIndex()) const override;
        [[nodiscard]] QVariant data(const QModelIndex& index, int role) const override;
        [[nodiscard]] QHash<int, QByteArray> roleNames() const override;
        [[nodiscard]] int minColumnWidth() const;
        [[nodiscard]] int maxColumnWidth() const;

        Q_INVOKABLE [[nodiscard]] bool setColumnVisibleByKey(const QString& columnKey,
                                                             bool visible);
        Q_INVOKABLE [[nodiscard]] bool setColumnWidth(const QString& columnKey, int width);
        // The width a column takes when a user asks for one: from the narrowest width, or from its
        // default one when that is narrower, to the widest. An unknown column has none.
        [[nodiscard]] std::optional<int> boundedColumnWidth(std::string_view columnKey,
                                                            int width) const;
        Q_INVOKABLE [[nodiscard]] bool moveColumn(int fromRow, int toRow);
        Q_INVOKABLE void selectAll();
        Q_INVOKABLE void setFilterText(const QString& filterText);

        void resetDefaults();
        void applyPreferences(const std::vector<std::string>& visibleColumns,
                              const std::map<std::string, int>& widthByColumn);
        void applyPreferences(const ports::UserPreferencesSnapshot& snapshot);
        [[nodiscard]] std::vector<std::string> visibleKeys() const;
        [[nodiscard]] std::map<std::string, int> columnWidths() const;

      signals:
        void changed();

      private:
        struct ColumnItem {
            std::string key;
            std::string label;
            std::string wholeLabel;
            std::string keyLower;
            std::string labelLower;
            std::string wholeLabelLower;
            bool defaultVisible{false};
            bool visible{false};
            int defaultWidth{kDefaultColumnSettingsWidth};
            int width{kDefaultColumnSettingsWidth};
        };

        [[nodiscard]] int visibleCount() const;
        [[nodiscard]] std::vector<ColumnItem>::iterator findColumn(std::string_view key);
        [[nodiscard]] std::vector<ColumnItem>::const_iterator
        findColumn(std::string_view key) const;
        [[nodiscard]] bool setColumnVisibleBySourceRow(std::size_t sourceRow, bool visible);
        [[nodiscard]] bool matchesFilter(const ColumnItem& column) const;
        [[nodiscard]] int sourceRowFromModelRow(int modelRow) const;
        [[nodiscard]] int modelRowFromSourceRow(std::size_t sourceRow) const;
        void rebuildFilteredRows();
        void emitRowChanged(int row);

        std::vector<ColumnItem> columns_;
        std::vector<int> filteredRows_;
        std::vector<int> sourceToModelRow_;
        int visibleCount_{0};
        std::string filterTextLower_;
    };

} // namespace ssa::presentation
