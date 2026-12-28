// UiSettingsViewModel: interface settings for QML (theme, density, font size, main layout,
// details panel visibility and width, order and hidden fields of the details in the standard and
// compact views, columns of the compact one, hidden advanced filter cards, page, zoom and column
// width of the SAM browser, choices of the Analises window), read from and written to the
// preferences snapshot.
#pragma once

#include "ports/IUserPreferencesStore.h"
#include "ports/UserPreferenceDefaults.h"
#include "presentation/DetailsFieldOrderModel.h"
#include "presentation/UiDetailsPanelGeometry.h"

#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantMap>

#include <map>
#include <string>
#include <vector>

namespace ssa::presentation {

    class UiSettingsViewModel final : public QObject {
        Q_OBJECT
        Q_PROPERTY(QString theme READ theme WRITE setTheme NOTIFY themeChanged)
        Q_PROPERTY(QString resolvedTheme READ resolvedTheme NOTIFY resolvedThemeChanged)
        Q_PROPERTY(QString density READ density WRITE setDensity NOTIFY densityChanged)
        // Owner 2026-12-03 (A25): "small", "normal", "large" or "larger"; the whole family of
        // interface font sizes follows it.
        Q_PROPERTY(QString fontSize READ fontSize WRITE setFontSize NOTIFY fontSizeChanged)
        // Owner 2026-12-03: the split of the main window, "today", "a", "b" or "b2" (2026-12-04).
        Q_PROPERTY(QString mainLayout READ mainLayout WRITE setMainLayout NOTIFY mainLayoutChanged)
        Q_PROPERTY(bool detailsVisible READ detailsVisible WRITE setDetailsVisible NOTIFY
                       detailsVisibleChanged)
        // Owner 2026-12-01 (lot E): the relations diagram starts shown (collapsing it lasts only
        // for the session), above or below the tabs; "Campos" in a compact grid.
        Q_PROPERTY(bool detailsRelationsShown READ detailsRelationsShown WRITE
                       setDetailsRelationsShown NOTIFY detailsOptionsChanged)
        Q_PROPERTY(bool detailsRelationsBelow READ detailsRelationsBelow WRITE
                       setDetailsRelationsBelow NOTIFY detailsOptionsChanged)
        Q_PROPERTY(bool detailsCompactFields READ detailsCompactFields WRITE setDetailsCompactFields
                       NOTIFY detailsOptionsChanged)
        // Owner 2026-12-08 (questionnaire 11): columns of the compact "Campos" grid, 2 or 3; 0
        // lets the panel width choose. Any other value is taken as 0.
        Q_PROPERTY(int detailsCompactColumns READ detailsCompactColumns WRITE
                       setDetailsCompactColumns NOTIFY detailsOptionsChanged)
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
        // Owner 2026-12-03: "Mostrar filtros" of the Exibir menu, and the height of the bottom
        // pane (details and filters) left by a drag; 0 lets the pane follow the window.
        Q_PROPERTY(bool filtersVisible READ filtersVisible WRITE setFiltersVisible NOTIFY
                       bottomPaneOptionsChanged)
        Q_PROPERTY(int bottomPaneHeight READ bottomPaneHeight WRITE setBottomPaneHeight NOTIFY
                       bottomPaneOptionsChanged)
        // The lowest height a drag or Preferencias saves (the window bounds the highest).
        Q_PROPERTY(int minimumBottomPaneHeight READ minimumBottomPaneHeight CONSTANT)
        // Owner 2026-12-08 (items 17 and 19): the page of the SAM browser ("theme" follows the
        // theme of the program, "light" or "dark"), its zoom in percent and the share of the main
        // window the SAM column takes, 30 to 70 (owner 2026-12-10; was a width in px). Saved
        // whether changed in Preferencias or on screen (the SAM bar, the zoom keys, a drag of the
        // column).
        Q_PROPERTY(QString samPageMode READ samPageMode WRITE setSamPageMode NOTIFY
                       samBrowserOptionsChanged)
        Q_PROPERTY(int samZoomPercent READ samZoomPercent WRITE setSamZoomPercent NOTIFY
                       samBrowserOptionsChanged)
        Q_PROPERTY(int samColumnPercent READ samColumnPercent WRITE setSamColumnPercent NOTIFY
                       samBrowserOptionsChanged)
        // The limits of the two numbers, for the screens.
        Q_PROPERTY(int samMinimumZoomPercent READ samMinimumZoomPercent CONSTANT)
        Q_PROPERTY(int samMaximumZoomPercent READ samMaximumZoomPercent CONSTANT)
        Q_PROPERTY(int samDefaultZoomPercent READ samDefaultZoomPercent CONSTANT)
        Q_PROPERTY(int samMinimumColumnPercent READ samMinimumColumnPercent CONSTANT)
        Q_PROPERTY(int samMaximumColumnPercent READ samMaximumColumnPercent CONSTANT)
        Q_PROPERTY(DetailsFieldOrderModel* detailsFieldOrder READ detailsFieldOrder CONSTANT)
        // Owner 2026-12-03 (A26): the field order of the compact "Campos" grid, apart from the
        // standard one.
        Q_PROPERTY(
            DetailsFieldOrderModel* detailsCompactFieldOrder READ detailsCompactFieldOrder CONSTANT)
        // Advanced filter cards the user chose not to show, for every search tab.
        Q_PROPERTY(QStringList advancedFilterHiddenCards READ advancedFilterHiddenCards NOTIFY
                       advancedFilterHiddenCardsChanged)
        // Owner 2026-12-06: the same for the lines of the per-column filters.
        Q_PROPERTY(QStringList columnFilterHiddenColumns READ columnFilterHiddenColumns NOTIFY
                       columnFilterHiddenColumnsChanged)
        // Owner 2026-12-09 (P181 (3)): every advanced card and every per-column line in the order
        // the user chose in Preferencias, hidden ones included.
        Q_PROPERTY(QStringList advancedFilterCardOrder READ advancedFilterCardOrder NOTIFY
                       advancedFilterCardOrderChanged)
        Q_PROPERTY(
            QStringList columnFilterOrder READ columnFilterOrder NOTIFY columnFilterOrderChanged)
        // Owner 2026-12-08 (questionnaire 15): details fields unchecked in the standard list and
        // in the compact one. Assumed reading: apart from the order, so hiding a field never moves
        // it.
        Q_PROPERTY(QStringList detailsHiddenFields READ detailsHiddenFields NOTIFY
                       detailsHiddenFieldsChanged)
        Q_PROPERTY(QStringList detailsCompactHiddenFields READ detailsCompactHiddenFields NOTIFY
                       detailsCompactHiddenFieldsChanged)
        // Owner 2026-12-08 (items 18, 19): the choices of the Analises window by key of
        // ports::kAnalyticsOptions; changed in the window or in Preferencias, and saved.
        Q_PROPERTY(
            QVariantMap analyticsOptions READ analyticsOptions NOTIFY analyticsOptionsChanged)
        // Owner 2026-12-09: the themes of the user by name, each {base, colors}; a theme of the
        // program is never overwritten.
        Q_PROPERTY(QVariantMap userThemes READ userThemes NOTIFY userThemesChanged)

      public:
        explicit UiSettingsViewModel(QObject* parent = nullptr);

        [[nodiscard]] const QString& theme() const;
        void setTheme(const QString& value);
        [[nodiscard]] QString resolvedTheme() const;
        [[nodiscard]] const QString& density() const;
        void setDensity(const QString& value);
        [[nodiscard]] const QString& fontSize() const {
            return fontSize_;
        }
        void setFontSize(const QString& value);
        [[nodiscard]] const QString& mainLayout() const {
            return mainLayout_;
        }
        void setMainLayout(const QString& value);
        void setSystemTheme(const QString& value);
        [[nodiscard]] bool detailsVisible() const;
        void setDetailsVisible(bool value);
        [[nodiscard]] bool detailsRelationsShown() const {
            return detailsRelationsShown_;
        }
        void setDetailsRelationsShown(bool value) {
            updateDetailsOption(detailsRelationsShown_, value);
        }
        [[nodiscard]] bool detailsRelationsBelow() const {
            return detailsRelationsBelow_;
        }
        void setDetailsRelationsBelow(bool value) {
            updateDetailsOption(detailsRelationsBelow_, value);
        }
        [[nodiscard]] bool detailsCompactFields() const {
            return detailsCompactFields_;
        }
        void setDetailsCompactFields(bool value) {
            updateDetailsOption(detailsCompactFields_, value);
        }
        [[nodiscard]] int detailsCompactColumns() const {
            return detailsCompactColumns_;
        }
        void setDetailsCompactColumns(int value);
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
        [[nodiscard]] bool filtersVisible() const {
            return filtersVisible_;
        }
        void setFiltersVisible(bool value);
        [[nodiscard]] int bottomPaneHeight() const {
            return bottomPaneHeight_;
        }
        void setBottomPaneHeight(int value);
        [[nodiscard]] const QString& samPageMode() const {
            return samPageMode_;
        }
        void setSamPageMode(const QString& value);
        [[nodiscard]] int samZoomPercent() const {
            return samZoomPercent_;
        }
        void setSamZoomPercent(int value);
        [[nodiscard]] int samColumnPercent() const {
            return samColumnPercent_;
        }
        void setSamColumnPercent(int value);
        [[nodiscard]] static int samMinimumZoomPercent() {
            return ports::kMinSamZoomPercent;
        }
        [[nodiscard]] static int samMaximumZoomPercent() {
            return ports::kMaxSamZoomPercent;
        }
        // Owner 2026-12-09: the zoom the SAM tabs open at and go back to (Ctrl+0).
        [[nodiscard]] static int samDefaultZoomPercent() {
            return ports::kDefaultSamZoomPercent;
        }
        [[nodiscard]] static int samMinimumColumnPercent() {
            return ports::kMinSamColumnPercent;
        }
        [[nodiscard]] static int samMaximumColumnPercent() {
            return ports::kMaxSamColumnPercent;
        }
        [[nodiscard]] DetailsFieldOrderModel* detailsFieldOrder();
        [[nodiscard]] DetailsFieldOrderModel* detailsCompactFieldOrder() {
            return &detailsCompactFieldOrder_;
        }
        // Rows of detailsFieldOrder; every change is saved with the preferences. The reset brings
        // back the default order and shows every field of the list again.
        Q_INVOKABLE void moveDetailsField(int fromRow, int toRow);
        Q_INVOKABLE void includeDetailsField(int row);
        Q_INVOKABLE void resetDetailsFieldOrder();
        // The same for the rows of detailsCompactFieldOrder.
        Q_INVOKABLE void moveDetailsCompactField(int fromRow, int toRow) {
            listEdited(detailsCompactFieldOrder_.move(fromRow, toRow));
        }
        Q_INVOKABLE void includeDetailsCompactField(int row) {
            listEdited(detailsCompactFieldOrder_.include(row));
        }
        Q_INVOKABLE void resetDetailsCompactFieldOrder() {
            resetFieldList(detailsCompactFieldOrder_, detailsCompactHiddenList());
        }
        [[nodiscard]] QStringList detailsHiddenFields() const;
        [[nodiscard]] QStringList detailsCompactHiddenFields() const;
        // Unknown field keys are ignored; every change is saved with the preferences.
        Q_INVOKABLE void setDetailsFieldShown(const QString& key, bool shown);
        Q_INVOKABLE void showAllDetailsFields();
        Q_INVOKABLE void setDetailsCompactFieldShown(const QString& key, bool shown);
        Q_INVOKABLE void showAllDetailsCompactFields();
        [[nodiscard]] QStringList advancedFilterHiddenCards() const;
        // Unknown card keys are ignored; every change is saved with the preferences.
        Q_INVOKABLE void setAdvancedFilterCardShown(const QString& key, bool shown);
        Q_INVOKABLE void showAllAdvancedFilterCards();
        [[nodiscard]] QStringList columnFilterHiddenColumns() const;
        // Unknown column keys are ignored; every change is saved with the preferences.
        Q_INVOKABLE void setColumnFilterShown(const QString& key, bool shown);
        Q_INVOKABLE void showAllColumnFilters();
        [[nodiscard]] QStringList advancedFilterCardOrder() const;
        [[nodiscard]] QStringList columnFilterOrder() const;
        // Puts the card fromKey where toKey is, as the arrows and the drag of the Tabela list do;
        // an unknown key changes nothing. Every change is saved with the preferences.
        Q_INVOKABLE void moveAdvancedFilterCard(const QString& fromKey, const QString& toKey);
        Q_INVOKABLE void moveColumnFilter(const QString& fromKey, const QString& toKey);
        // "Restaurar padrao": the default order and every card (or line) shown again.
        Q_INVOKABLE void resetAdvancedFilterCards();
        Q_INVOKABLE void resetColumnFilters();
        [[nodiscard]] QVariantMap analyticsOptions() const;
        // An unknown key changes nothing; a value out of the option's range sets its default.
        // Every change is saved with the preferences.
        Q_INVOKABLE void setAnalyticsOption(const QString& key, int value);
        [[nodiscard]] QVariantMap userThemes() const;
        // Saves the colors ("#rrggbb" by palette key) as a theme of the user over the theme base
        // (a theme of the program, or of the user, whose base and colors it then keeps) and puts
        // it on screen. Returns "" when saved, or the reason for the screen.
        Q_INVOKABLE QString saveUserTheme(const QString& name, const QString& base,
                                          const QVariantMap& colors);
        // Owner 2026-12-20 (P157 (9)): a theme of the user gets a new name, or goes; the theme on
        // screen follows it (renamed: the new name; deleted: its base). Returns "" when done, or
        // the reason for the screen.
        Q_INVOKABLE QString renameUserTheme(const QString& name, const QString& newName);
        Q_INVOKABLE QString deleteUserTheme(const QString& name);
        // "Recuperar de arquivo" (review 2026-12-24): adds the themes that are missing here; one
        // with the same name stays as it is. Returns the names over ports::kMaxUserThemes. Saves
        // nothing: the caller saves the options it recovers.
        [[nodiscard]] QStringList
        addUserThemes(const std::map<std::string, ports::UserThemeSnapshot>& themes);
        [[nodiscard]] static int minimumBottomPaneHeight() {
            return ports::kMinBottomPaneHeight;
        }

        void applyPreferences(const ports::UserPreferencesSnapshot& snapshot);
        void writePreferences(ports::UserPreferencesSnapshot& snapshot) const;

      signals:
        void themeChanged();
        void resolvedThemeChanged();
        void densityChanged();
        void fontSizeChanged();
        void mainLayoutChanged();
        void detailsVisibleChanged();
        void detailsOptionsChanged();
        void detailsPanelWidthChanged();
        void detailsPanelWidthPercentChanged();
        void bottomPaneOptionsChanged();
        void samBrowserOptionsChanged();
        void advancedFilterHiddenCardsChanged();
        void columnFilterHiddenColumnsChanged();
        void advancedFilterCardOrderChanged();
        void columnFilterOrderChanged();
        void detailsHiddenFieldsChanged();
        void detailsCompactHiddenFieldsChanged();
        void analyticsOptionsChanged();
        void userThemesChanged();
        // A theme of the user was saved: written at once, also while Preferencias is open.
        void userThemeSaved();
        // A theme of the user was renamed (to: the new name) or deleted (to: its base); written
        // at once, as a save.
        void userThemeReplaced(const QString& from, const QString& to);
        void settingsChanged();
        void detailsWidthLayoutChanged();
        void preferencesSaveRequested();

      private:
        [[nodiscard]] details_layout::DetailsPanelGeometry detailsLayoutGeometry() const;
        bool applyThemeValue(const QString& value);
        bool applyDensityValue(const QString& value);
        // Font size and main layout: the value replaces the field when accepted and different.
        static bool applyChoiceValue(QString& field, const QString& value, bool accepted);
        bool applyDetailsPanelWidthValue(int value);
        bool applyDetailsPanelWidthPercentValue(int value);
        [[nodiscard]] int windowShareOf(int width) const;
        void emitDetailsWidthLayoutChanged();
        void schedulePreferencesSave();
        void updateDetailsOption(bool& option, bool value);
        void bottomPaneOptionEdited();
        void samBrowserOptionEdited();
        // A details or filter list changed (or not): saves and tells the screen.
        void listEdited(bool changed);
        // A list of keys - the hidden ones (advanced cards, column lines, details fields of the
        // standard list and of the compact one) or the order of the cards and of the column
        // lines: the field, the catalog normalization and the change signal.
        struct KeyList {
            std::vector<std::string>& field;
            std::vector<std::string> (*normalize)(const std::vector<std::string>&);
            void (UiSettingsViewModel::*changed)();
        };
        [[nodiscard]] KeyList advancedHiddenList();
        [[nodiscard]] KeyList columnHiddenList();
        [[nodiscard]] KeyList detailsHiddenList();
        [[nodiscard]] KeyList detailsCompactHiddenList();
        [[nodiscard]] KeyList advancedOrderList();
        [[nodiscard]] KeyList columnOrderList();
        // "Restaurar padrao" of one details list: the default order and no hidden field.
        void resetFieldList(DetailsFieldOrderModel& order, const KeyList& hidden);
        // "Restaurar padrao" of one filter list: the default order and no hidden key.
        void resetFilterList(const KeyList& order, const KeyList& hidden);
        [[nodiscard]] static std::vector<std::string> withKeyShown(std::vector<std::string> hidden,
                                                                   const QString& key, bool shown);
        // The order with fromKey moved to the place of toKey; unchanged when either is unknown.
        [[nodiscard]] static std::vector<std::string>
        withKeyMoved(std::vector<std::string> order, const QString& fromKey, const QString& toKey);
        // True when the normalized keys differ from the field (which then takes them).
        bool applyKeyList(const KeyList& list, const std::vector<std::string>& keys);
        void saveKeyList(const KeyList& list, const std::vector<std::string>& keys);

        DetailsFieldOrderModel detailsFieldOrder_;
        DetailsFieldOrderModel detailsCompactFieldOrder_;
        std::vector<std::string> advancedFilterHiddenCards_;
        std::vector<std::string> columnFilterHiddenColumns_;
        std::vector<std::string> advancedFilterCardOrder_{
            domain::ColumnCatalog::normalizedAdvancedFilterCardOrder({})};
        std::vector<std::string> columnFilterOrder_{
            domain::ColumnCatalog::normalizedColumnFilterOrder({})};
        std::vector<std::string> detailsHiddenFields_;
        std::vector<std::string> detailsCompactHiddenFields_;
        QString theme_ = "ssa-dark";
        QString systemTheme_ = "light";
        QString density_ = "compact";
        QString fontSize_ = "normal";
        QString mainLayout_ = "a";
        bool detailsVisible_ = true;
        bool detailsRelationsShown_ = true;
        bool detailsRelationsBelow_ = false;
        bool detailsCompactFields_ = false;
        int detailsCompactColumns_ = 0;
        int detailsPanelWidth_ = ports::kDefaultDetailsPanelWidth;
        int detailsPanelWidthPercent_ = 0;
        bool filtersVisible_ = true;
        int bottomPaneHeight_ = 0;
        QString samPageMode_ = "theme";
        int samZoomPercent_ = ports::kDefaultSamZoomPercent;
        int samColumnPercent_ = ports::kDefaultSamColumnPercent;
        std::map<std::string, int> analyticsOptions_{ports::defaultAnalyticsOptions()};
        std::map<std::string, ports::UserThemeSnapshot> userThemes_;
        int detailsViewportWidth_ = 1280;
        QTimer preferencesSaveDebounce_;
    };

} // namespace ssa::presentation
