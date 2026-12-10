// Implementation of UiSettingsViewModel: setting validation, details width layout and preferences.
#include "presentation/UiSettingsViewModel.h"

#include "domain/ColumnCatalog.h"

#include <algorithm>
#include <utility>

namespace ssa::presentation {

    UiSettingsViewModel::UiSettingsViewModel(QObject* parent)
        : QObject(parent), detailsFieldOrder_(this), detailsCompactFieldOrder_(this) {
        emitDetailsWidthLayoutChanged();
        preferencesSaveDebounce_.setSingleShot(true);
        preferencesSaveDebounce_.setInterval(250);
        connect(&preferencesSaveDebounce_, &QTimer::timeout, this,
                &UiSettingsViewModel::preferencesSaveRequested);
    }

    QString UiSettingsViewModel::theme() const {
        return theme_;
    }

    void UiSettingsViewModel::setTheme(const QString& value) {
        if (!applyThemeValue(value)) {
            return;
        }
        emit themeChanged();
        emit resolvedThemeChanged();
        schedulePreferencesSave();
        emit settingsChanged();
    }

    QString UiSettingsViewModel::resolvedTheme() const {
        if (theme_ != "system") {
            return theme_;
        }
        return systemTheme_;
    }

    void UiSettingsViewModel::setSystemTheme(const QString& theme) {
        if (systemTheme_ == theme) {
            return;
        }
        systemTheme_ = theme;
        if (theme_ == "system") {
            emit resolvedThemeChanged();
        }
    }

    QString UiSettingsViewModel::density() const {
        return density_;
    }

    void UiSettingsViewModel::setDensity(const QString& value) {
        if (!applyDensityValue(value)) {
            return;
        }
        emit densityChanged();
        schedulePreferencesSave();
        emit settingsChanged();
    }

    void UiSettingsViewModel::setFontSize(const QString& value) {
        if (!applyChoiceValue(fontSize_, value, ports::isFontSizeValid(value.toStdString()))) {
            return;
        }
        emit fontSizeChanged();
        schedulePreferencesSave();
        emit settingsChanged();
    }

    void UiSettingsViewModel::setMainLayout(const QString& value) {
        if (!applyChoiceValue(mainLayout_, value, ports::isMainLayoutValid(value.toStdString()))) {
            return;
        }
        emit mainLayoutChanged();
        schedulePreferencesSave();
        emit settingsChanged();
    }

    bool UiSettingsViewModel::detailsVisible() const {
        return detailsVisible_;
    }

    void UiSettingsViewModel::setDetailsVisible(const bool value) {
        if (detailsVisible_ == value) {
            return;
        }
        detailsVisible_ = value;
        emit detailsVisibleChanged();
        schedulePreferencesSave();
        emit settingsChanged();
    }

    void UiSettingsViewModel::updateDetailsOption(bool& option, const bool value) {
        if (option == value) {
            return;
        }
        option = value;
        emit detailsOptionsChanged();
        schedulePreferencesSave();
        emit settingsChanged();
    }

    void UiSettingsViewModel::setDetailsCompactColumns(const int value) {
        const int columns = ports::normalizedDetailsCompactColumns(value);
        if (detailsCompactColumns_ == columns) {
            return;
        }
        detailsCompactColumns_ = columns;
        emit detailsOptionsChanged();
        schedulePreferencesSave();
        emit settingsChanged();
    }

    void UiSettingsViewModel::setFiltersVisible(const bool value) {
        if (filtersVisible_ == value) {
            return;
        }
        filtersVisible_ = value;
        bottomPaneOptionEdited();
    }

    void UiSettingsViewModel::setBottomPaneHeight(const int value) {
        const int bounded = ports::clampBottomPaneHeight(value);
        if (bottomPaneHeight_ == bounded) {
            return;
        }
        bottomPaneHeight_ = bounded;
        bottomPaneOptionEdited();
    }

    void UiSettingsViewModel::bottomPaneOptionEdited() {
        emit bottomPaneOptionsChanged();
        schedulePreferencesSave();
        emit settingsChanged();
    }

    void UiSettingsViewModel::setSamPageMode(const QString& value) {
        if (applyChoiceValue(samPageMode_, value, ports::isSamPageModeValid(value.toStdString()))) {
            samBrowserOptionEdited();
        }
    }

    void UiSettingsViewModel::setSamZoomPercent(const int value) {
        const int bounded = ports::clampSamZoomPercent(value);
        if (samZoomPercent_ == bounded) {
            return;
        }
        samZoomPercent_ = bounded;
        samBrowserOptionEdited();
    }

    QVariantMap UiSettingsViewModel::analyticsOptions() const {
        QVariantMap options;
        for (const auto& [key, value] : analyticsOptions_) {
            options.insert(QString::fromStdString(key), value);
        }
        return options;
    }

    void UiSettingsViewModel::setAnalyticsOption(const QString& key, const int value) {
        const auto* option = ports::findAnalyticsOption(key.toStdString());
        if (option == nullptr) {
            return;
        }
        auto& stored = analyticsOptions_[std::string{option->key}];
        const int kept = ports::analyticsOptionValue(*option, value);
        if (stored == kept) {
            return;
        }
        stored = kept;
        emit analyticsOptionsChanged();
        schedulePreferencesSave();
        emit settingsChanged();
    }

    QVariantMap UiSettingsViewModel::userThemes() const {
        QVariantMap themes;
        for (const auto& [name, theme] : userThemes_) {
            QVariantMap colors;
            for (const auto& [key, value] : theme.colors) {
                colors.insert(QString::fromStdString(key), QString::fromStdString(value));
            }
            themes.insert(QString::fromStdString(name),
                          QVariantMap{{QStringLiteral("base"), QString::fromStdString(theme.base)},
                                      {QStringLiteral("colors"), colors}});
        }
        return themes;
    }

    QString UiSettingsViewModel::saveUserTheme(const QString& name, const QString& base,
                                               const QVariantMap& colors) {
        const auto themeName = name.trimmed().toStdString();
        if (themeName.empty()) {
            return QStringLiteral("Digite um nome para o tema.");
        }
        if (ports::isThemeValid(themeName)) {
            // UTF-8 escapes: MSVC reads the source without /utf-8.
            return QString::fromUtf8("Esse nome \xC3\xA9 de um tema do programa: escolha outro.");
        }
        if (!ports::isUserThemeNameValid(themeName)) {
            return QStringLiteral("Nome longo demais.");
        }
        if (!userThemes_.contains(themeName) && userThemes_.size() >= ports::kMaxUserThemes) {
            return QString::fromUtf8("J\xC3\xA1 h\xC3\xA1 %1 temas seus.")
                .arg(ports::kMaxUserThemes);
        }
        // A theme of the user as base: the new one starts from its base and colors.
        ports::UserThemeSnapshot theme;
        if (const auto from = userThemes_.find(base.toStdString()); from != userThemes_.end()) {
            theme = from->second;
        } else if (ports::isUserThemeBaseValid(base.toStdString())) {
            theme.base = base.toStdString();
        } else {
            return QStringLiteral("Tema de origem desconhecido: %1.").arg(base);
        }
        for (auto color = colors.begin(); color != colors.end(); ++color) {
            const auto key = color.key().toStdString();
            const auto value = color.value().toString().toLower().toStdString();
            if (!ports::isThemeColorKey(key) || !ports::isHexColor(value)) {
                return QString::fromUtf8("Cor inv\xC3\xA1lida em %1: use #rrggbb.")
                    .arg(color.key());
            }
            theme.colors[key] = value;
        }
        userThemes_[themeName] = std::move(theme);
        emit userThemesChanged();
        if (applyThemeValue(QString::fromStdString(themeName))) {
            emit themeChanged();
            emit resolvedThemeChanged();
        }
        emit settingsChanged();
        emit userThemeSaved();
        return {};
    }

    void UiSettingsViewModel::setSamColumnWidth(const int value) {
        // A step down from the narrowest column is 0, half of the window; a step up from 0 is
        // the narrowest column (the box of Preferencias walks both ways). A small width typed
        // over a wider one is the narrowest column, not half of the window.
        const bool belowNarrowest = value > 0 && value < ports::kMinSamColumnWidth;
        const int bounded = belowNarrowest && samColumnWidth_ == ports::kMinSamColumnWidth
                                ? 0
                                : ports::clampSamColumnWidth(value);
        if (samColumnWidth_ == bounded) {
            return;
        }
        samColumnWidth_ = bounded;
        samBrowserOptionEdited();
    }

    void UiSettingsViewModel::samBrowserOptionEdited() {
        emit samBrowserOptionsChanged();
        schedulePreferencesSave();
        emit settingsChanged();
    }

    int UiSettingsViewModel::detailsPanelWidth() const {
        return detailsPanelWidth_;
    }

    void UiSettingsViewModel::setDetailsPanelWidth(const int value) {
        const bool widthChanged = applyDetailsPanelWidthValue(value);
        // While the details follow the window, a dragged or typed width becomes the new share.
        const bool percentChanged =
            detailsPanelWidthPercent_ > 0 &&
            applyDetailsPanelWidthPercentValue(windowShareOf(detailsPanelWidth_));
        if (!widthChanged && !percentChanged) {
            return;
        }
        if (widthChanged) {
            emit detailsPanelWidthChanged();
        }
        if (percentChanged) {
            emit detailsPanelWidthPercentChanged();
        }
        emitDetailsWidthLayoutChanged();
        schedulePreferencesSave();
        emit settingsChanged();
    }

    int UiSettingsViewModel::detailsPanelWidthPercent() const {
        return detailsPanelWidthPercent_;
    }

    void UiSettingsViewModel::setDetailsPanelWidthPercent(const int value) {
        if (!applyDetailsPanelWidthPercentValue(value)) {
            return;
        }
        emit detailsPanelWidthPercentChanged();
        emitDetailsWidthLayoutChanged();
        schedulePreferencesSave();
        emit settingsChanged();
    }

    bool UiSettingsViewModel::detailsWidthFollowsWindow() const {
        return detailsPanelWidthPercent_ > 0;
    }

    void UiSettingsViewModel::setDetailsWidthFollowsWindow(const bool follow) {
        if (follow != detailsWidthFollowsWindow()) {
            setDetailsPanelWidthPercent(follow ? detailsWidthShare() : 0);
        }
    }

    int UiSettingsViewModel::detailsMaximumWidthPercent() {
        return ports::kMaxDetailsPanelWidthPercent;
    }

    int UiSettingsViewModel::detailsWidthShare() const {
        return windowShareOf(detailsPreferredWidth());
    }

    int UiSettingsViewModel::detailsViewportWidth() const {
        return detailsViewportWidth_;
    }

    void UiSettingsViewModel::setDetailsViewportWidth(const int value) {
        const int normalizedWidth = value > 0 ? value : 1;
        if (detailsViewportWidth_ == normalizedWidth) {
            return;
        }
        detailsViewportWidth_ = normalizedWidth;
        emitDetailsWidthLayoutChanged();
    }

    int UiSettingsViewModel::detailsMinimumWidth() const {
        return detailsLayoutGeometry().minimumWidth;
    }

    int UiSettingsViewModel::detailsPreferredWidth() const {
        return detailsLayoutGeometry().preferredWidth;
    }

    int UiSettingsViewModel::detailsMaximumWidth() const {
        return detailsLayoutGeometry().maximumWidth;
    }

    DetailsFieldOrderModel* UiSettingsViewModel::detailsFieldOrder() {
        return &detailsFieldOrder_;
    }

    void UiSettingsViewModel::moveDetailsField(const int fromRow, const int toRow) {
        detailsFieldOrderEdited(detailsFieldOrder_.move(fromRow, toRow));
    }

    void UiSettingsViewModel::includeDetailsField(const int row) {
        detailsFieldOrderEdited(detailsFieldOrder_.include(row));
    }

    void UiSettingsViewModel::resetDetailsFieldOrder() {
        resetFieldList(detailsFieldOrder_, detailsHiddenList());
    }

    // Claude choice 2026-12-08, not asked to the owner: "Restaurar padrao" also shows every
    // hidden field again (questionnaire 2 asks it).
    void UiSettingsViewModel::resetFieldList(DetailsFieldOrderModel& order,
                                             const HiddenKeyList hidden) {
        const bool orderChanged = order.setOrder({});
        const bool hiddenChanged = applyHiddenKeys(hidden, {});
        detailsFieldOrderEdited(orderChanged || hiddenChanged);
    }

    void UiSettingsViewModel::detailsFieldOrderEdited(const bool changed) {
        if (!changed) {
            return;
        }
        schedulePreferencesSave();
        emit settingsChanged();
    }

    QStringList UiSettingsViewModel::advancedFilterHiddenCards() const {
        return toStringList(advancedFilterHiddenCards_);
    }

    void UiSettingsViewModel::setAdvancedFilterCardShown(const QString& key, const bool shown) {
        saveHiddenKeys(advancedHiddenList(), withKeyShown(advancedFilterHiddenCards_, key, shown));
    }

    void UiSettingsViewModel::showAllAdvancedFilterCards() {
        saveHiddenKeys(advancedHiddenList(), {});
    }

    QStringList UiSettingsViewModel::columnFilterHiddenColumns() const {
        return toStringList(columnFilterHiddenColumns_);
    }

    void UiSettingsViewModel::setColumnFilterShown(const QString& key, const bool shown) {
        saveHiddenKeys(columnHiddenList(), withKeyShown(columnFilterHiddenColumns_, key, shown));
    }

    void UiSettingsViewModel::showAllColumnFilters() {
        saveHiddenKeys(columnHiddenList(), {});
    }

    QStringList UiSettingsViewModel::detailsHiddenFields() const {
        return toStringList(detailsHiddenFields_);
    }

    QStringList UiSettingsViewModel::detailsCompactHiddenFields() const {
        return toStringList(detailsCompactHiddenFields_);
    }

    void UiSettingsViewModel::setDetailsFieldShown(const QString& key, const bool shown) {
        saveHiddenKeys(detailsHiddenList(), withKeyShown(detailsHiddenFields_, key, shown));
    }

    void UiSettingsViewModel::showAllDetailsFields() {
        saveHiddenKeys(detailsHiddenList(), {});
    }

    void UiSettingsViewModel::setDetailsCompactFieldShown(const QString& key, const bool shown) {
        saveHiddenKeys(detailsCompactHiddenList(),
                       withKeyShown(detailsCompactHiddenFields_, key, shown));
    }

    void UiSettingsViewModel::showAllDetailsCompactFields() {
        saveHiddenKeys(detailsCompactHiddenList(), {});
    }

    QStringList UiSettingsViewModel::toStringList(const std::vector<std::string>& keys) {
        QStringList list;
        for (const auto& key : keys) {
            list.push_back(QString::fromStdString(key));
        }
        return list;
    }

    std::vector<std::string> UiSettingsViewModel::withKeyShown(std::vector<std::string> hidden,
                                                               const QString& key,
                                                               const bool shown) {
        std::erase(hidden, key.toStdString());
        if (!shown) {
            hidden.push_back(key.toStdString());
        }
        return hidden;
    }

    UiSettingsViewModel::HiddenKeyList UiSettingsViewModel::advancedHiddenList() {
        return {advancedFilterHiddenCards_,
                &domain::ColumnCatalog::normalizedHiddenAdvancedFilterCards,
                &UiSettingsViewModel::advancedFilterHiddenCardsChanged};
    }

    UiSettingsViewModel::HiddenKeyList UiSettingsViewModel::columnHiddenList() {
        return {columnFilterHiddenColumns_, &domain::ColumnCatalog::normalizedHiddenColumnFilters,
                &UiSettingsViewModel::columnFilterHiddenColumnsChanged};
    }

    UiSettingsViewModel::HiddenKeyList UiSettingsViewModel::detailsHiddenList() {
        return {detailsHiddenFields_, &domain::ColumnCatalog::normalizedHiddenDetailsFields,
                &UiSettingsViewModel::detailsHiddenFieldsChanged};
    }

    UiSettingsViewModel::HiddenKeyList UiSettingsViewModel::detailsCompactHiddenList() {
        return {detailsCompactHiddenFields_, &domain::ColumnCatalog::normalizedHiddenDetailsFields,
                &UiSettingsViewModel::detailsCompactHiddenFieldsChanged};
    }

    bool UiSettingsViewModel::applyHiddenKeys(const HiddenKeyList list,
                                              const std::vector<std::string>& keys) {
        auto normalized = list.normalize(keys);
        if (normalized == list.field) {
            return false;
        }
        list.field = std::move(normalized);
        emit(this->*list.changed)();
        return true;
    }

    void UiSettingsViewModel::saveHiddenKeys(const HiddenKeyList list,
                                             const std::vector<std::string>& keys) {
        if (!applyHiddenKeys(list, keys)) {
            return;
        }
        schedulePreferencesSave();
        emit settingsChanged();
    }

    void UiSettingsViewModel::applyPreferences(const ports::UserPreferencesSnapshot& snapshot) {
        detailsFieldOrder_.setOrder(snapshot.detailsFieldOrder);
        detailsCompactFieldOrder_.setOrder(snapshot.detailsCompactFieldOrder);
        applyHiddenKeys(advancedHiddenList(), snapshot.advancedFilterHiddenCards);
        applyHiddenKeys(columnHiddenList(), snapshot.columnFilterHiddenColumns);
        applyHiddenKeys(detailsHiddenList(), snapshot.detailsHiddenFields);
        applyHiddenKeys(detailsCompactHiddenList(), snapshot.detailsCompactHiddenFields);
        // Before the theme: the theme may be one of them.
        userThemes_ = snapshot.userThemes;
        const QString theme = QString::fromStdString(snapshot.theme);
        const bool themeWasUpdated = applyThemeValue(theme);
        const QString density = QString::fromStdString(snapshot.density);
        const bool densityWasUpdated = applyDensityValue(density);
        const bool fontSizeWasUpdated =
            applyChoiceValue(fontSize_, QString::fromStdString(snapshot.fontSize),
                             ports::isFontSizeValid(snapshot.fontSize));
        const bool mainLayoutWasUpdated =
            applyChoiceValue(mainLayout_, QString::fromStdString(snapshot.mainLayout),
                             ports::isMainLayoutValid(snapshot.mainLayout));
        detailsVisible_ = snapshot.detailsVisible;
        detailsRelationsShown_ = snapshot.detailsRelationsShown;
        detailsRelationsBelow_ = snapshot.detailsRelationsBelow;
        detailsCompactFields_ = snapshot.detailsCompactFields;
        detailsCompactColumns_ =
            ports::normalizedDetailsCompactColumns(snapshot.detailsCompactColumns);
        applyDetailsPanelWidthValue(snapshot.detailsPanelWidth);
        applyDetailsPanelWidthPercentValue(snapshot.detailsPanelWidthPercent);
        filtersVisible_ = snapshot.filtersVisible;
        bottomPaneHeight_ = ports::clampBottomPaneHeight(snapshot.bottomPaneHeight);
        applyChoiceValue(samPageMode_, QString::fromStdString(snapshot.samPageMode),
                         ports::isSamPageModeValid(snapshot.samPageMode));
        samZoomPercent_ = ports::clampSamZoomPercent(snapshot.samZoomPercent);
        samColumnWidth_ = ports::clampSamColumnWidth(snapshot.samColumnWidth);
        for (const auto& option : ports::kAnalyticsOptions) {
            const auto value = snapshot.analyticsOptions.find(std::string{option.key});
            analyticsOptions_[std::string{option.key}] =
                value == snapshot.analyticsOptions.end()
                    ? option.defaultValue
                    : ports::analyticsOptionValue(option, value->second);
        }
        emitDetailsWidthLayoutChanged();
        if (themeWasUpdated) {
            emit themeChanged();
            emit resolvedThemeChanged();
        }
        if (densityWasUpdated) {
            emit densityChanged();
        }
        if (fontSizeWasUpdated) {
            emit fontSizeChanged();
        }
        if (mainLayoutWasUpdated) {
            emit mainLayoutChanged();
        }
        emit detailsVisibleChanged();
        emit detailsOptionsChanged();
        emit detailsPanelWidthChanged();
        emit detailsPanelWidthPercentChanged();
        emit bottomPaneOptionsChanged();
        emit samBrowserOptionsChanged();
        emit analyticsOptionsChanged();
        emit userThemesChanged();
        emit settingsChanged();
    }

    void UiSettingsViewModel::writePreferences(ports::UserPreferencesSnapshot& snapshot) const {
        snapshot.theme = theme_.toStdString();
        snapshot.density = density_.toStdString();
        snapshot.fontSize = fontSize_.toStdString();
        snapshot.mainLayout = mainLayout_.toStdString();
        snapshot.detailsVisible = detailsVisible_;
        snapshot.detailsRelationsShown = detailsRelationsShown_;
        snapshot.detailsRelationsBelow = detailsRelationsBelow_;
        snapshot.detailsCompactFields = detailsCompactFields_;
        snapshot.detailsCompactColumns = detailsCompactColumns_;
        snapshot.detailsPanelWidth = detailsPanelWidth_;
        snapshot.detailsPanelWidthPercent = detailsPanelWidthPercent_;
        snapshot.filtersVisible = filtersVisible_;
        snapshot.bottomPaneHeight = bottomPaneHeight_;
        snapshot.samPageMode = samPageMode_.toStdString();
        snapshot.samZoomPercent = samZoomPercent_;
        snapshot.samColumnWidth = samColumnWidth_;
        snapshot.analyticsOptions = analyticsOptions_;
        snapshot.userThemes = userThemes_;
        snapshot.detailsFieldOrder = detailsFieldOrder_.order();
        snapshot.detailsCompactFieldOrder = detailsCompactFieldOrder_.order();
        snapshot.advancedFilterHiddenCards = advancedFilterHiddenCards_;
        snapshot.columnFilterHiddenColumns = columnFilterHiddenColumns_;
        snapshot.detailsHiddenFields = detailsHiddenFields_;
        snapshot.detailsCompactHiddenFields = detailsCompactHiddenFields_;
    }

    details_layout::DetailsPanelGeometry UiSettingsViewModel::detailsLayoutGeometry() const {
        return details_layout::computeDetailsPanelGeometry(
            detailsViewportWidth_, detailsPanelWidth_, detailsPanelWidthPercent_);
    }

    void UiSettingsViewModel::emitDetailsWidthLayoutChanged() {
        emit detailsWidthLayoutChanged();
    }

    bool UiSettingsViewModel::applyThemeValue(const QString& value) {
        const auto name = value.toStdString();
        if ((!ports::isThemeValid(name) && !userThemes_.contains(name)) || theme_ == value) {
            return false;
        }
        theme_ = value;
        return true;
    }

    bool UiSettingsViewModel::applyDensityValue(const QString& value) {
        if (!ports::isDensityValid(value.toStdString()) || density_ == value) {
            return false;
        }
        density_ = value;
        return true;
    }

    bool UiSettingsViewModel::applyChoiceValue(QString& field, const QString& value,
                                               const bool accepted) {
        if (!accepted || field == value) {
            return false;
        }
        field = value;
        return true;
    }

    bool UiSettingsViewModel::applyDetailsPanelWidthValue(const int value) {
        const int bounded = ports::clampDetailsPanelWidth(value);
        if (detailsPanelWidth_ == bounded) {
            return false;
        }
        detailsPanelWidth_ = bounded;
        return true;
    }

    bool UiSettingsViewModel::applyDetailsPanelWidthPercentValue(const int value) {
        const int bounded = ports::clampDetailsPanelWidthPercent(value);
        if (detailsPanelWidthPercent_ == bounded) {
            return false;
        }
        detailsPanelWidthPercent_ = bounded;
        return true;
    }

    // The rounded share of the window a width takes, at least 1 so it never turns the share off.
    int UiSettingsViewModel::windowShareOf(const int width) const {
        return std::max(1, (width * 100 + detailsViewportWidth_ / 2) / detailsViewportWidth_);
    }

    void UiSettingsViewModel::schedulePreferencesSave() {
        preferencesSaveDebounce_.start();
    }

} // namespace ssa::presentation
