// Port for loading and saving user preferences, with the snapshot structs it carries (filters,
// saved filters, SAM refresh, import execution) and the option sections of Preferencias.
// Schema: docs/contracts/preferences-schema.md.
#pragma once

#include "domain/ColumnCatalog.h"
#include "domain/SsaTypes.h"
#include "ports/UserPreferenceDefaults.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <string_view>
#include <vector>

namespace ssa::ports {

    inline constexpr int kCurrentUserPreferencesSchemaVersion = 14;
    inline constexpr std::size_t kMaxSavedFilterCount = 200;
    inline constexpr std::size_t kMaxSavedFilterNameLength = 128;
    inline constexpr std::size_t kMaxFilterExpressionLength = 4096;

    struct FilterPreferencesSnapshot {
        std::string searchText;
        std::string quickSector{"IEE3"};
        std::map<std::string, std::string> columnFilters;
        std::map<std::string, std::string> advancedTextFilters;
        std::string advancedWeekColumnKey{"semana_programada"};
        std::string advancedYear;
        std::string advancedWeek;
        std::string issueYear;
        std::string executionYear;
        std::string reprogrammingMode{"eq"};
        std::string reprogrammingValues;
        std::string issueWeekStart;
        std::string issueWeekEnd;
        std::string executionWeekStart;
        std::string executionWeekEnd;
        std::string derivationMode{"all"};
        bool excludeScaSesSte{domain::kDefaultExcludeScaSesSte};
        bool onlyReprogrammed{false};

        bool operator==(const FilterPreferencesSnapshot&) const = default;
    };

    struct SavedFilterSnapshot {
        std::string name;
        FilterPreferencesSnapshot filters;

        bool operator==(const SavedFilterSnapshot&) const = default;
    };

    struct SamRefreshPreferencesSnapshot {
        std::string scrapReportRoot;
        std::string caFile;
        std::string baseUrl{"https://apps.itaipu.gov.br/SAM_SMA_API/rest/SSA_API"};
        std::string executorSectors;
        std::string scope{"consulta"};
        // Owner 2026-12-10 (P158 f, F2): 30 minutes by default (was 30000).
        int intervalMinutes{kDefaultSamRefreshIntervalMinutes};
        bool enabled{false};
        bool autoRefreshEnabled{false};

        bool operator==(const SamRefreshPreferencesSnapshot&) const = default;
    };

    struct ImportExecutionPreferencesSnapshot {
        static constexpr int kDefaultRowsPerChunk = 1'000;
        static constexpr int kMaxRowsPerChunk = 1'000;
        static constexpr int kDefaultSqliteBusyWaitMs = 3'000;
        static constexpr int kMaxSqliteBusyWaitMs = 3'000;
        static constexpr int kSqliteBusyRetryGranularityMs = 5;

        int rowsPerChunk{kDefaultRowsPerChunk};
        int sqliteBusyWaitMs{kDefaultSqliteBusyWaitMs};

        bool operator==(const ImportExecutionPreferencesSnapshot&) const = default;
    };

    // Every choice of kAnalyticsOptions at its default.
    [[nodiscard]] inline std::map<std::string, int> defaultAnalyticsOptions() {
        std::map<std::string, int> options;
        for (const auto& option : kAnalyticsOptions) {
            options.emplace(option.key, option.defaultValue);
        }
        return options;
    }

    // Owner 2026-12-09: a theme of the user, the theme of the program it starts from and the
    // colors it changes ("#rrggbb" by key of kThemeColorKeys).
    struct UserThemeSnapshot {
        std::string base;
        std::map<std::string, std::string> colors;

        bool operator==(const UserThemeSnapshot&) const = default;
    };

    struct UserPreferencesSnapshot {
        std::vector<std::string> visibleColumns;
        std::map<std::string, int> columnWidths;
        std::vector<SavedFilterSnapshot> savedFilters;
        // Order of the SSA details fields (panel and window); empty means the default order.
        std::vector<std::string> detailsFieldOrder;
        // Owner 2026-12-03 (A26): the same for the compact "Campos" grid, kept apart.
        std::vector<std::string> detailsCompactFieldOrder;
        // Owner 2026-12-08 (questionnaire 15): details fields unchecked in the standard list and
        // in the compact one. Assumed reading: kept apart from the order, so hiding a field never
        // moves it; empty shows every field (optional keys).
        std::vector<std::string> detailsHiddenFields;
        std::vector<std::string> detailsCompactHiddenFields;
        // Advanced filter cards the user chose not to show; empty shows every card.
        std::vector<std::string> advancedFilterHiddenCards;
        // Owner 2026-12-06: the same for the lines of the per-column filters (optional key).
        std::vector<std::string> columnFilterHiddenColumns;
        // Owner 2026-12-09 (P181 (3)): the order of the advanced filter cards and of the lines of
        // the per-column filters, hidden ones included; empty means the default order (optional
        // keys).
        std::vector<std::string> advancedFilterCardOrder;
        std::vector<std::string> columnFilterOrder;
        std::string theme{"ssa-dark"};
        std::string density{"compact"};
        // Owner 2026-12-03 (A25): one of kFontSizeValues.
        std::string fontSize{"normal"};
        // Owner 2026-12-03: one of kMainLayoutValues.
        std::string mainLayout{"a"};
        // Owner 2026-12-08 (item 17): one of kSamPageModeValues (optional key).
        std::string samPageMode{"theme"};
        std::string sortColumnKey{"numero_ssa"};
        FilterPreferencesSnapshot filters;
        SamRefreshPreferencesSnapshot samRefresh;
        ImportExecutionPreferencesSnapshot importExecution;
        int schemaVersion{kCurrentUserPreferencesSchemaVersion};
        int pageSize{domain::kDefaultPageSize};
        int detailsPanelWidth{ports::kDefaultDetailsPanelWidth};
        // Share of the window for the details panel; 0 keeps detailsPanelWidth (optional key).
        int detailsPanelWidthPercent{0};
        // Owner 2026-12-08 (questionnaire 11): columns of the compact "Campos" grid, 2 or 3; 0
        // lets the panel width choose (optional key).
        int detailsCompactColumns{0};
        // Owner 2026-12-03: height of the bottom pane (details and filters) left by a drag; 0
        // follows the window (optional key).
        int bottomPaneHeight{0};
        // Owner 2026-12-08 (item 17): zoom of the SAM browser in percent (optional key). Owner
        // 2026-12-10: the share of the main window the SAM column takes, 30 to 70 (optional key
        // "sam_column_percent"; the former width in px, "sam_column_width", is not read).
        int samZoomPercent{ports::kDefaultSamZoomPercent};
        int samColumnPercent{ports::kDefaultSamColumnPercent};
        // Owner 2026-12-08 (items 18, 19): the Analises window choices, one value per key of
        // kAnalyticsOptions, always all of them (optional key "analytics_options").
        std::map<std::string, int> analyticsOptions{defaultAnalyticsOptions()};
        // Owner 2026-12-09: the themes of the user by name (optional key "user_themes"); like
        // the saved filters, no section holds them.
        std::map<std::string, UserThemeSnapshot> userThemes;
        bool detailsVisible{true};
        // Owner 2026-12-03: "Mostrar filtros" in the Exibir menu (optional key).
        bool filtersVisible{true};
        // Owner 2026-12-01 (lot E): the relations diagram of the details panel starts shown (it
        // can be collapsed for the session), above or below the tabs; "Campos" compact grid.
        bool detailsRelationsShown{true};
        bool detailsRelationsBelow{false};
        bool detailsCompactFields{false};
        bool sortAscending{false};
        // Owner 2026-12-03 (A32, "meu padrao"): the values the user saved as his default, by
        // section name (kPreferenceSections). Each snapshot holds them in the fields of its
        // section; its other fields are unused.
        std::map<std::string, std::shared_ptr<const UserPreferencesSnapshot>> userDefaults;
        // P114 (owner 2026-11-25): keys of the loaded file whose value had another type than the
        // one this version writes; their default was used. Never saved.
        std::vector<std::string> ignoredKeys;

        // The user defaults compare by pointer: a new save is a change.
        bool operator==(const UserPreferencesSnapshot&) const = default;
    };

    // Owner 2026-12-03 (A27, A30, A33): the sections of Preferencias that save "meu padrao" and
    // go back to a default, by their file keys. copyPreferenceSection copies the same fields.
    struct PreferenceSection {
        std::string_view name;
        std::span<const std::string_view> keys;
    };

    inline constexpr std::array<std::string_view, 4> kAppearanceSectionKeys{
        "theme", "density", "font_size", "main_layout"};
    inline constexpr std::array<std::string_view, 11> kDetailsSectionKeys{
        "details_visible",         "details_panel_width",          "details_panel_width_percent",
        "details_relations_shown", "details_relations_below",      "details_compact_fields",
        "details_field_order",     "details_compact_field_order",  "details_compact_columns",
        "details_hidden_fields",   "details_compact_hidden_fields"};
    inline constexpr std::array<std::string_view, 4> kTableSectionKeys{
        "page_size", "visible_columns", "sort_column_key", "sort_ascending"};
    inline constexpr std::array<std::string_view, 4> kAdvancedFiltersSectionKeys{
        "advanced_filter_hidden_cards", "column_filter_hidden_columns",
        "advanced_filter_card_order", "column_filter_order"};
    inline constexpr std::array<std::string_view, 1> kImportSectionKeys{"import_execution"};
    // Owner 2026-12-08 (item 17) asked for the Navegador do SAM tab; its own section of options is
    // a design choice (X6 recommendation 5), not asked to the owner.
    inline constexpr std::array<std::string_view, 3> kSamBrowserSectionKeys{
        "sam_page_mode", "sam_zoom_percent", "sam_column_percent"};
    // Owner 2026-12-08 (item 18): the Analises tab; one section for it, as for the SAM browser.
    inline constexpr std::array<std::string_view, 1> kAnalyticsSectionKeys{"analytics_options"};
    inline constexpr std::array<PreferenceSection, 7> kPreferenceSections{{
        {"appearance", kAppearanceSectionKeys},
        {"details", kDetailsSectionKeys},
        {"table", kTableSectionKeys},
        {"advanced_filters", kAdvancedFiltersSectionKeys},
        {"import", kImportSectionKeys},
        {"sam_browser", kSamBrowserSectionKeys},
        {"analytics", kAnalyticsSectionKeys},
    }};

    // Null for a name that is not a section.
    [[nodiscard]] inline const PreferenceSection*
    findPreferenceSection(const std::string_view name) {
        const auto section = std::ranges::find(kPreferenceSections, name, &PreferenceSection::name);
        return section == kPreferenceSections.end() ? nullptr : &*section;
    }

    // The code defaults of every option ("padrao do programa"). An empty visible column list
    // does not name the default columns, so they are written out here.
    [[nodiscard]] inline UserPreferencesSnapshot defaultUserPreferences() {
        UserPreferencesSnapshot snapshot;
        snapshot.visibleColumns = domain::ColumnCatalog::defaultVisibleKeys();
        return snapshot;
    }

    // Copies the fields behind the keys of one section of kPreferenceSections.
    inline void copyPreferenceSection(const PreferenceSection& section,
                                      const UserPreferencesSnapshot& from,
                                      UserPreferencesSnapshot& to) {
        if (section.name == "appearance") {
            to.theme = from.theme;
            to.density = from.density;
            to.fontSize = from.fontSize;
            to.mainLayout = from.mainLayout;
        } else if (section.name == "details") {
            to.detailsVisible = from.detailsVisible;
            to.detailsPanelWidth = from.detailsPanelWidth;
            to.detailsPanelWidthPercent = from.detailsPanelWidthPercent;
            to.detailsRelationsShown = from.detailsRelationsShown;
            to.detailsRelationsBelow = from.detailsRelationsBelow;
            to.detailsCompactFields = from.detailsCompactFields;
            to.detailsFieldOrder = from.detailsFieldOrder;
            to.detailsCompactFieldOrder = from.detailsCompactFieldOrder;
            to.detailsCompactColumns = from.detailsCompactColumns;
            to.detailsHiddenFields = from.detailsHiddenFields;
            to.detailsCompactHiddenFields = from.detailsCompactHiddenFields;
        } else if (section.name == "table") {
            to.pageSize = from.pageSize;
            to.visibleColumns = from.visibleColumns;
            to.sortColumnKey = from.sortColumnKey;
            to.sortAscending = from.sortAscending;
        } else if (section.name == "advanced_filters") {
            to.advancedFilterHiddenCards = from.advancedFilterHiddenCards;
            to.columnFilterHiddenColumns = from.columnFilterHiddenColumns;
            to.advancedFilterCardOrder = from.advancedFilterCardOrder;
            to.columnFilterOrder = from.columnFilterOrder;
        } else if (section.name == "import") {
            to.importExecution = from.importExecution;
        } else if (section.name == "sam_browser") {
            to.samPageMode = from.samPageMode;
            to.samZoomPercent = from.samZoomPercent;
            to.samColumnPercent = from.samColumnPercent;
        } else if (section.name == "analytics") {
            to.analyticsOptions = from.analyticsOptions;
        }
    }

    // An unreadable preferences file moved out of the way (P114, owner decision 2026-11-10).
    struct SetAsidePreferencesFile {
        std::filesystem::path original;
        std::filesystem::path keptAs;
    };

    class IUserPreferencesStore {
      public:
        virtual ~IUserPreferencesStore() = default;

        [[nodiscard]] virtual UserPreferencesSnapshot
        load(std::stop_token stopToken = {}) const = 0;
        virtual void save(const UserPreferencesSnapshot& snapshot,
                          std::stop_token stopToken = {}) const = 0;
        // Moves a file that load() rejected aside, so the defaults saved later never overwrite
        // it. Throws when the move fails; nullopt when there is no file to move or the file
        // belongs to a newer version (it is kept and the caller keeps the failure).
        [[nodiscard]] virtual std::optional<SetAsidePreferencesFile> setAsideUnreadable() const {
            return std::nullopt;
        }
        // Owner 2026-12-03 (A33): copies the preferences file beside it as
        // "<name>.backup-<yyyyMMdd-HHmmss>.json" and returns the copy. Throws with the reason when
        // the copy cannot be written. Owner 2026-12-04 (P148 o1): nullopt when there is no file,
        // so there is nothing to copy (it threw before).
        [[nodiscard]] virtual std::optional<std::filesystem::path> backup() const {
            return std::nullopt;
        }
        // Owner 2026-12-03 (A34): reads another preferences file the way load() reads this one
        // (wrong-typed keys in ignoredKeys) without changing this store. Throws with the reason
        // when the file is unreadable or of a newer schema.
        [[nodiscard]] virtual UserPreferencesSnapshot
        loadFile(const std::filesystem::path& /*path*/) const {
            throw std::runtime_error("these preferences cannot read another file");
        }
    };

} // namespace ssa::ports
