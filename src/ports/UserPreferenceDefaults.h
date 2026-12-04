// Limits and accepted values of user preferences: details panel and column widths, theme,
// density, font size and main layout names, with their validators and clamps.
// Schema: docs/contracts/preferences-schema.md.
#pragma once

#include <algorithm>
#include <array>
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
    // Owner 2026-12-03 (A25): one step moves the whole family of interface font sizes.
    inline constexpr std::array<std::string_view, 4> kFontSizeValues{"small", "normal", "large",
                                                                     "larger"};
    // Owner 2026-12-03: the split of the main window, today's or the A and B layouts; owner
    // 2026-12-04: "b2", the details and the filters at the right (Main.qml, splitPlaces).
    inline constexpr std::array<std::string_view, 4> kMainLayoutValues{"today", "a", "b", "b2"};

    [[nodiscard]] inline bool isThemeValid(const std::string_view theme) {
        return std::ranges::any_of(
            kThemeValues, [theme](const std::string_view value) { return value == theme; });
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

} // namespace ssa::ports
