// DetailsFieldOrderModel: list model of the setting that orders the SSA details fields.
#pragma once

#include <QAbstractListModel>
#include <QStringList>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace ssa::presentation {

    // Settings list for the order of the SSA details fields (details panel and details window).
    // Rows: the fields with a defined position, then every other display column, which the
    // views show after them in record order until the user includes it in the order.
    class DetailsFieldOrderModel final : public QAbstractListModel {
        Q_OBJECT
        Q_PROPERTY(QStringList orderedKeys READ orderedKeys NOTIFY orderChanged)
        Q_PROPERTY(int orderedCount READ orderedCount NOTIFY orderChanged)

      public:
        // WholeLabelRole: the whole name of the field (P179 (7), owner 2026-12-16).
        enum Role : std::uint16_t {
            KeyRole = Qt::UserRole + 1,
            LabelRole,
            OrderedRole,
            WholeLabelRole
        };

        explicit DetailsFieldOrderModel(QObject* parent = nullptr);

        [[nodiscard]] int rowCount(const QModelIndex& parent = QModelIndex()) const override;
        [[nodiscard]] QVariant data(const QModelIndex& index, int role) const override;
        [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

        [[nodiscard]] std::vector<std::string> order() const;
        [[nodiscard]] QStringList orderedKeys() const;
        [[nodiscard]] int orderedCount() const;
        // Each returns false when nothing changed.
        bool setOrder(std::vector<std::string> keys);
        bool move(int fromRow, int toRow);
        bool include(int row);

      signals:
        void orderChanged();

      private:
        std::vector<std::string> rows_;
        std::size_t orderedCount_{0};
    };

} // namespace ssa::presentation
