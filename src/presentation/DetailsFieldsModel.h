// DetailsFieldsModel: list model of the label/value rows of one SSA record in the details panel
// and details window, in the field order the user configured and without the fields he hid.
#pragma once

#include "domain/ColumnCatalog.h"
#include "domain/SsaTypes.h"

#include <QAbstractListModel>
#include <QString>
#include <QStringList>

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ssa::presentation {

    class DetailsFieldsModel final : public QAbstractListModel {
        Q_OBJECT
        // Keys in display order; a field outside the list comes after them, in record order,
        // except that data_planilha/arquivo_origem closing the list stay last.
        Q_PROPERTY(
            QStringList fieldOrder READ fieldOrder WRITE setFieldOrder NOTIFY fieldOrderChanged)
        // Labels of the rows on screen, so the views can size the label column to the widest.
        Q_PROPERTY(QStringList labels READ labels NOTIFY labelsChanged)
        // Keys of the rows on screen, in order: the compact grid plans its column spans from them.
        Q_PROPERTY(QStringList keys READ keys NOTIFY labelsChanged)
        // Labels of every field a record can show: the compact grid sizes its label column from
        // them, so the column keeps its width from one record to the next.
        Q_PROPERTY(QStringList allLabels READ allLabels CONSTANT)
        // Fields the user chose not to show; they keep their place in the order.
        Q_PROPERTY(QStringList hiddenFields READ hiddenFields WRITE setHiddenFields NOTIFY
                       hiddenFieldsChanged)

      public:
        enum Role : std::uint16_t { LabelRole = Qt::UserRole + 1, ValueRole, KeyRole };

        explicit DetailsFieldsModel(QObject* parent = nullptr);

        [[nodiscard]] int rowCount(const QModelIndex& parent = QModelIndex()) const override;
        [[nodiscard]] QVariant data(const QModelIndex& index, int role) const override;
        [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

        [[nodiscard]] static QString labelFor(std::string_view key);
        [[nodiscard]] QStringList labels() const;
        [[nodiscard]] QStringList keys() const;
        [[nodiscard]] static QStringList allLabels();
        // The rows on screen as "Label: value" lines, for the details copy menu.
        [[nodiscard]] Q_INVOKABLE QString allText() const;
        [[nodiscard]] QStringList fieldOrder() const;
        void setFieldOrder(const QStringList& order);
        [[nodiscard]] QStringList hiddenFields() const;
        void setHiddenFields(const QStringList& hiddenKeys);
        void setRecord(const domain::SsaRecord& record);
        void clear();

      signals:
        void fieldOrderChanged();
        void hiddenFieldsChanged();
        void labelsChanged();

      private:
        struct FieldEntry {
            std::string key;
            std::string value;
        };
        using RecordFields = std::vector<domain::SsaRecord::FieldView>;

        [[nodiscard]] RecordFields orderedNonEmptyFields(const RecordFields& recordFields) const;
        [[nodiscard]] static std::vector<FieldEntry> buildEntries(const RecordFields& recordFields);
        [[nodiscard]] bool hasSameSchema(const RecordFields& recordFields) const;
        void updateValues(const RecordFields& recordFields);
        void showRecord();

        std::vector<std::string> fieldOrder_ = domain::ColumnCatalog::defaultDetailsFieldKeys();
        std::vector<std::string> hiddenFields_;
        // Kept so a new field order or hidden list can be applied to the record on screen.
        domain::SsaRecord record_;
        std::vector<FieldEntry> fields_;
        std::unordered_map<std::string, domain::ColumnDef> columnsByKey_;
    };

} // namespace ssa::presentation
