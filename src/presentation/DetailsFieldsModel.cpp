// Implementation of DetailsFieldsModel: field ordering, labels and row updates for a record.
#include "presentation/DetailsFieldsModel.h"

#include "presentation/SsaColumnDisplayCatalog.h"
#include "presentation/SsaRecordValueFormatter.h"

#include <QString>

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace ssa::presentation {

    namespace {

        QStringList toStringList(const std::vector<std::string>& keys) {
            QStringList list;
            list.reserve(static_cast<qsizetype>(keys.size()));
            for (const auto& key : keys) {
                list.push_back(QString::fromStdString(key));
            }
            return list;
        }

        std::vector<std::string> toKeys(const QStringList& list) {
            std::vector<std::string> keys;
            keys.reserve(static_cast<std::size_t>(list.size()));
            for (const auto& key : list) {
                keys.push_back(key.toStdString());
            }
            return keys;
        }

    } // namespace

    DetailsFieldsModel::DetailsFieldsModel(QObject* parent) : QAbstractListModel(parent) {
        for (const auto& column : domain::ColumnCatalog::all()) {
            columnsByKey_.emplace(column.key, column);
        }
    }

    int DetailsFieldsModel::rowCount(const QModelIndex& parent) const {
        return parent.isValid() ? 0 : static_cast<int>(fields_.size());
    }

    QVariant DetailsFieldsModel::data(const QModelIndex& index, const int role) const {
        if (!index.isValid() || index.row() < 0) {
            return {};
        }
        const auto row = static_cast<std::size_t>(index.row());
        if (row >= fields_.size()) {
            return {};
        }
        const auto& field = fields_.at(row);
        const auto column = columnsByKey_.find(field.key);
        if (role == LabelRole) {
            return labelFor(field.key);
        }
        if (role == ValueRole) {
            return SsaRecordValueFormatter::valueFor(field.value, column == columnsByKey_.end()
                                                                      ? domain::ColumnType::Text
                                                                      : column->second.type);
        }
        if (role == KeyRole) {
            return QString::fromStdString(field.key);
        }
        return {};
    }

    QHash<int, QByteArray> DetailsFieldsModel::roleNames() const {
        return {{LabelRole, "label"}, {ValueRole, "value"}, {KeyRole, "key"}};
    }

    QString DetailsFieldsModel::labelFor(const std::string_view key) {
        if (key == "servico_origem") {
            return QStringLiteral("Servi\u00E7o");
        }
        if (key == "sistema_origem") {
            return QStringLiteral("Sistema");
        }
        if (key == "arquivo_origem") {
            return QStringLiteral("Arquivo");
        }
        if (key == "origem") {
            return QStringLiteral("Fonte");
        }
        // The details have room for the full name; the short one is for table headers.
        const auto column = SsaColumnDisplayCatalog{}.resolve(std::string{key});
        auto label =
            QString::fromStdString(column.labelFull.empty() ? column.label : column.labelFull);
        if (label.endsWith(u':')) {
            label.chop(1); // "Derivada da SSA:"; the views add the colon
        }
        return label;
    }

    QStringList DetailsFieldsModel::labels() const {
        QStringList labels;
        labels.reserve(static_cast<qsizetype>(fields_.size()));
        for (const auto& field : fields_) {
            labels.push_back(labelFor(field.key));
        }
        return labels;
    }

    QStringList DetailsFieldsModel::keys() const {
        QStringList keys;
        keys.reserve(static_cast<qsizetype>(fields_.size()));
        for (const auto& field : fields_) {
            keys.push_back(QString::fromStdString(field.key));
        }
        return keys;
    }

    QStringList DetailsFieldsModel::allLabels() {
        QStringList labels;
        for (const auto& column : domain::ColumnCatalog::all()) {
            if (column.key != "id") {
                labels.push_back(labelFor(column.key));
            }
        }
        return labels;
    }

    QString DetailsFieldsModel::allText() const {
        QStringList lines;
        lines.reserve(rowCount());
        for (int row = 0; row < rowCount(); ++row) {
            const auto rowIndex = index(row, 0);
            lines.push_back(data(rowIndex, LabelRole).toString() + QStringLiteral(": ") +
                            data(rowIndex, ValueRole).toString());
        }
        return lines.join(u'\n');
    }

    QStringList DetailsFieldsModel::fieldOrder() const {
        return toStringList(fieldOrder_);
    }

    void DetailsFieldsModel::setFieldOrder(const QStringList& order) {
        auto next = toKeys(order);
        if (next == fieldOrder_) {
            return;
        }
        fieldOrder_ = std::move(next);
        emit fieldOrderChanged();
        showRecord();
    }

    QStringList DetailsFieldsModel::hiddenFields() const {
        return toStringList(hiddenFields_);
    }

    void DetailsFieldsModel::setHiddenFields(const QStringList& keys) {
        auto next = toKeys(keys);
        if (next == hiddenFields_) {
            return;
        }
        hiddenFields_ = std::move(next);
        emit hiddenFieldsChanged();
        showRecord();
    }

    void DetailsFieldsModel::setRecord(const domain::SsaRecord& record) {
        record_ = record;
        showRecord();
    }

    void DetailsFieldsModel::showRecord() {
        const auto recordFields = orderedNonEmptyFields(record_.fields());
        if (hasSameSchema(recordFields)) {
            updateValues(recordFields);
            if (!fields_.empty()) {
                emit dataChanged(index(0, 0), index(rowCount() - 1, 0), {ValueRole});
            }
            return;
        }

        auto nextFields = buildEntries(recordFields);
        beginResetModel();
        fields_ = std::move(nextFields);
        endResetModel();
        emit labelsChanged();
    }

    DetailsFieldsModel::RecordFields
    DetailsFieldsModel::orderedNonEmptyFields(const RecordFields& recordFields) const {
        RecordFields result;
        result.reserve(recordFields.size());
        const auto columns = domain::ColumnCatalog::all();
        for (const auto& field : recordFields) {
            // Only display columns have a label: the row id, the internal valores_originais and
            // legacy columns of an old database are not shown (and must not reach resolve()).
            if (field.key == "id" ||
                std::ranges::find(columns, field.key, &domain::ColumnDef::key) == columns.end()) {
                continue;
            }
            if (std::ranges::find(hiddenFields_, field.key) != hiddenFields_.end()) {
                continue;
            }
            if (!field.value.empty()) {
                result.push_back(field);
            }
        }
        // A field outside the order ranks after the ordered ones, in record order (stable sort),
        // but before the sheet date and source file that close the order.
        auto tail = fieldOrder_.size();
        while (tail > 0 && (fieldOrder_[tail - 1] == "data_planilha" ||
                            fieldOrder_[tail - 1] == "arquivo_origem")) {
            --tail;
        }
        const auto rank = [this, tail](const std::string_view key) {
            const auto position =
                static_cast<std::size_t>(std::ranges::find(fieldOrder_, key) - fieldOrder_.begin());
            if (position == fieldOrder_.size()) {
                return tail;
            }
            return position < tail ? position : position + 1;
        };
        std::stable_sort(result.begin(), result.end(),
                         [&rank](const auto& left, const auto& right) {
                             return rank(left.key) < rank(right.key);
                         });
        return result;
    }

    std::vector<DetailsFieldsModel::FieldEntry>
    DetailsFieldsModel::buildEntries(const RecordFields& recordFields) {
        std::vector<FieldEntry> entries;
        entries.reserve(recordFields.size());
        for (const auto& [key, value] : recordFields) {
            const std::string keyText{key};
            const std::string valueText{value};
            entries.push_back({keyText, valueText});
        }
        return entries;
    }

    bool DetailsFieldsModel::hasSameSchema(const RecordFields& recordFields) const {
        if (fields_.size() != recordFields.size()) {
            return false;
        }
        for (std::size_t fieldIndex = 0; fieldIndex < fields_.size(); ++fieldIndex) {
            if (fields_[fieldIndex].key != recordFields[fieldIndex].key) {
                return false;
            }
        }
        return true;
    }

    void DetailsFieldsModel::updateValues(const RecordFields& recordFields) {
        for (std::size_t fieldIndex = 0; fieldIndex < fields_.size(); ++fieldIndex) {
            fields_[fieldIndex].value = recordFields[fieldIndex].value;
        }
    }

    void DetailsFieldsModel::clear() {
        record_ = {};
        beginResetModel();
        fields_.clear();
        endResetModel();
        emit labelsChanged();
    }

} // namespace ssa::presentation
