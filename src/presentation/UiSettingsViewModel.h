// UiSettingsViewModel: interface settings for QML (theme, density, details panel visibility and
// width, order of the details fields, hidden advanced filter cards), read from and written to
// the preferences snapshot.
#pragma once

#include "ports/IUserPreferencesStore.h"
#include "ports/UserPreferenceDefaults.h"
#include "presentation/DetailsFieldOrderModel.h"
#include "presentation/UiDetailsPanelGeometry.h"

#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>

#include <string>
#include <vector>

namespace ssa::presentation {

    class UiSettingsViewModel final : public QObject {
        Q_OBJECT
        Q_PROPERTY(QString theme READ theme WRITE setTheme NOTIFY themeChanged)
        Q_PROPERTY(QString resolvedTheme READ resolvedTheme NOTIFY resolvedThemeChanged)
        Q_PROPERTY(QString density READ density WRITE setDensity NOTIFY densityChanged)
        Q_PROPERTY(bool detailsVisible READ detailsVisible WRITE setDetailsVisible NOTIFY
                       detailsVisibleChanged)
        Q_PROPERTY(int detailsPanelWidth READ detailsPanelWidth WRITE setDetailsPanelWidth NOTIFY
                       detailsPanelWidthChanged)
        // Share of the window for the details (1..50); 0 keeps the fixed detailsPanelWidth.
        Q_PROPERTY(int detailsPanelWidthPercent READ detailsPanelWidthPercent WRITE
                       setDetailsPanelWidthPercent NOTIFY detailsPanelWidthPercentChanged)
        // Turning it on keeps the current width as a share of the window; off keeps the fixed one.
        Q_PROPERTY(bool detailsWidthFollowsWindow READ detailsWidthFollowsWindow WRITE
                       setDetailsWidthFollowsWindow NOTIFY detailsPanelWidthPercentChanged)
        Q_PROPERTY(int detailsMaximumWidthPercent READ detailsMaximumWidthPercent CONSTANT)
        // Share of the window the details take now (rounded percent), in either mode.
        Q_PROPERTY(int detailsWidthShare READ detailsWidthShare NOTIFY detailsWidthLayoutChanged)
        // Runtime-only input that tracks the main window width for responsive layout.
        // Not persisted in user preferences.
        Q_PROPERTY(int detailsViewportWidth READ detailsViewportWidth WRITE setDetailsViewportWidth
                       NOTIFY detailsWidthLayoutChanged)
        Q_PROPERTY(
            int detailsMinimumWidth READ detailsMinimumWidth NOTIFY detailsWidthLayoutChanged)
        Q_PROPERTY(
            int detailsPreferredWidth READ detailsPreferredWidth NOTIFY detailsWidthLayoutChanged)
        Q_PROPERTY(
            int detailsMaximumWidth READ detailsMaximumWidth NOTIFY detailsWidthLayoutChanged)
        Q_PROPERTY(DetailsFieldOrderModel* detailsFieldOrder READ detailsFieldOrder CONSTANT)
        // Advanced filter cards the user chose not to show, for every search tab.
        Q_PROPERTY(QStringList advancedFilterHiddenCards READ advancedFilterHiddenCards NOTIFY
                       advancedFilterHiddenCardsChanged)

      public:
        explicit UiSettingsViewModel(QObject* parent = nullptr);

        [[nodiscard]] QString theme() const;
        void setTheme(const QString& value);
        [[nodiscard]] QString resolvedTheme() const;
        [[nodiscard]] QString density() const;
        void setDensity(const QString& value);
        void setSystemTheme(const QString& theme);
        [[nodiscard]] bool detailsVisible() const;
        void setDetailsVisible(bool value);
        [[nodiscard]] int detailsPanelWidth() const;
        void setDetailsPanelWidth(int value);
        [[nodiscard]] int detailsPanelWidthPercent() const;
        void setDetailsPanelWidthPercent(int value);
        [[nodiscard]] bool detailsWidthFollowsWindow() const;
        void setDetailsWidthFollowsWindow(bool follow);
        [[nodiscard]] static int detailsMaximumWidthPercent();
        [[nodiscard]] int detailsWidthShare() const;
        [[nodiscard]] int detailsViewportWidth() const;
        void setDetailsViewportWidth(int value);
        [[nodiscard]] int detailsMinimumWidth() const;
        [[nodiscard]] int detailsPreferredWidth() const;
        [[nodiscard]] int detailsMaximumWidth() const;
        [[nodiscard]] DetailsFieldOrderModel* detailsFieldOrder();
        // Rows of detailsFieldOrder; every change is saved with the preferences.
        Q_INVOKABLE void moveDetailsField(int fromRow, int toRow);
        Q_INVOKABLE void includeDetailsField(int row);
        Q_INVOKABLE void resetDetailsFieldOrder();
        [[nodiscard]] QStringList advancedFilterHiddenCards() const;
        // Unknown card keys are ignored; every change is saved with the preferences.
        Q_INVOKABLE void setAdvancedFilterCardShown(const QString& key, bool shown);
        Q_INVOKABLE void showAllAdvancedFilterCards();

        void applyPreferences(const ports::UserPreferencesSnapshot& snapshot);
        void writePreferences(ports::UserPreferencesSnapshot& snapshot) const;

      signals:
        void themeChanged();
        void resolvedThemeChanged();
        void densityChanged();
        void detailsVisibleChanged();
        void detailsPanelWidthChanged();
        void detailsPanelWidthPercentChanged();
        void advancedFilterHiddenCardsChanged();
        void settingsChanged();
        void detailsWidthLayoutChanged();
        void preferencesSaveRequested();

      private:
        [[nodiscard]] details_layout::DetailsPanelGeometry detailsLayoutGeometry() const;
        bool applyThemeValue(const QString& value);
        bool applyDensityValue(const QString& value);
        bool applyDetailsPanelWidthValue(int value);
        bool applyDetailsPanelWidthPercentValue(int value);
        [[nodiscard]] int windowShareOf(int width) const;
        void emitDetailsWidthLayoutChanged();
        void schedulePreferencesSave();
        void detailsFieldOrderEdited(bool changed);
        bool applyAdvancedFilterHiddenCards(const std::vector<std::string>& keys);
        void saveAdvancedFilterHiddenCards(const std::vector<std::string>& keys);

        DetailsFieldOrderModel detailsFieldOrder_;
        std::vector<std::string> advancedFilterHiddenCards_;
        QString theme_ = "ssa-dark";
        QString systemTheme_ = "light";
        QString density_ = "compact";
        bool detailsVisible_ = true;
        int detailsPanelWidth_ = ports::kDefaultDetailsPanelWidth;
        int detailsPanelWidthPercent_ = 0;
        int detailsViewportWidth_ = 1280;
        QTimer preferencesSaveDebounce_;
    };

} // namespace ssa::presentation
