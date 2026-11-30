// MainColumnFlowCoordinator: applies, resets or discards the column settings and the direct
// column actions (width, visibility, order) on a browse view, then saves the preferences.
#pragma once

#include <QObject>
#include <QString>

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace ssa::presentation {

    class BrowseViewModel;
    class ColumnSettingsModel;

    class MainColumnFlowCoordinator final : public QObject {
        Q_OBJECT

      public:
        using SaveTrigger = std::function<void()>;
        using SaveAppliedColumnsTrigger =
            std::function<void(std::vector<std::string>, std::map<std::string, int>)>;

        MainColumnFlowCoordinator(BrowseViewModel& browse, ColumnSettingsModel& columns,
                                  SaveTrigger savePreferences,
                                  SaveAppliedColumnsTrigger saveAppliedColumns,
                                  QObject* parent = nullptr);
        [[nodiscard]] Q_INVOKABLE bool canHideColumn(const QString& columnKey) const;

      public slots:
        void applyColumnSettings();
        void resetColumnSettings();
        void discardColumnSettings();
        [[nodiscard]] bool setColumnWidthAndApply(const QString& columnKey, int width);
        [[nodiscard]] bool setColumnVisibleAndApply(const QString& columnKey, bool visible);
        [[nodiscard]] bool moveVisibleColumnAndApply(int fromIndex, int toIndex);

      private:
        BrowseViewModel& browse_;
        ColumnSettingsModel& columns_;
        SaveTrigger savePreferences_;
        SaveAppliedColumnsTrigger saveAppliedColumns_;
    };

} // namespace ssa::presentation
