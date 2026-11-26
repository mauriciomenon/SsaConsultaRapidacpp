// Implementation of AdvancedTextFilterViewModel: card rows, roles and filter expression updates.
#include "presentation/AdvancedTextFilterViewModel.h"

#include "domain/ColumnCatalog.h"
#include "domain/TextFilterToken.h"
#include "presentation/AdvancedTextFilterRowModelFactory.h"
#include "presentation/FilterPanelStateHelpers.h"

#include <utility>

namespace ssa::presentation {

    namespace {

        // The value popup checks values as the query reads them; a bare token is an inclusion.
        QStringList valuesWithOperator(const QString& expression,
                                       const domain::TextFilterOperator wanted) {
            QStringList values;
            const auto tokens = domain::parseTextFilterTokens(expression.toStdString());
            for (const auto& token : tokens.ordered) {
                if (token.filterOperator == wanted) {
                    values.push_back(QString::fromStdString(token.value));
                }
            }
            return values;
        }

        QString executorColumnKey() {
            const auto key = domain::ColumnCatalog::executorColumnKey();
            return QString::fromUtf8(key.data(), static_cast<qsizetype>(key.size()));
        }

    } // namespace

    AdvancedTextFilterViewModel::AdvancedTextFilterViewModel(
        filterpanel::FilterPanelAdvancedState& state, QObject* parent)
        : QAbstractListModel(parent), state_(state),
          rows_(AdvancedTextFilterRowModelFactory{}.buildRows()),
          operatorModes_{{QVariantMap{{"label", QStringLiteral("=")}, {"mode", "equals"}}},
                         {QVariantMap{{"label", QStringLiteral("\u2260")}, {"mode", "different"}}}},
          operatorModeIndex_{{"equals", 0}, {"different", 1}} {
        refreshFromState();
        if (cardStates_.empty()) {
            rebuildCardStates();
        }
    }

    const QVariantList& AdvancedTextFilterViewModel::operatorModes() const {
        return operatorModes_;
    }

    int AdvancedTextFilterViewModel::rowCount(const QModelIndex& parent) const {
        return parent.isValid() ? 0 : static_cast<int>(cardStates_.size());
    }

    QVariant AdvancedTextFilterViewModel::data(const QModelIndex& index, const int role) const {
        if (!index.isValid() || index.column() != 0 || index.row() < 0 ||
            index.row() >= cardStates_.size()) {
            return {};
        }
        const auto state = cardStates_.at(index.row()).toMap();
        switch (role) {
        case KeyRole:
            return state.value(QStringLiteral("key"));
        case LabelRole:
            return state.value(QStringLiteral("label"));
        case LabelShortRole:
            return state.value(QStringLiteral("labelShort"));
        case TextFilterRole:
            return state.value(QStringLiteral("textFilter"));
        case OperatorIndexRole:
            return state.value(QStringLiteral("operatorIndex"));
        case OperatorLabelRole:
            return state.value(QStringLiteral("operatorLabel"));
        case IncludeValuesRole:
            return valuesWithOperator(state.value(QStringLiteral("textFilter")).toString(),
                                      domain::TextFilterOperator::Equals);
        case ExcludeValuesRole:
            return valuesWithOperator(state.value(QStringLiteral("textFilter")).toString(),
                                      domain::TextFilterOperator::Different);
        default:
            return {};
        }
    }

    QHash<int, QByteArray> AdvancedTextFilterViewModel::roleNames() const {
        return {{KeyRole, "key"},
                {LabelRole, "label"},
                {LabelShortRole, "labelShort"},
                {TextFilterRole, "textFilter"},
                {OperatorIndexRole, "operatorIndex"},
                {OperatorLabelRole, "operatorLabel"},
                {IncludeValuesRole, "includeValues"},
                {ExcludeValuesRole, "excludeValues"}};
    }

    QString AdvancedTextFilterViewModel::operatorModeFor(const QString& key) const {
        return columns_.operatorModeFor(key);
    }

    void AdvancedTextFilterViewModel::setOperatorMode(const QString& key,
                                                      const QString& operatorMode) {
        const auto currentExpression = effectiveTextFilter(key);
        if (!columns_.setOperatorMode({.key = key,
                                       .operatorMode = operatorMode,
                                       .currentExpression = currentExpression})) {
            return;
        }
        // The operator only steers how the card adds values; the filter is unchanged.
        refreshCard(key);
    }

    QString AdvancedTextFilterViewModel::textFilter(const QString& key) const {
        return state_.textFilter(key);
    }

    void AdvancedTextFilterViewModel::setTextFilter(const QString& key, const QString& value) {
        if (!state_.setTextFilter(key, value)) {
            return;
        }
        columns_.setExpression({.key = key, .expression = value});
        publishChangedFor(key);
    }

    bool AdvancedTextFilterViewModel::clearTextFilterAndApply(const QString& key) {
        if (textFilter(key).trimmed().isEmpty() && !effectiveTextFilter(key).trimmed().isEmpty()) {
            emit expressionApplied(key, {});
            emit applyRequested();
            return true;
        }
        return publishExpressionAndApply(key, {}, true);
    }

    bool AdvancedTextFilterViewModel::updateFilterWithSelectedValue(const QString& key,
                                                                    const QString& value) {
        auto expression =
            columns_.expressionWithAddedValue({.key = key,
                                               .currentExpression = effectiveTextFilter(key),
                                               .value = value,
                                               .operatorMode = operatorModeFor(key)});
        if (!expression.has_value()) {
            return false;
        }
        return publishExpressionAndApply(key, *expression, true);
    }

    void AdvancedTextFilterViewModel::replaceWithOperatorValueLists(
        const QString& key, const QStringList& includeValues, const QStringList& excludeValues) {
        publishExpressionAndApply(
            key,
            AdvancedTextFilterColumnStore::expressionReplacingWithOperatorLists(
                {.includeValues = includeValues, .excludeValues = excludeValues}),
            true);
    }

    void AdvancedTextFilterViewModel::setQuickSector(QString value) {
        value = value.trimmed();
        if (quickSector_ == value) {
            return;
        }
        quickSector_ = std::move(value);
        publishChangedFor(executorColumnKey());
    }

    void AdvancedTextFilterViewModel::refreshFromState() {
        if (columns_.refreshFrom(state_.textFilters())) {
            publishChanged();
        }
    }

    QString AdvancedTextFilterViewModel::effectiveTextFilter(const QString& key) const {
        auto expression = textFilter(key);
        if (key.trimmed() != executorColumnKey() || quickSector_.trimmed().isEmpty()) {
            return expression;
        }
        return QString::fromStdString(filterpanel::executorFilterWithQuickSector(
            expression.toStdString(), quickSector_.toStdString()));
    }

    bool AdvancedTextFilterViewModel::publishExpression(const QString& key,
                                                        const QString& expression,
                                                        const bool inferOperatorMode) {
        if (!state_.setTextFilter(key, expression)) {
            return false;
        }
        columns_.setExpression(
            {.key = key, .expression = expression, .inferOperatorMode = inferOperatorMode});
        publishChangedFor(key);
        return true;
    }

    bool AdvancedTextFilterViewModel::publishExpressionAndApply(const QString& key,
                                                                const QString& expression,
                                                                const bool inferOperatorMode) {
        if (!publishExpression(key, expression, inferOperatorMode)) {
            return false;
        }
        emit expressionApplied(key, expression);
        emit applyRequested();
        return true;
    }

    void AdvancedTextFilterViewModel::publishChanged() {
        rebuildCardStates();
        emit changed();
    }

    void AdvancedTextFilterViewModel::publishChangedFor(const QString& key) {
        refreshCard(key);
        emit changed();
    }

    void AdvancedTextFilterViewModel::refreshCard(const QString& key) {
        const int row = updateCardState(key);
        if (row >= 0) {
            emit dataChanged(index(row, 0), index(row, 0), kDynamicRoles);
        }
    }

    void AdvancedTextFilterViewModel::rebuildCardStates() {
        QVariantList states;
        QHash<QString, int> indexes;
        states.reserve(rows_.size());
        for (const auto& row : std::as_const(rows_)) {
            auto state = createCardState(row.toMap());
            const auto key = state.value("key").toString();
            indexes.insert(key, static_cast<int>(states.size()));
            states.push_back(state);
        }
        if (states.size() != cardStates_.size()) {
            beginResetModel();
            cardStates_ = std::move(states);
            cardStateIndex_ = std::move(indexes);
            endResetModel();
            return;
        }
        cardStates_ = std::move(states);
        cardStateIndex_ = std::move(indexes);
        if (!cardStates_.empty()) {
            emit dataChanged(index(0, 0), index(rowCount() - 1, 0), kDynamicRoles);
        }
    }

    int AdvancedTextFilterViewModel::updateCardState(const QString& key) {
        const auto index = cardStateIndex_.constFind(key);
        if (index == cardStateIndex_.constEnd() || index.value() < 0 ||
            index.value() >= cardStates_.size()) {
            rebuildCardStates();
            return -1;
        }
        const auto state = createCardState(cardStates_.at(index.value()).toMap());
        cardStates_[index.value()] = state;
        return index.value();
    }

    QVariantMap AdvancedTextFilterViewModel::createCardState(const QVariantMap& baseState) const {
        auto state = baseState;
        const auto key = state.value("key").toString();
        const auto mode = operatorModeFor(key);
        const auto modeIndex = operatorModeIndex_.constFind(mode);
        const int operatorIndex =
            modeIndex == operatorModeIndex_.constEnd() ? -1 : modeIndex.value();
        QString label;
        if (operatorIndex >= 0) {
            label = operatorModes_.at(operatorIndex).toMap().value("label").toString();
        } else if (mode == "mixed") {
            label = tr("Misto");
        }
        state.insert("textFilter", effectiveTextFilter(key));
        state.insert("operatorIndex", operatorIndex);
        state.insert("operatorLabel", label);
        return state;
    }

} // namespace ssa::presentation
