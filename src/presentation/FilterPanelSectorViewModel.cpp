// Implementation of FilterPanelSectorViewModel: sector options, selector values and selected index.
#include "presentation/FilterPanelSectorViewModel.h"

#include "domain/ColumnCatalog.h"
#include "domain/TextFilterToken.h"
#include "presentation/FilterPanelCanonicalizer.h"

#include <QSet>

#include <utility>

namespace ssa::presentation {

    namespace {

        QStringList toStringList(const std::vector<std::string>& values) {
            QStringList list;
            list.reserve(static_cast<int>(values.size()));
            for (const auto& value : values) {
                list.append(QString::fromStdString(value));
            }
            return list;
        }

        QString executorColumnKey() {
            const auto key = domain::ColumnCatalog::executorColumnKey();
            return QString::fromUtf8(key.data(), static_cast<qsizetype>(key.size()));
        }

        QString effectiveQuickSector(const filterpanel::FilterPanelState& state) {
            if (!state.quickSector().trimmed().isEmpty()) {
                return state.quickSector();
            }
            const auto tokens = domain::parseTextFilterTokens(
                state.advanced().textFilter(executorColumnKey()).toStdString());
            if (tokens.ordered.size() != 1 ||
                tokens.ordered.front().filterOperator != domain::TextFilterOperator::Equals) {
                return {};
            }
            return QString::fromStdString(tokens.ordered.front().value);
        }

    } // namespace

    FilterPanelSectorViewModel::FilterPanelSectorViewModel(filterpanel::FilterPanelState& state,
                                                           QObject* parent)
        : QObject(parent), state_(state) {
        refreshSelector();
    }

    QString FilterPanelSectorViewModel::quickSector() const {
        return effectiveQuickSector(state_);
    }

    bool FilterPanelSectorViewModel::hasMultipleSectorSelections() const {
        const auto tokens = domain::parseTextFilterTokens(
            state_.advanced().textFilter(executorColumnKey()).toStdString());
        int selectedCount = 0;
        for (const auto& token : tokens.ordered) {
            if (token.filterOperator == domain::TextFilterOperator::Equals && ++selectedCount > 1) {
                return true;
            }
        }
        return false;
    }

    void FilterPanelSectorViewModel::setQuickSector(const QString& value) {
        const auto normalizedValue = value.trimmed();
        if (!filterpanel::setExecutorShortcut(state_, normalizedValue)) {
            return;
        }
        if (selectorValueSet_.contains(quickSector())) {
            updateSelectorIndex();
        } else {
            appendTransientSectorValue(quickSector());
        }
        emit stateChanged(true);
        emit changed();
    }

    bool FilterPanelSectorViewModel::excludeScaSesSte() const {
        return state_.excludeScaSesSte();
    }

    void FilterPanelSectorViewModel::setExcludeScaSesSte(const bool value) {
        if (!state_.setExcludeScaSesSte(value)) {
            return;
        }
        emit stateChanged(false);
        emit changed();
    }

    QStringList FilterPanelSectorViewModel::options() const {
        return options_;
    }

    QStringList FilterPanelSectorViewModel::selectorValues() const {
        return selectorValues_;
    }

    int FilterPanelSectorViewModel::selectorIndex() const {
        return selectorIndex_;
    }

    QString FilterPanelSectorViewModel::optionsError() const {
        return optionsError_;
    }

    void FilterPanelSectorViewModel::setOptions(const std::vector<std::string>& values) {
        if (!optionsError_.isEmpty()) {
            optionsError_.clear();
            emit optionsErrorChanged();
        }
        if (optionSource_ == values) {
            return;
        }
        optionSource_ = values;
        options_ = toStringList(values);
        rebuildSelectorValues();
    }

    void FilterPanelSectorViewModel::setOptionsError(const QString& message) {
        if (optionsError_ == message) {
            return;
        }
        optionsError_ = message;
        emit optionsErrorChanged();
    }

    void FilterPanelSectorViewModel::refreshSelector() {
        rebuildSelectorValues();
    }

    void FilterPanelSectorViewModel::rebuildSelectorValues() {
        QStringList values;
        QSet<QString> seen;
        QHash<QString, int> indexes;
        values.push_back("");
        seen.insert("");
        indexes.insert("", 0);

        const QString current = quickSector();
        int selectedIndex = 0;
        bool selectedIndexFound = current.isEmpty();
        for (const auto& value : std::as_const(options_)) {
            if (!seen.contains(value)) {
                values.push_back(value);
                seen.insert(value);
                indexes.insert(value, static_cast<int>(values.size() - 1));
            }
            // P114: the shortcut is upper case, the database option keeps its own case.
            if (!selectedIndexFound && value.compare(current, Qt::CaseInsensitive) == 0) {
                selectedIndex = indexes.value(value, 0);
                selectedIndexFound = true;
            }
        }

        if (!selectedIndexFound) {
            values.push_back(current);
            seen.insert(current);
            indexes.insert(current, static_cast<int>(values.size() - 1));
            selectedIndex = static_cast<int>(values.size() - 1);
        }

        if (selectorValues_ == values && selectorIndex_ == selectedIndex) {
            return;
        }
        const bool indexChanged = selectorIndex_ != selectedIndex;
        selectorValues_ = values;
        selectorValueSet_ = seen;
        selectorValueIndex_ = indexes;
        selectorIndex_ = selectedIndex;
        emit optionsChanged();
        if (indexChanged) {
            emit selectorIndexChanged();
        }
    }

    void FilterPanelSectorViewModel::updateSelectorIndex() {
        const int selectedIndex = selectorValueIndex_.value(quickSector(), 0);
        if (selectorIndex_ == selectedIndex) {
            return;
        }
        selectorIndex_ = selectedIndex;
        emit selectorIndexChanged();
    }

    void FilterPanelSectorViewModel::appendTransientSectorValue(const QString& value) {
        selectorValues_.push_back(value);
        selectorValueSet_.insert(value);
        selectorIndex_ = static_cast<int>(selectorValues_.size() - 1);
        selectorValueIndex_.insert(value, selectorIndex_);
        emit optionsChanged();
        emit selectorIndexChanged();
    }

    void FilterPanelSectorViewModel::refreshFromState() {
        refreshSelector();
        emit changed();
    }

} // namespace ssa::presentation
