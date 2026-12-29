// Implementation of MainColumnFlowCoordinator: column changes applied to the browse view and saved.
#include "presentation/MainColumnFlowCoordinator.h"

#include "presentation/BrowseViewModel.h"
#include "presentation/ColumnSettingsModel.h"

#include <algorithm>

namespace ssa::presentation {

    MainColumnFlowCoordinator::MainColumnFlowCoordinator(
        BrowseViewModel& browse, ColumnSettingsModel& columns, SaveTrigger savePreferences,
        SaveAppliedColumnsTrigger saveAppliedColumns, QObject* parent)
        : QObject(parent), browse_(browse), columns_(columns),
          savePreferences_(std::move(savePreferences)),
          saveAppliedColumns_(std::move(saveAppliedColumns)) {}

    void MainColumnFlowCoordinator::applyColumnSettings() {
        browse_.applyColumnSettings(columns_.visibleKeys(), columns_.columnWidths());
        if (saveAppliedColumns_) {
            saveAppliedColumns_(browse_.visibleColumns(), browse_.columnWidths());
        } else if (savePreferences_) {
            savePreferences_();
        }
        emit columnSettingsApplied();
    }

    void MainColumnFlowCoordinator::resetColumnSettings() {
        columns_.resetDefaults();
    }

    void MainColumnFlowCoordinator::discardColumnSettings() {
        columns_.applyPreferences(browse_.visibleColumns(), browse_.columnWidths());
    }

    bool MainColumnFlowCoordinator::setColumnWidthAndApply(const QString& columnKey,
                                                           const int width) {
        return applyWidths({{columnKey.toStdString(), width}});
    }

    bool MainColumnFlowCoordinator::setColumnWidthsAndApply(const QVariantMap& widths) {
        std::map<std::string, int> changes;
        for (auto width = widths.cbegin(); width != widths.cend(); ++width) {
            bool isNumber = false;
            const int value = width.value().toInt(&isNumber);
            if (isNumber) {
                changes[width.key().toStdString()] = value;
            }
        }
        return applyWidths(changes);
    }

    bool MainColumnFlowCoordinator::applyWidths(const std::map<std::string, int>& changes) {
        const auto knownWidths = columns_.columnWidths();
        auto appliedColumnWidths = browse_.columnWidths();
        bool changed = false;
        for (const auto& [key, width] : changes) {
            if (!knownWidths.contains(key)) {
                continue;
            }
            const int boundedWidth =
                std::clamp(width, columns_.minColumnWidth(), columns_.maxColumnWidth());
            const auto previousWidth = appliedColumnWidths.find(key);
            if (previousWidth != appliedColumnWidths.end() &&
                previousWidth->second == boundedWidth) {
                continue;
            }
            appliedColumnWidths[key] = boundedWidth;
            changed = true;
        }
        if (!changed) {
            return false;
        }

        browse_.applyColumnSettings(browse_.visibleColumns(), appliedColumnWidths);
        columns_.applyPreferences(browse_.visibleColumns(), browse_.columnWidths());
        if (saveAppliedColumns_) {
            saveAppliedColumns_(browse_.visibleColumns(), browse_.columnWidths());
        }
        return true;
    }

    bool MainColumnFlowCoordinator::setColumnVisibleAndApply(const QString& columnKey,
                                                             const bool visible) {
        const auto key = columnKey.toStdString();
        if (!columns_.columnWidths().contains(key)) {
            return false;
        }

        auto appliedVisibleKeys = browse_.visibleColumns();
        const auto appliedPosition = std::ranges::find(appliedVisibleKeys, key);
        const bool currentlyVisible = appliedPosition != appliedVisibleKeys.end();
        if (currentlyVisible == visible) {
            return false;
        }
        if (!visible && !canHideColumn(columnKey)) {
            return false;
        }

        if (visible) {
            appliedVisibleKeys.push_back(key);
        } else {
            appliedVisibleKeys.erase(appliedPosition);
        }
        browse_.applyColumnSettings(appliedVisibleKeys, browse_.columnWidths());
        columns_.applyPreferences(browse_.visibleColumns(), browse_.columnWidths());
        if (saveAppliedColumns_) {
            saveAppliedColumns_(browse_.visibleColumns(), browse_.columnWidths());
        }
        return true;
    }

    bool MainColumnFlowCoordinator::moveVisibleColumnAndApply(const int fromIndex,
                                                              const int toIndex) {
        auto visibleKeys = browse_.visibleColumns();
        if (fromIndex < 0 || toIndex < 0 || fromIndex >= static_cast<int>(visibleKeys.size()) ||
            toIndex >= static_cast<int>(visibleKeys.size()) || fromIndex == toIndex) {
            return false;
        }
        const auto from = visibleKeys.begin() + fromIndex;
        auto column = *from;
        visibleKeys.erase(from);
        visibleKeys.insert(visibleKeys.begin() + toIndex, std::move(column));
        browse_.applyColumnSettings(visibleKeys, browse_.columnWidths());
        columns_.applyPreferences(browse_.visibleColumns(), browse_.columnWidths());
        if (saveAppliedColumns_) {
            saveAppliedColumns_(browse_.visibleColumns(), browse_.columnWidths());
        } else if (savePreferences_) {
            savePreferences_();
        }
        return true;
    }

    bool MainColumnFlowCoordinator::canHideColumn(const QString& columnKey) const {
        const auto visibleKeys = browse_.visibleColumns();
        const auto key = columnKey.toStdString();
        return key != domain::kSsaNumberColumnKey && visibleKeys.size() > 1 &&
               std::ranges::find(visibleKeys, key) != visibleKeys.end();
    }

} // namespace ssa::presentation
