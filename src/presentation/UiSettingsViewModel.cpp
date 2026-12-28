// Implementation of UiSettingsViewModel: setting validation, details width layout and preferences.
#include "presentation/UiSettingsViewModel.h"

#include "domain/ColumnCatalog.h"
#include "qt/StringList.h"

#include <algorithm>
#include <utility>

namespace ssa::presentation {

    namespace {
        // The reason a name cannot be a theme of the user, or "" when it can (save and rename).
        QString userThemeNameError(const std::string& themeName) {
            if (themeName.empty()) {
                return QStringLiteral("Digite um nome para o tema.");
            }
            if (ports::isThemeValid(themeName)) {
                // UTF-8 escapes: MSVC reads the source without /utf-8.
                return QString::fromUtf8(
                    "Esse nome \xC3\xA9 de um tema do programa: escolha outro.");
            }
            if (!ports::isUserThemeNameValid(themeName)) {
                return QStringLiteral("Nome longo demais.");
            }
            return {};
        }
    } // namespace

    UiSettingsViewModel::UiSettingsViewModel(QObject* parent)
        : QObject(parent), detailsFieldOrder_(this), detailsCompactFieldOrder_(this) {
        constexpr int kPreferencesSaveDebounceMs = 250;
        emitDetailsWidthLayoutChanged();
        preferencesSaveDebounce_.setSingleShot(true);
        preferencesSaveDebounce_.setInterval(kPreferencesSaveDebounceMs);
        connect(&preferencesSaveDebounce_, &QTimer::timeout, this,
                &UiSettingsViewModel::preferencesSaveRequested);
    }

    const QString& UiSettingsViewModel::theme() const {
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

    void UiSettingsViewModel::setSystemTheme(const QString& value) {
        if (systemTheme_ == value) {
            return;
        }
        systemTheme_ = value;
        if (theme_ == "system") {
            emit resolvedThemeChanged();
        }
    }

    const QString& UiSettingsViewModel::density() const {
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
        for (const auto& [name, userTheme] : userThemes_) {
            QVariantMap colors;
            for (const auto& [key, value] : userTheme.colors) {
                colors.insert(QString::fromStdString(key), QString::fromStdString(value));
            }
            themes.insert(
                QString::fromStdString(name),
                QVariantMap{{QStringLiteral("base"), QString::fromStdString(userTheme.base)},
                            {QStringLiteral("colors"), colors}});
        }
        return themes;
    }

    QString UiSettingsViewModel::saveUserTheme(const QString& name, const QString& base,
                                               const QVariantMap& colors) {
        const auto themeName = name.trimmed().toStdString();
        if (auto error = userThemeNameError(themeName); !error.isEmpty()) {
            return error;
        }
        if (!userThemes_.contains(themeName) && userThemes_.size() >= ports::kMaxUserThemes) {
            return QString::fromUtf8("J\xC3\xA1 h\xC3\xA1 %1 temas seus.")
                .arg(ports::kMaxUserThemes);
        }
        // A theme of the user as base: the new one starts from its base and colors.
        ports::UserThemeSnapshot saved;
        if (const auto from = userThemes_.find(base.toStdString()); from != userThemes_.end()) {
            saved = from->second;
        } else if (ports::isUserThemeBaseValid(base.toStdString())) {
            saved.base = base.toStdString();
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
            saved.colors[key] = value;
        }
        userThemes_[themeName] = std::move(saved);
        emit userThemesChanged();
        if (applyThemeValue(QString::fromStdString(themeName))) {
            emit themeChanged();
            emit resolvedThemeChanged();
        }
        emit settingsChanged();
        emit userThemeSaved();
        return {};
    }

    QString UiSettingsViewModel::renameUserTheme(const QString& name, const QString& newName) {
        const auto found = userThemes_.find(name.toStdString());
        if (found == userThemes_.end()) {
            return QString::fromUtf8("Tema seu n\xC3\xA3o encontrado: %1.").arg(name);
        }
        const auto themeName = newName.trimmed().toStdString();
        if (auto error = userThemeNameError(themeName); !error.isEmpty()) {
            return error;
        }
        if (themeName == found->first) {
            return {};
        }
        if (userThemes_.contains(themeName)) {
            return QString::fromUtf8("J\xC3\xA1 h\xC3\xA1 um tema seu com esse nome.");
        }
        auto renamed = userThemes_.extract(found);
        renamed.key() = themeName;
        userThemes_.insert(std::move(renamed));
        const auto to = QString::fromStdString(themeName);
        // The new name reaches the screen before the theme on screen takes it.
        emit userThemesChanged();
        if (theme_ == name) {
            theme_ = to;
            emit themeChanged();
            emit resolvedThemeChanged();
        }
        emit settingsChanged();
        emit userThemeReplaced(name, to);
        return {};
    }

    QString UiSettingsViewModel::deleteUserTheme(const QString& name) {
        const auto found = userThemes_.find(name.toStdString());
        if (found == userThemes_.end()) {
            return QString::fromUtf8("Tema seu n\xC3\xA3o encontrado: %1.").arg(name);
        }
        const auto base = QString::fromStdString(found->second.base);
        userThemes_.erase(found);
        // The theme on screen leaves the deleted one before the list drops it.
        if (theme_ == name) {
            theme_ = base;
            emit themeChanged();
            emit resolvedThemeChanged();
        }
        emit userThemesChanged();
        emit settingsChanged();
        emit userThemeReplaced(name, base);
        return {};
    }

    QStringList UiSettingsViewModel::addUserThemes(
        const std::map<std::string, ports::UserThemeSnapshot>& themes) {
        QStringList leftOut;
        const auto countBefore = userThemes_.size();
        for (const auto& [name, colors] : themes) {
            if (userThemes_.contains(name)) {
                continue;
            }
            if (userThemes_.size() < ports::kMaxUserThemes) {
                userThemes_.emplace(name, colors);
            } else {
                leftOut << QString::fromStdString(name);
            }
        }
        if (userThemes_.size() != countBefore) {
            emit userThemesChanged();
        }
        return leftOut;
    }

    void UiSettingsViewModel::setSamColumnPercent(const int value) {
        const int bounded = ports::clampSamColumnPercent(value);
        if (samColumnPercent_ == bounded) {
            return;
        }
        samColumnPercent_ = bounded;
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
        listEdited(detailsFieldOrder_.move(fromRow, toRow));
    }

    void UiSettingsViewModel::includeDetailsField(const int row) {
        listEdited(detailsFieldOrder_.include(row));
    }

    void UiSettingsViewModel::resetDetailsFieldOrder() {
        resetFieldList(detailsFieldOrder_, detailsHiddenList());
    }

    // Design choice 2026-12-08, not asked to the owner: "Restaurar padrao" also shows every
    // hidden field again (questionnaire 2 asks it).
    void UiSettingsViewModel::resetFieldList(DetailsFieldOrderModel& order, const KeyList& hidden) {
        const bool orderChanged = order.setOrder({});
        const bool hiddenChanged = applyKeyList(hidden, {});
        listEdited(orderChanged || hiddenChanged);
    }

    void UiSettingsViewModel::listEdited(const bool changed) {
        if (!changed) {
            return;
        }
        schedulePreferencesSave();
        emit settingsChanged();
    }

    QStringList UiSettingsViewModel::advancedFilterHiddenCards() const {
        return qt::toQStringList(advancedFilterHiddenCards_);
    }

    void UiSettingsViewModel::setAdvancedFilterCardShown(const QString& key, const bool shown) {
        saveKeyList(advancedHiddenList(), withKeyShown(advancedFilterHiddenCards_, key, shown));
    }

    void UiSettingsViewModel::showAllAdvancedFilterCards() {
        saveKeyList(advancedHiddenList(), {});
    }

    QStringList UiSettingsViewModel::columnFilterHiddenColumns() const {
        return qt::toQStringList(columnFilterHiddenColumns_);
    }

    void UiSettingsViewModel::setColumnFilterShown(const QString& key, const bool shown) {
        saveKeyList(columnHiddenList(), withKeyShown(columnFilterHiddenColumns_, key, shown));
    }

    void UiSettingsViewModel::showAllColumnFilters() {
        saveKeyList(columnHiddenList(), {});
    }

    QStringList UiSettingsViewModel::advancedFilterCardOrder() const {
        return qt::toQStringList(advancedFilterCardOrder_);
    }

    QStringList UiSettingsViewModel::columnFilterOrder() const {
        return qt::toQStringList(columnFilterOrder_);
    }

    void UiSettingsViewModel::moveAdvancedFilterCard(const QString& fromKey, const QString& toKey) {
        saveKeyList(advancedOrderList(), withKeyMoved(advancedFilterCardOrder_, fromKey, toKey));
    }

    void UiSettingsViewModel::moveColumnFilter(const QString& fromKey, const QString& toKey) {
        saveKeyList(columnOrderList(), withKeyMoved(columnFilterOrder_, fromKey, toKey));
    }

    void UiSettingsViewModel::resetAdvancedFilterCards() {
        resetFilterList(advancedOrderList(), advancedHiddenList());
    }

    void UiSettingsViewModel::resetColumnFilters() {
        resetFilterList(columnOrderList(), columnHiddenList());
    }

    void UiSettingsViewModel::resetFilterList(const KeyList& order, const KeyList& hidden) {
        const bool orderChanged = applyKeyList(order, {});
        const bool hiddenChanged = applyKeyList(hidden, {});
        listEdited(orderChanged || hiddenChanged);
    }

    std::vector<std::string> UiSettingsViewModel::withKeyMoved(std::vector<std::string> order,
                                                               const QString& fromKey,
                                                               const QString& toKey) {
        const auto from = std::ranges::find(order, fromKey.toStdString());
        const auto to = std::ranges::find(order, toKey.toStdString());
        if (from == order.end() || to == order.end()) {
            return order;
        }
        if (from < to) {
            std::rotate(from, from + 1, to + 1);
        } else {
            std::rotate(to, from, from + 1);
        }
        return order;
    }

    QStringList UiSettingsViewModel::detailsHiddenFields() const {
        return qt::toQStringList(detailsHiddenFields_);
    }

    QStringList UiSettingsViewModel::detailsCompactHiddenFields() const {
        return qt::toQStringList(detailsCompactHiddenFields_);
    }

    void UiSettingsViewModel::setDetailsFieldShown(const QString& key, const bool shown) {
        saveKeyList(detailsHiddenList(), withKeyShown(detailsHiddenFields_, key, shown));
    }

    void UiSettingsViewModel::showAllDetailsFields() {
        saveKeyList(detailsHiddenList(), {});
    }

    void UiSettingsViewModel::setDetailsCompactFieldShown(const QString& key, const bool shown) {
        saveKeyList(detailsCompactHiddenList(),
                    withKeyShown(detailsCompactHiddenFields_, key, shown));
    }

    void UiSettingsViewModel::showAllDetailsCompactFields() {
        saveKeyList(detailsCompactHiddenList(), {});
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

    UiSettingsViewModel::KeyList UiSettingsViewModel::advancedHiddenList() {
        return {advancedFilterHiddenCards_,
                &domain::ColumnCatalog::normalizedHiddenAdvancedFilterCards,
                &UiSettingsViewModel::advancedFilterHiddenCardsChanged};
    }

    UiSettingsViewModel::KeyList UiSettingsViewModel::columnHiddenList() {
        return {columnFilterHiddenColumns_, &domain::ColumnCatalog::normalizedHiddenColumnFilters,
                &UiSettingsViewModel::columnFilterHiddenColumnsChanged};
    }

    UiSettingsViewModel::KeyList UiSettingsViewModel::detailsHiddenList() {
        return {detailsHiddenFields_, &domain::ColumnCatalog::normalizedHiddenDetailsFields,
                &UiSettingsViewModel::detailsHiddenFieldsChanged};
    }

    UiSettingsViewModel::KeyList UiSettingsViewModel::detailsCompactHiddenList() {
        return {detailsCompactHiddenFields_, &domain::ColumnCatalog::normalizedHiddenDetailsFields,
                &UiSettingsViewModel::detailsCompactHiddenFieldsChanged};
    }

    UiSettingsViewModel::KeyList UiSettingsViewModel::advancedOrderList() {
        return {advancedFilterCardOrder_, &domain::ColumnCatalog::normalizedAdvancedFilterCardOrder,
                &UiSettingsViewModel::advancedFilterCardOrderChanged};
    }

    UiSettingsViewModel::KeyList UiSettingsViewModel::columnOrderList() {
        return {columnFilterOrder_, &domain::ColumnCatalog::normalizedColumnFilterOrder,
                &UiSettingsViewModel::columnFilterOrderChanged};
    }

    bool UiSettingsViewModel::applyKeyList(const KeyList& list,
                                           const std::vector<std::string>& keys) {
        auto normalized = list.normalize(keys);
        if (normalized == list.field) {
            return false;
        }
        list.field = std::move(normalized);
        emit(this->*list.changed)();
        return true;
    }

    void UiSettingsViewModel::saveKeyList(const KeyList& list,
                                          const std::vector<std::string>& keys) {
        listEdited(applyKeyList(list, keys));
    }

    void UiSettingsViewModel::applyPreferences(const ports::UserPreferencesSnapshot& snapshot) {
        detailsFieldOrder_.setOrder(snapshot.detailsFieldOrder);
        detailsCompactFieldOrder_.setOrder(snapshot.detailsCompactFieldOrder);
        applyKeyList(advancedHiddenList(), snapshot.advancedFilterHiddenCards);
        applyKeyList(columnHiddenList(), snapshot.columnFilterHiddenColumns);
        applyKeyList(advancedOrderList(), snapshot.advancedFilterCardOrder);
        applyKeyList(columnOrderList(), snapshot.columnFilterOrder);
        applyKeyList(detailsHiddenList(), snapshot.detailsHiddenFields);
        applyKeyList(detailsCompactHiddenList(), snapshot.detailsCompactHiddenFields);
        // Before the theme: the theme may be one of them.
        userThemes_ = snapshot.userThemes;
        const bool themeWasUpdated = applyThemeValue(QString::fromStdString(snapshot.theme));
        const bool densityWasUpdated = applyDensityValue(QString::fromStdString(snapshot.density));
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
        samColumnPercent_ = ports::clampSamColumnPercent(snapshot.samColumnPercent);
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
        snapshot.samColumnPercent = samColumnPercent_;
        snapshot.analyticsOptions = analyticsOptions_;
        snapshot.userThemes = userThemes_;
        snapshot.detailsFieldOrder = detailsFieldOrder_.order();
        snapshot.detailsCompactFieldOrder = detailsCompactFieldOrder_.order();
        snapshot.advancedFilterHiddenCards = advancedFilterHiddenCards_;
        snapshot.columnFilterHiddenColumns = columnFilterHiddenColumns_;
        snapshot.advancedFilterCardOrder = advancedFilterCardOrder_;
        snapshot.columnFilterOrder = columnFilterOrder_;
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
