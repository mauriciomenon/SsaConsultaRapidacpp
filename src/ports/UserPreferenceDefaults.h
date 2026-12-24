// Limits and accepted values of user preferences: details panel and column widths, theme,
// density, font size and main layout names, the Analises window choices, with their validators
// and clamps.
// Schema: docs/contracts/preferences-schema.md.
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <string_view>

namespace ssa::ports {

    inline constexpr int kMinDetailsPanelWidth = 320;
    inline constexpr int kMaxDetailsPanelWidth = 1200;
    inline constexpr int kDefaultDetailsPanelWidth = 560;
    // The details never take more than half of the window, also as a share of it.
    inline constexpr int kMaxDetailsPanelWidthPercent = 50;
    // Height of the bottom pane (details and filters) left by a drag; the window bounds it too.
    inline constexpr int kMinBottomPaneHeight = 200;
    inline constexpr int kMaxBottomPaneHeight = 2000;
    inline constexpr int kMinColumnWidth = 80;
    inline constexpr int kMaxColumnWidth = 2400;
    inline constexpr std::array<std::string_view, 41> kThemeValues{"system",
                                                                   "light",
                                                                   "grayscale",
                                                                   "windows7",
                                                                   "classico",
                                                                   "gruvbox",
                                                                   "dark",
                                                                   "dracula",
                                                                   "solarized-dark",
                                                                   "solarized-light",
                                                                   "mint-light",
                                                                   "paper",
                                                                   "tokyo-night",
                                                                   "catppuccin",
                                                                   "nord",
                                                                   "ssa-dark",
                                                                   "ayu-light",
                                                                   "ayu-mirage",
                                                                   "flexoki-dark",
                                                                   "flexoki-light",
                                                                   "kanagawa",
                                                                   "kanagawa-dragon",
                                                                   "rose-pine",
                                                                   "rose-pine-moon",
                                                                   "rose-pine-dawn",
                                                                   "primer-dark",
                                                                   "primer-light",
                                                                   "oxocarbon-light",
                                                                   "grayscalepy",
                                                                   "windows7py",
                                                                   "classicopy",
                                                                   "gruvboxpy",
                                                                   "darkpy",
                                                                   "draculapy",
                                                                   "solarized-darkpy",
                                                                   "solarized-lightpy",
                                                                   "mint-lightpy",
                                                                   "paperpy",
                                                                   "tokyo-nightpy",
                                                                   "catppuccinpy",
                                                                   "nordpy"};
    inline constexpr std::array<std::string_view, 3> kDensityValues{"compact", "normal",
                                                                    "comfortable"};
    // Owner 2026-12-03 (A25): one step moves the whole family of interface font sizes. Owner
    // 2026-12-20 (P157 (13)): "largest", one step above "larger"; none below "small".
    inline constexpr std::array<std::string_view, 5> kFontSizeValues{"small", "normal", "large",
                                                                     "larger", "largest"};
    // Owner 2026-12-03: the split of the main window, today's or the A and B layouts; owner
    // 2026-12-04: "b2", the details and the filters at the right (Main.qml, splitPlaces).
    inline constexpr std::array<std::string_view, 4> kMainLayoutValues{"today", "a", "b", "b2"};
    // Owner 2026-12-08 (item 17): the page of the SAM browser follows the theme of the program
    // ("theme") or stays light or dark; its zoom in percent.
    inline constexpr std::array<std::string_view, 3> kSamPageModeValues{"theme", "light", "dark"};
    inline constexpr int kMinSamZoomPercent = 25;
    inline constexpr int kMaxSamZoomPercent = 500;
    // Owner 2026-12-09: "sugiro passos de 5% na exibicao com exibicao padrao em 90%".
    inline constexpr int kDefaultSamZoomPercent = 90;
    // Owner 2026-12-10: the SAM column of the main window takes a share of it, 30% to 70%, half
    // by default ("0,50 corresponde a metade ... deixar faixa entre 30% e 70%"); it was a width in
    // px with 0 for half.
    inline constexpr int kMinSamColumnPercent = 30;
    inline constexpr int kMaxSamColumnPercent = 70;
    inline constexpr int kDefaultSamColumnPercent = 50;
    // Minutes between two automatic SAM refreshes; the default is the owner's
    // (IUserPreferencesStore.h).
    inline constexpr int kMinSamRefreshIntervalMinutes = 1;
    inline constexpr int kMaxSamRefreshIntervalMinutes = 30'000;
    inline constexpr int kDefaultSamRefreshIntervalMinutes = 30;

    [[nodiscard]] inline bool isThemeValid(const std::string_view theme) {
        return std::ranges::any_of(
            kThemeValues, [theme](const std::string_view value) { return value == theme; });
    }

    // Owner 2026-12-09: a theme of the program is never overwritten; a theme with changed
    // colors is saved apart, under a name of the user, as the theme it starts from and the
    // colors it changes. These are the colors of a palette of Theme.qml.
    inline constexpr std::array<std::string_view, 20> kThemeColorKeys{
        "window",      "surface",    "panel",        "panelRaised",  "header",
        "tableHeader", "border",     "borderSoft",   "text",         "mutedText",
        "accent",      "accentText", "accentSoft",   "accentStrong", "link",
        "danger",      "dangerSoft", "dangerStrong", "rowAlt",       "rowSelected"};
    inline constexpr std::size_t kMaxUserThemes = 50;
    inline constexpr std::size_t kMaxUserThemeNameLength = 40;

    [[nodiscard]] inline bool isThemeColorKey(const std::string_view key) {
        return std::ranges::find(kThemeColorKeys, key) != kThemeColorKeys.end();
    }

    // "#rrggbb", the form the colors of Theme.qml are written in.
    [[nodiscard]] inline bool isHexColor(const std::string_view value) {
        return value.size() == 7 && value.front() == '#' &&
               std::ranges::all_of(value.substr(1), [](const char digit) {
                   return (digit >= '0' && digit <= '9') || (digit >= 'a' && digit <= 'f') ||
                          (digit >= 'A' && digit <= 'F');
               });
    }

    // Characters of a UTF-8 text: every byte but the continuation bytes (10xxxxxx).
    [[nodiscard]] inline std::size_t utf8CharacterCount(const std::string_view text) {
        constexpr unsigned kContinuationMask = 0xC0U;
        constexpr unsigned kContinuationTag = 0x80U;
        return static_cast<std::size_t>(std::ranges::count_if(text, [](const char byte) {
            return (static_cast<unsigned char>(byte) & kContinuationMask) != kContinuationTag;
        }));
    }

    // A name of the user's own: not empty, not too long, and not the name of a theme of the
    // program. The theme it starts from is one of the program, not "system". The limit counts
    // characters, as the name field of the theme editor does (a name with accents is not
    // refused for its bytes).
    [[nodiscard]] inline bool isUserThemeNameValid(const std::string_view name) {
        return !name.empty() && utf8CharacterCount(name) <= kMaxUserThemeNameLength &&
               !isThemeValid(name) && name.front() != ' ' && name.back() != ' ';
    }

    [[nodiscard]] inline bool isUserThemeBaseValid(const std::string_view base) {
        return isThemeValid(base) && base != "system";
    }

    [[nodiscard]] inline bool isDensityValid(const std::string_view density) {
        return std::ranges::any_of(
            kDensityValues, [density](const std::string_view value) { return value == density; });
    }

    [[nodiscard]] inline bool isFontSizeValid(const std::string_view fontSize) {
        return std::ranges::find(kFontSizeValues, fontSize) != kFontSizeValues.end();
    }

    [[nodiscard]] inline bool isMainLayoutValid(const std::string_view layout) {
        return std::ranges::find(kMainLayoutValues, layout) != kMainLayoutValues.end();
    }

    [[nodiscard]] inline bool isSamPageModeValid(const std::string_view mode) {
        return std::ranges::find(kSamPageModeValues, mode) != kSamPageModeValues.end();
    }

    [[nodiscard]] inline int clampSamZoomPercent(const int value) {
        return std::clamp(value, kMinSamZoomPercent, kMaxSamZoomPercent);
    }

    [[nodiscard]] inline int clampSamColumnPercent(const int value) {
        return std::clamp(value, kMinSamColumnPercent, kMaxSamColumnPercent);
    }

    [[nodiscard]] inline int clampSamRefreshIntervalMinutes(const int value) {
        return std::clamp(value, kMinSamRefreshIntervalMinutes, kMaxSamRefreshIntervalMinutes);
    }

    [[nodiscard]] inline int clampDetailsPanelWidth(const int value) {
        return std::clamp(value, kMinDetailsPanelWidth, kMaxDetailsPanelWidth);
    }

    // Zero (or less) keeps the fixed width; a positive share is at most the ceiling.
    [[nodiscard]] inline int clampDetailsPanelWidthPercent(const int value) {
        return value <= 0 ? 0 : std::min(value, kMaxDetailsPanelWidthPercent);
    }

    // Zero (or less) lets the bottom pane follow the window; a dragged height stays in range.
    [[nodiscard]] inline int clampBottomPaneHeight(const int value) {
        return value <= 0 ? 0 : std::clamp(value, kMinBottomPaneHeight, kMaxBottomPaneHeight);
    }

    // Columns of the compact details fields: 2 or 3 are kept; any other value is 0, which lets
    // the panel width choose.
    [[nodiscard]] inline int normalizedDetailsCompactColumns(const int value) {
        return value == 2 || value == 3 ? value : 0;
    }

    // Owner 2026-12-08 (item 18, "Nova aba Analises"; item 19, what changes on screen is kept and
    // Preferencias shows it) and 2026-12-09 ("opcoes faltantes"): the choices of the Analises
    // window, kept between sessions. Each is a whole number from 0 to `max`; its default is the
    // window's own of 2026-12-09. Claude choices, not asked to the owner: one table instead of a
    // field per choice; the data of the query (divisions, sectors, people, states, typed weeks)
    // is not kept; the two periods at opening are set in Preferencias only.
    struct AnalyticsOption {
        std::string_view key;
        int max{};
        int defaultValue{};
    };
    inline constexpr std::array<AnalyticsOption, 18> kAnalyticsOptions{{
        // 0 Painel do relatorio, 1 Analise customizada.
        {"tab", 1, 0},
        // Painel at opening: 0 last complete civil month, 1 year to date, 2 last ISO month.
        {"dashboard_period", 2, 0},
        // Analise customizada at opening: 0 last ISO month, 1 current month to date, 2 last 12
        // months, 3 year to date.
        {"custom_period", 3, 0},
        {"calendar_visible", 1, 0},
        // The rows of the Metrica, Granularidade, Papel, Ordenacao and Legenda boxes.
        {"metric", 8, 1},
        {"grain", 2, 0},
        {"breakdown_division", 1, 1},
        {"breakdown_sector", 1, 0},
        {"breakdown_person", 1, 0},
        {"person_role", 2, 2},
        {"category_sort", 1, 0},
        {"legend", 3, 0},
        // 0 Juntos, 1 Por periodo.
        {"quick_reports", 1, 0},
        {"hide_zero_categories", 1, 0},
        {"hide_zero_series", 1, 0},
        {"include_empty_people", 1, 0},
        {"list_zero_values", 1, 0},
        {"chart_table", 1, 0},
    }};

    // Null for a key that is not an Analises option.
    [[nodiscard]] inline const AnalyticsOption* findAnalyticsOption(const std::string_view key) {
        const auto option = std::ranges::find(kAnalyticsOptions, key, &AnalyticsOption::key);
        return option == kAnalyticsOptions.end() ? nullptr : &*option;
    }

    // The value kept for an option: in range as given, else its default.
    [[nodiscard]] inline int analyticsOptionValue(const AnalyticsOption& option, const int value) {
        return value >= 0 && value <= option.max ? value : option.defaultValue;
    }

} // namespace ssa::ports
