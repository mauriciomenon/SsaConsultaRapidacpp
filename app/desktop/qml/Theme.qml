// Theme singleton: the color palettes of every theme, font and spacing tokens, and the shared
// helpers for popup placement, grid layout and readable text contrast.
pragma Singleton

import QtCore
import QtQuick

QtObject {
    property string themeName: "ssa-dark"
    // Owner 2026-12-09: the themes of the user by name, each {base, colors} (Main.qml binds them
    // from the settings view model), and the colors on test in the colors box ("#rrggbb" by
    // palette key, Testar / Desfazer). A theme of the program is never changed.
    property var userThemes: ({})
    property var testColors: ({})
    // The theme of the user of that name, or null (own keys only: a name such as "toString"
    // is not one).
    function userTheme(name) {
        return Object.prototype.hasOwnProperty.call(userThemes, name) ? userThemes[name] : null;
    }
    // The theme of the program the theme on screen starts from (itself for one of the program).
    readonly property string baseThemeName: userTheme(themeName) ? userTheme(themeName).base : themeName
    // The themes of the program, then those of the user in name order.
    readonly property var allThemeOptions: themeOptions.concat(Object.keys(userThemes).sort((first, second) => first.localeCompare(second)))

    readonly property bool gruvbox: baseThemeName === "gruvbox"

    readonly property var palettes: ({
            "grayscale": {
                isDark: true,
                window: "#30343a",
                surface: "#363a41",
                panel: "#32363c",
                panelRaised: "#3d424a",
                header: "#373c43",
                tableHeader: "#3a3f46",
                border: "#59616a",
                borderSoft: "#474e56",
                text: "#e6e9ec",
                mutedText: "#c2c8ce",
                accent: "#94a8b5",
                accentText: "#172027",
                accentSoft: "#c0cbd2",
                accentStrong: "#aec0cb",
                link: "#a7bdc9",
                danger: "#d98989",
                dangerSoft: "#4d3438",
                dangerStrong: "#e7a1a1",
                rowAlt: "#363a41",
                rowSelected: "#48545d"
            },
            "windows7": {
                isDark: false,
                window: "#e4e9f0",
                surface: "#f0f3f7",
                panel: "#e9edf3",
                panelRaised: "#f4f6f9",
                header: "#dce3ec",
                tableHeader: "#d8e1eb",
                border: "#b9c5d3",
                borderSoft: "#cfd7e1",
                text: "#202934",
                mutedText: "#4d5b6d",
                accent: "#7d9cbd",
                accentText: "#162536",
                accentSoft: "#c1d0df",
                accentStrong: "#557a9f",
                link: "#416b95",
                danger: "#95504d",
                dangerSoft: "#ead1cf",
                dangerStrong: "#884743",
                rowAlt: "#e8edf3",
                rowSelected: "#ccd9e6"
            },
            "classico": {
                isDark: false,
                window: "#ecebea",
                surface: "#f5f4f2",
                panel: "#efeeec",
                panelRaised: "#f8f7f5",
                header: "#dedfdf",
                tableHeader: "#e7e5e2",
                border: "#c6c3bf",
                borderSoft: "#d8d5d1",
                text: "#2c3336",
                mutedText: "#555c5f",
                accent: "#88a7c5",
                accentText: "#172534",
                accentSoft: "#c6d5e4",
                accentStrong: "#5d82a6",
                link: "#39668f",
                danger: "#934d49",
                dangerSoft: "#ead2ce",
                dangerStrong: "#844742",
                rowAlt: "#e8e6e3",
                rowSelected: "#cedae5"
            },
            "gruvbox": {
                isDark: true,
                window: "#30302d",
                surface: "#343532",
                panel: "#393936",
                panelRaised: "#474640",
                header: "#353532",
                tableHeader: "#3e3e39",
                border: "#625f56",
                borderSoft: "#504e47",
                text: "#e2d8ba",
                mutedText: "#c8bda0",
                accent: "#c9ad65",
                accentText: "#27271f",
                accentSoft: "#d9c88f",
                accentStrong: "#dcc47e",
                link: "#d4bd75",
                danger: "#d68172",
                dangerSoft: "#4b3431",
                dangerStrong: "#e19b8d",
                rowAlt: "#353532",
                rowSelected: "#504b3e"
            },
            "ssa-dark": {
                isDark: true,
                window: "#28303c",
                surface: "#2d3743",
                panel: "#323b48",
                panelRaised: "#3d4857",
                header: "#303a47",
                tableHeader: "#35404d",
                border: "#596779",
                borderSoft: "#485669",
                text: "#e7edf3",
                mutedText: "#c5d0da",
                accent: "#91b6d8",
                accentText: "#17242a",
                accentSoft: "#b8cde0",
                accentStrong: "#a8c5df",
                link: "#a8c5df",
                danger: "#cf8588",
                dangerSoft: "#4b353b",
                dangerStrong: "#e19a9d",
                rowAlt: "#2f3945",
                rowSelected: "#475b62"
            },
            "dark": {
                isDark: true,
                window: "#25282c",
                surface: "#2a2e33",
                panel: "#30353b",
                panelRaised: "#394047",
                header: "#2e3339",
                tableHeader: "#343a40",
                border: "#56606a",
                borderSoft: "#474f58",
                text: "#e8ebee",
                mutedText: "#bac1c7",
                accent: "#859caf",
                accentText: "#15212a",
                accentSoft: "#b7c2ca",
                accentStrong: "#a5b7c5",
                link: "#9fb2c1",
                danger: "#d88983",
                dangerSoft: "#4f353a",
                dangerStrong: "#e5a09b",
                rowAlt: "#2e3339",
                rowSelected: "#465057"
            },
            "dracula": {
                isDark: true,
                window: "#2d303b",
                surface: "#323540",
                panel: "#363a47",
                panelRaised: "#444956",
                header: "#343743",
                tableHeader: "#3a3e4b",
                border: "#5b637a",
                borderSoft: "#4b5264",
                text: "#ecebe7",
                mutedText: "#c3bdd6",
                accent: "#a99ac4",
                accentText: "#211f29",
                accentSoft: "#ccc3dc",
                accentStrong: "#c0b2d5",
                link: "#bcadd2",
                danger: "#d98282",
                dangerSoft: "#50353d",
                dangerStrong: "#e49a96",
                rowAlt: "#343743",
                rowSelected: "#4b4859"
            },
            "solarized-dark": {
                isDark: true,
                window: "#17343b",
                surface: "#1d3b42",
                panel: "#19373e",
                panelRaised: "#28474e",
                header: "#1e3d44",
                tableHeader: "#234249",
                border: "#536b70",
                borderSoft: "#36535a",
                text: "#e5dfcc",
                mutedText: "#b4bfbd",
                accent: "#6a9fbd",
                accentText: "#102b33",
                accentSoft: "#a8c1c3",
                accentStrong: "#86b3ca",
                link: "#7eb4ae",
                danger: "#d57f76",
                dangerSoft: "#493532",
                dangerStrong: "#df988e",
                rowAlt: "#1e3d44",
                rowSelected: "#365157"
            },
            "solarized-light": {
                isDark: false,
                window: "#eee8d7",
                surface: "#f5efdf",
                panel: "#f0ead9",
                panelRaised: "#f7f1e3",
                header: "#e8e2d1",
                tableHeader: "#ece5d4",
                border: "#c9c2b2",
                borderSoft: "#ddd5c3",
                text: "#4f6269",
                mutedText: "#516168",
                accent: "#87a6bd",
                accentText: "#16303d",
                accentSoft: "#c7d4d7",
                accentStrong: "#527e9c",
                link: "#356783",
                danger: "#955149",
                dangerSoft: "#e8d2cb",
                dangerStrong: "#854a43",
                rowAlt: "#ebe4d3",
                rowSelected: "#d4dcda"
            },
            "mint-light": {
                isDark: false,
                window: "#e5efec",
                surface: "#f1f6f4",
                panel: "#e9f1ef",
                panelRaised: "#f4f8f7",
                header: "#dfeae7",
                tableHeader: "#e3ecea",
                border: "#bdceca",
                borderSoft: "#d2dfdc",
                text: "#26363a",
                mutedText: "#516166",
                accent: "#7faea6",
                accentText: "#142b27",
                accentSoft: "#bdd7d2",
                accentStrong: "#4f8078",
                link: "#386f67",
                danger: "#945049",
                dangerSoft: "#ead2ce",
                dangerStrong: "#854842",
                rowAlt: "#e2ece9",
                rowSelected: "#cbded9"
            },
            "paper": {
                isDark: false,
                window: "#ebe7dc",
                surface: "#f4f1e9",
                panel: "#eeeade",
                panelRaised: "#f7f4ec",
                header: "#e2dccf",
                tableHeader: "#e7e1d5",
                border: "#c9c1b2",
                borderSoft: "#dbd4c7",
                text: "#3b3a36",
                mutedText: "#5d574f",
                accent: "#b09270",
                accentText: "#2b2118",
                accentSoft: "#d9c9b8",
                accentStrong: "#836346",
                link: "#735538",
                danger: "#945047",
                dangerSoft: "#e6d2cb",
                dangerStrong: "#844b43",
                rowAlt: "#e6e0d4",
                rowSelected: "#d8cfc0"
            },
            "tokyo-night": {
                isDark: true,
                window: "#242735",
                surface: "#292c3a",
                panel: "#2d3141",
                panelRaised: "#373c4f",
                header: "#2b2f3e",
                tableHeader: "#323648",
                border: "#4d5670",
                borderSoft: "#40475e",
                text: "#d8ddeb",
                mutedText: "#b6bed6",
                accent: "#8fa4cc",
                accentText: "#182031",
                accentSoft: "#bec9df",
                accentStrong: "#a7b8d9",
                link: "#a7b8d9",
                danger: "#d77f8c",
                dangerSoft: "#513842",
                dangerStrong: "#e398a2",
                rowAlt: "#2b2f3e",
                rowSelected: "#41495d"
            },
            "catppuccin": {
                isDark: true,
                window: "#2a2937",
                surface: "#2f2e3d",
                panel: "#333241",
                panelRaised: "#403f50",
                header: "#363545",
                tableHeader: "#3a3949",
                border: "#5c5a70",
                borderSoft: "#4b495d",
                text: "#e9e4e4",
                mutedText: "#c4bccf",
                accent: "#b09dbf",
                accentText: "#241f2a",
                accentSoft: "#d0c4d7",
                accentStrong: "#c2afd0",
                link: "#c2afd0",
                danger: "#d98798",
                dangerSoft: "#513842",
                dangerStrong: "#e4a0ad",
                rowAlt: "#363545",
                rowSelected: "#4b4758"
            },
            "nord": {
                isDark: true,
                window: "#343b47",
                surface: "#39414f",
                panel: "#363d49",
                panelRaised: "#444d5c",
                header: "#3a4250",
                tableHeader: "#3e4755",
                border: "#596477",
                borderSoft: "#4a5567",
                text: "#e6e9ee",
                mutedText: "#c8ced6",
                accent: "#8cabb5",
                accentText: "#1e2a30",
                accentSoft: "#b9cbd0",
                accentStrong: "#a6c1c8",
                link: "#a6c1c8",
                danger: "#c7848a",
                dangerSoft: "#4b353a",
                dangerStrong: "#d89da2",
                rowAlt: "#3a4250",
                rowSelected: "#4a5760"
            },
            // Tinted Base16 imports mapped to the semantic GUI roles by the
            // offline theme lab. Sources are pinned in THIRD_PARTY_NOTICES.md.
            "ayu-light": {
                isDark: false,
                window: "#edeff1",
                surface: "#f5f6f7",
                panel: "#f2f3f5",
                panelRaised: "#e3e4e7",
                header: "#edeef0",
                tableHeader: "#e7e9eb",
                border: "#a0a6ac",
                borderSoft: "#c8cbcf",
                text: "#5c6166",
                mutedText: "#60656b",
                accent: "#7fb3d5",
                accentText: "#17232b",
                accentSoft: "#e6eef4",
                // P193 2026-12-18: was #5d92b8 (2.63:1 against panelRaised); the applied filter border
                // needs 3:1 in every theme, so the same hue a little darker (3.02:1).
                accentStrong: "#5687ab",
                link: "#406f91",
                danger: "#de8383",
                dangerSoft: "#f1e7e8",
                dangerStrong: "#ca7777",
                rowAlt: "#f4f5f6",
                rowSelected: "#dceaf3"
            },
            "ayu-mirage": {
                isDark: true,
                window: "#242936",
                surface: "#292d36",
                panel: "#272b36",
                panelRaised: "#2e333e",
                header: "#292e39",
                tableHeader: "#2c313c",
                border: "#4a5059",
                borderSoft: "#3c424c",
                text: "#edeceb",
                mutedText: "#ececed",
                accent: "#94c5de",
                accentText: "#000000",
                accentSoft: "#536d7c",
                accentStrong: "#94c5de",
                link: "#94c5de",
                danger: "#e0958b",
                dangerSoft: "#7a5555",
                dangerStrong: "#e0958b",
                rowAlt: "#282c36",
                rowSelected: "#546d7d"
            },
            "flexoki-dark": {
                isDark: true,
                window: "#2a2a29",
                surface: "#2f2e2f",
                panel: "#2d2c2c",
                panelRaised: "#313131",
                header: "#2e2e2e",
                tableHeader: "#303030",
                border: "#575653",
                borderSoft: "#454543",
                text: "#cecdc3",
                mutedText: "#c0bfbd",
                accent: "#4385be",
                accentText: "#000000",
                accentSoft: "#355371",
                accentStrong: "#4385be",
                link: "#6a96c5",
                danger: "#cd5045",
                dangerSoft: "#723935",
                dangerStrong: "#cd5045",
                rowAlt: "#2e2d2e",
                rowSelected: "#344f6a"
            },
            "flexoki-light": {
                isDark: false,
                window: "#f2f0e5",
                surface: "#faf7eb",
                panel: "#f6f4e8",
                panelRaised: "#efede1",
                header: "#f4f1e6",
                tableHeader: "#f1efe4",
                border: "#cecdc3",
                borderSoft: "#e1dfd4",
                text: "#403e3c",
                mutedText: "#676661",
                accent: "#2f5f97",
                accentText: "#ffffff",
                accentSoft: "#e3e3de",
                accentStrong: "#2f5f97",
                link: "#2f5f97",
                danger: "#ab342d",
                dangerSoft: "#eee3d8",
                dangerStrong: "#ab342d",
                rowAlt: "#f8f5ea",
                rowSelected: "#e8e7e0"
            },
            "kanagawa": {
                isDark: true,
                window: "#2c2c33",
                surface: "#313134",
                panel: "#2f2f34",
                panelRaised: "#2c3342",
                header: "#2e3139",
                tableHeader: "#2d323e",
                border: "#54546d",
                borderSoft: "#414459",
                text: "#dcd7ba",
                mutedText: "#d5d5d3",
                accent: "#7e9cd8",
                accentText: "#000000",
                accentSoft: "#4e5c7b",
                accentStrong: "#7e9cd8",
                link: "#7e9cd8",
                danger: "#9e3b3e",
                dangerSoft: "#6d3538",
                dangerStrong: "#c65759",
                rowAlt: "#303034",
                rowSelected: "#4d5a79"
            },
            "kanagawa-dragon": {
                isDark: true,
                window: "#2e2d2d",
                surface: "#323131",
                panel: "#302f2f",
                panelRaised: "#363534",
                header: "#323131",
                tableHeader: "#343333",
                border: "#625e5a",
                borderSoft: "#4d4b48",
                text: "#d5d8d5",
                mutedText: "#d6d7d6",
                accent: "#8ba4b0",
                accentText: "#000000",
                accentSoft: "#535e64",
                accentStrong: "#8ba4b0",
                link: "#8ba4b0",
                danger: "#c4746e",
                dangerSoft: "#6e4846",
                dangerStrong: "#c4746e",
                rowAlt: "#313030",
                rowSelected: "#535e64"
            },
            "rose-pine": {
                isDark: true,
                window: "#2c2b37",
                surface: "#302f36",
                panel: "#2e2d37",
                panelRaised: "#2b2938",
                header: "#2d2c37",
                tableHeader: "#2c2a38",
                border: "#6e6a86",
                borderSoft: "#524e65",
                text: "#e6e4f5",
                mutedText: "#e6e6ea",
                accent: "#c4a9e5",
                accentText: "#000000",
                accentSoft: "#6d6080",
                accentStrong: "#c4a9e5",
                link: "#c4a9e5",
                danger: "#dd7d98",
                dangerSoft: "#7a4c5b",
                dangerStrong: "#dd7d98",
                rowAlt: "#2f2e36",
                rowSelected: "#6e6080"
            },
            "rose-pine-moon": {
                isDark: true,
                window: "#2a283a",
                surface: "#2e2c42",
                panel: "#2c2a3e",
                panelRaised: "#35314b",
                header: "#2f2d43",
                tableHeader: "#322f48",
                border: "#6e6a86",
                borderSoft: "#54516b",
                text: "#e5e4f5",
                mutedText: "#e5e5e9",
                accent: "#c4a9e5",
                accentText: "#000000",
                accentSoft: "#6d5f83",
                accentStrong: "#c4a9e5",
                link: "#c4a9e5",
                danger: "#dd7d98",
                dangerSoft: "#7a4a60",
                dangerStrong: "#dd7d98",
                rowAlt: "#2d2b40",
                rowSelected: "#6d5f83"
            },
            "rose-pine-dawn": {
                isDark: false,
                window: "#faf4ed",
                surface: "#f4efe8",
                panel: "#f6f1ea",
                panelRaised: "#f3ece3",
                header: "#f5efe8",
                tableHeader: "#f4ede5",
                border: "#9893a5",
                borderSoft: "#d0caca",
                text: "#575279",
                mutedText: "#64617a",
                accent: "#907aa9",
                accentText: "#000000",
                accentSoft: "#e4dede",
                accentStrong: "#907aa9",
                link: "#7a678f",
                danger: "#b4637a",
                dangerSoft: "#eadeda",
                dangerStrong: "#b4637a",
                rowAlt: "#f5f0e9",
                rowSelected: "#e7e1e0"
            },
            "primer-dark": {
                isDark: true,
                window: "#282c32",
                surface: "#303132",
                panel: "#2c2f32",
                panelRaised: "#303438",
                header: "#2e3034",
                tableHeader: "#2f3237",
                border: "#484f58",
                borderSoft: "#3c4249",
                text: "#d7dbdf",
                mutedText: "#d9dbdd",
                accent: "#7fa9d8",
                accentText: "#000000",
                accentSoft: "#4d6078",
                accentStrong: "#7fa9d8",
                link: "#7fa9d8",
                danger: "#e19590",
                dangerSoft: "#7a5554",
                dangerStrong: "#e19590",
                rowAlt: "#2e3032",
                rowSelected: "#4d6078"
            },
            "primer-light": {
                isDark: false,
                window: "#e1e4e8",
                surface: "#f5f6f7",
                panel: "#eceef0",
                panelRaised: "#e2e5e8",
                header: "#e9ebed",
                tableHeader: "#e5e7ea",
                border: "#959da5",
                borderSoft: "#c4c8cd",
                text: "#2f363d",
                mutedText: "#444d56",
                accent: "#3369a6",
                accentText: "#ffffff",
                accentSoft: "#dfe3ea",
                accentStrong: "#3369a6",
                link: "#3266a2",
                danger: "#cd4451",
                dangerSoft: "#eee3e4",
                dangerStrong: "#cd4451",
                rowAlt: "#f1f2f4",
                rowSelected: "#e3e7ec"
            },
            "oxocarbon-light": {
                isDark: false,
                window: "#dde1e6",
                surface: "#f2f4f8",
                panel: "#e9ecf0",
                panelRaised: "#d7dce3",
                header: "#e3e6ec",
                tableHeader: "#dde1e7",
                border: "#a1acba",
                borderSoft: "#c1c8d2",
                text: "#525f70",
                mutedText: "#546172",
                accent: "#4773c6",
                accentText: "#ffffff",
                accentSoft: "#dde2ef",
                accentStrong: "#4773c6",
                link: "#3b61a7",
                danger: "#ecd2df",
                dangerSoft: "#f0e7ee",
                dangerStrong: "#e1d6de",
                rowAlt: "#eef0f4",
                rowSelected: "#e1e5f1"
            },
            // Python theme imports (ipsis litteris from utils/themes.py THEME_ROLES).
            // Suffix "py" to distinguish from the C++ originals until refined.
            // Mapping: accent->accent, accent_soft->accentSoft, label_color->text,
            // support_text_color->mutedText, panel_bg->panel, panel_border->border,
            // input_bg->surface, input_border_focus->accentStrong, tag_pressed->panelRaised.
            // Roles without Python source (danger*, link, header, tableHeader,
            // borderSoft, rowAlt, rowSelected, accentText) are derived to keep
            // the UI functional.
            "grayscalepy": {
                isDark: true,
                window: "#2b2e33",
                surface: "#2f3238",
                panel: "#2b2e33",
                panelRaised: "#3a3d44",
                header: "#2b2e33",
                tableHeader: "#2b2e33",
                border: "#4a4d52",
                borderSoft: "#3a3d44",
                text: "#f0f0f0",
                mutedText: "#cdd0d4",
                accent: "#e6e6e6",
                accentText: "#1c1c1c",
                accentSoft: "#cfd3d6",
                accentStrong: "#e6e6e6",
                link: "#cfd3d6",
                danger: "#ff9a9a",
                dangerSoft: "#4a2d2d",
                dangerStrong: "#ffb8b8",
                rowAlt: "#31343a",
                rowSelected: "#3a3d44"
            },
            "windows7py": {
                isDark: false,
                window: "#f8fbff",
                surface: "#ffffff",
                panel: "#f8fbff",
                panelRaised: "#ffffff",
                header: "#f8fbff",
                tableHeader: "#f8fbff",
                border: "#d8e5fb",
                borderSoft: "#e8f0fd",
                text: "#1a1a1a",
                mutedText: "#3c4a6f",
                accent: "#2b6cc0",
                accentText: "#ffffff",
                accentSoft: "#4b76c2",
                accentStrong: "#2b6cc0",
                link: "#2b6cc0",
                danger: "#b42318",
                dangerSoft: "#f0d6d2",
                dangerStrong: "#8f1b12",
                rowAlt: "#f0f7ff",
                rowSelected: "#d9ecff"
            },
            "classicopy": {
                isDark: false,
                window: "#f6f5f4",
                surface: "#fdfdfd",
                panel: "#f6f5f4",
                panelRaised: "#fdfdfd",
                header: "#f6f5f4",
                tableHeader: "#f6f5f4",
                border: "#d7d4d1",
                borderSoft: "#e6e3df",
                text: "#2e3436",
                mutedText: "#4c5153",
                accent: "#3584e4",
                accentText: "#ffffff",
                accentSoft: "#5a96e9",
                accentStrong: "#3584e4",
                link: "#3584e4",
                danger: "#b42318",
                dangerSoft: "#f8d7d2",
                dangerStrong: "#8f1b12",
                rowAlt: "#f0efed",
                rowSelected: "#d9ecff"
            },
            "gruvboxpy": {
                isDark: true,
                window: "#3c3836",
                surface: "#3c3836",
                panel: "#3c3836",
                panelRaised: "#504945",
                header: "#3c3836",
                tableHeader: "#3c3836",
                border: "#665c54",
                borderSoft: "#504945",
                text: "#ebdbb2",
                mutedText: "#d5c4a1",
                accent: "#fabd2f",
                accentText: "#282828",
                accentSoft: "#ebdbb2",
                accentStrong: "#fabd2f",
                link: "#fecc55",
                danger: "#ff7d6d",
                dangerSoft: "#3a2220",
                dangerStrong: "#ffa090",
                rowAlt: "#32302f",
                rowSelected: "#504945"
            },
            "darkpy": {
                isDark: true,
                window: "#2a2a2a",
                surface: "#2b2b2b",
                panel: "#2a2a2a",
                panelRaised: "#333333",
                header: "#2a2a2a",
                tableHeader: "#2a2a2a",
                border: "#4d4d4d",
                borderSoft: "#3f3f3f",
                text: "#f0f0f0",
                mutedText: "#c2c2c2",
                accent: "#7a7a7a",
                accentText: "#ffffff",
                accentSoft: "#9c9c9c",
                accentStrong: "#4a90e2",
                link: "#9bb8d4",
                danger: "#ff8a80",
                dangerSoft: "#552b31",
                dangerStrong: "#ff8181",
                rowAlt: "#252525",
                rowSelected: "#3f3f3f"
            },
            "draculapy": {
                isDark: true,
                window: "#303446",
                surface: "#303446",
                panel: "#303446",
                panelRaised: "#44475a",
                header: "#303446",
                tableHeader: "#303446",
                border: "#6272a4",
                borderSoft: "#44475a",
                text: "#f8f8f2",
                mutedText: "#bcb0ff",
                accent: "#bd93f9",
                accentText: "#282a36",
                accentSoft: "#c7b3ff",
                accentStrong: "#bd93f9",
                link: "#bd93f9",
                danger: "#ff6e6e",
                dangerSoft: "#5a2a35",
                dangerStrong: "#ff8a80",
                rowAlt: "#303241",
                rowSelected: "#44475a"
            },
            "solarized-darkpy": {
                isDark: true,
                window: "#002b36",
                surface: "#073642",
                panel: "#002b36",
                panelRaised: "#073642",
                header: "#002b36",
                tableHeader: "#073642",
                border: "#586e75",
                borderSoft: "#174652",
                text: "#eee8d5",
                mutedText: "#93a1a1",
                accent: "#268bd2",
                accentText: "#002b36",
                accentSoft: "#93a1a1",
                accentStrong: "#2aa198",
                link: "#2aa198",
                danger: "#ff6b5f",
                dangerSoft: "#3a1f1d",
                dangerStrong: "#ff8a7d",
                rowAlt: "#003845",
                rowSelected: "#073642"
            },
            "solarized-lightpy": {
                isDark: false,
                window: "#fdf6e3",
                surface: "#f5ecd3",
                panel: "#fdf6e3",
                panelRaised: "#f5ecd3",
                header: "#fdf6e3",
                tableHeader: "#f5ecd3",
                border: "#d9d1be",
                borderSoft: "#e7dfc6",
                text: "#586e75",
                mutedText: "#657b83",
                accent: "#268bd2",
                accentText: "#fdf6e3",
                accentSoft: "#859900",
                accentStrong: "#268bd2",
                link: "#268bd2",
                danger: "#b42318",
                dangerSoft: "#f2d8cf",
                dangerStrong: "#8f1b12",
                rowAlt: "#f8f1da",
                rowSelected: "#e7dfc6"
            },
            "mint-lightpy": {
                isDark: false,
                window: "#eef6f4",
                surface: "#ffffff",
                panel: "#eef6f4",
                panelRaised: "#ffffff",
                header: "#e6f1ef",
                tableHeader: "#e6f1ef",
                border: "#d4e5e1",
                borderSoft: "#e6f1ef",
                text: "#233138",
                mutedText: "#4b5b61",
                accent: "#2f8f83",
                accentText: "#eef6f4",
                accentSoft: "#6fc5b6",
                accentStrong: "#185e56",
                link: "#21796f",
                danger: "#b42318",
                dangerSoft: "#f8d7d2",
                dangerStrong: "#8f1b12",
                rowAlt: "#e6f1ef",
                rowSelected: "#d9f1ec"
            },
            "paperpy": {
                isDark: false,
                window: "#f5f2e9",
                surface: "#ffffff",
                panel: "#f5f2e9",
                panelRaised: "#ffffff",
                header: "#efe9dc",
                tableHeader: "#efe9dc",
                border: "#e0d7c7",
                borderSoft: "#efe9dc",
                text: "#3b3a36",
                mutedText: "#6f6559",
                accent: "#c07a3a",
                accentText: "#ffffff",
                accentSoft: "#d7b08a",
                accentStrong: "#7a4314",
                link: "#8a4f18",
                danger: "#b42318",
                dangerSoft: "#efd7ce",
                dangerStrong: "#8f1b12",
                rowAlt: "#efe9dc",
                rowSelected: "#e6dccb"
            },
            "tokyo-nightpy": {
                isDark: true,
                window: "#1f2335",
                surface: "#1f2335",
                panel: "#1f2335",
                panelRaised: "#24283b",
                header: "#1f2335",
                tableHeader: "#24283b",
                border: "#394260",
                borderSoft: "#2f354d",
                text: "#c0caf5",
                mutedText: "#9aa5d0",
                accent: "#7aa2f7",
                accentText: "#16161e",
                accentSoft: "#9fb4ff",
                accentStrong: "#7aa2f7",
                link: "#9fb4ff",
                danger: "#f7768e",
                dangerSoft: "#4f2d3a",
                dangerStrong: "#ff9bab",
                rowAlt: "#1f2335",
                rowSelected: "#24283b"
            },
            "catppuccinpy": {
                isDark: true,
                window: "#1e1e2e",
                surface: "#181825",
                panel: "#1e1e2e",
                panelRaised: "#313244",
                header: "#313244",
                tableHeader: "#313244",
                border: "#585b70",
                borderSoft: "#45475a",
                text: "#f5e0dc",
                mutedText: "#e8d7ff",
                accent: "#cba6f7",
                accentText: "#1e1e2e",
                accentSoft: "#f2d0ff",
                accentStrong: "#ddb6ff",
                link: "#cba6f7",
                danger: "#f38ba8",
                dangerSoft: "#513244",
                dangerStrong: "#ffb3c4",
                rowAlt: "#313244",
                rowSelected: "#45475a"
            },
            "nordpy": {
                isDark: true,
                window: "#2e3440",
                surface: "#3b4252",
                panel: "#2e3440",
                panelRaised: "#3b4252",
                header: "#303747",
                tableHeader: "#3b4252",
                border: "#4c566a",
                borderSoft: "#434c5e",
                text: "#e5e9f0",
                mutedText: "#d8dee9",
                accent: "#88c0d0",
                accentText: "#2e3440",
                accentSoft: "#81a1c1",
                accentStrong: "#9bd4e4",
                link: "#88c0d0",
                danger: "#d77a83",
                dangerSoft: "#3a2327",
                dangerStrong: "#ec9aa2",
                rowAlt: "#303747",
                rowSelected: "#3b4252"
            }
        })
    // The palette of the theme of the program, then the colors a theme of the user changes, then
    // the colors on test.
    readonly property var palette: Object.assign({}, palettes[baseThemeName] || palettes["classico"], userTheme(themeName) ? userTheme(themeName).colors : {}, testColors)
    readonly property bool dark: palette.isDark

    readonly property color window: palette.window
    readonly property color surface: palette.surface
    readonly property color panel: palette.panel
    readonly property color panelRaised: palette.panelRaised
    readonly property color header: palette.header
    readonly property color tableHeader: palette.tableHeader
    readonly property color border: palette.border
    readonly property color borderSoft: palette.borderSoft
    readonly property color text: palette.text
    readonly property color mutedText: palette.mutedText
    readonly property color accent: palette.accent
    readonly property color accentText: palette.accentText
    readonly property color accentSoft: palette.accentSoft
    readonly property color accentStrong: palette.accentStrong
    readonly property color link: palette.link
    readonly property color danger: palette.danger
    readonly property color dangerSoft: palette.dangerSoft
    readonly property color dangerStrong: palette.dangerStrong
    readonly property color rowAlt: palette.rowAlt
    readonly property color rowSelected: palette.rowSelected
    // Split view handles (owner 2026-12-04): a shade darker than the window and a lighter middle
    // line, close to the background with a glossy look.
    readonly property color splitHandle: Qt.darker(window, dark ? 1.3 : 1.1)
    readonly property color splitHandleSheen: Qt.lighter(splitHandle, dark ? 1.4 : 1.06)
    // Categorical colors for chart series without a color of their own; the same on every theme.
    readonly property var chartSeriesColors: ["#4c78a8", "#f58518", "#54a24b", "#e45756", "#72b7b2", "#b279a2", "#eeca3b", "#9d755d", "#ff9da6", "#17becf", "#2f4b7c", "#8c6d31"]
    // Owner 2026-12-04: colors of a data state on the indicator cards, from the chart palette:
    // green with none late, red with some; blue marks what is not a state.
    readonly property color stateOk: chartSeriesColors[2]
    readonly property color stateLate: chartSeriesColors[3]
    readonly property color stateNone: chartSeriesColors[0]
    // Owner 2026-12-04 (item 8): yellow up to 5% late, orange up to 15%, red above.
    readonly property color stateWarning: chartSeriesColors[6]
    readonly property color stateAlert: chartSeriesColors[1]

    // The color of a data state given by the view model ("ok", "warning", "alert", "late" or
    // "none").
    function dataStateColor(state) {
        switch (state) {
        case "ok":
            return stateOk;
        case "warning":
            return stateWarning;
        case "alert":
            return stateAlert;
        case "late":
            return stateLate;
        default:
            return stateNone;
        }
    }
    readonly property string fontFamily: Qt.platform.os === "windows" ? "Segoe UI" : Qt.platform.os === "linux" ? "DejaVu Sans" : "Arial"
    readonly property string fontFamilyMonospace: Qt.platform.os === "windows" ? "Consolas" : Qt.platform.os === "linux" ? "DejaVu Sans Mono" : "Menlo"
    readonly property int radius: 4
    readonly property int radiusSoft: 6
    // Owner 2026-12-17 (P193): an applied advanced filter is marked only by its highlight border,
    // 2 px wide so it stays distinct from the 1 px focus border where accent equals accentStrong.
    readonly property int borderWidth: 1
    readonly property int appliedBorderWidth: 2
    readonly property int gap: 8
    readonly property int cardGap: 10
    readonly property int cardPadding: 12 // between the border of a card and what it holds
    readonly property int controlHeight: 30
    readonly property int detailsLabelWidth: 190
    // Owner 2026-12-17 (P186): the short column name in ColumnConfigList keeps its 210 px (was a
    // loose number there); the whole name beside it fills the rest.
    readonly property int columnConfigLabelWidth: Math.round(210 * fontGrowth)
    // Owner 2026-12-17 (P188, a hard limit "ate de ataques"): the most characters a width
    // measurement reads from one text (best fit, details field names).
    readonly property int maxMeasuredLabelChars: 1000
    // Owner 2026-12-16 (P179 (2)): two standard box widths across every Preferencias tab
    // (regular for number, yes/no and compact choices; wide for Aparencia and Analises).
    readonly property int settingsBoxWidth: Math.round(186 * fontGrowth)
    readonly property int settingsWideBoxWidth: Math.round(244 * fontGrowth)
    readonly property int settingsNumberWidth: settingsBoxWidth // number boxes of the Preferencias tabs
    readonly property int listRowHeight: controlHeight + gap // rows of the field and column lists

    // Height of a list frame (a 1 px border around the rows) inside room: only whole rows, at
    // least one, so the last row on screen is never cut (F2-16).
    function wholeRowsHeight(room, rowHeight) {
        return Math.min(room, 2 + rowHeight * Math.max(1, Math.floor((room - 2) / rowHeight)));
    }

    // The widest of the labels with its colon: the label column of the compact details fields,
    // which never wraps a label (owner 2026-12-08, questionnaire 13).
    function detailsLabelFullWidth(metrics, labels) {
        let widest = 0;
        for (const label of labels)
            widest = Math.max(widest, metrics.advanceWidth(label + ":"));
        return Math.ceil(widest) + 2;
    }

    // Details label column: the widest label on screen with its colon, never past 40% of
    // the row, so no label is cut while there is room (a longer one wraps).
    function detailsLabelColumnWidth(metrics, labels, rowWidth) {
        return Math.min(detailsLabelFullWidth(metrics, labels), Math.floor(rowWidth * 0.4));
    }

    // A text of the database in a label of one line. A line break makes Qt draw two lines, out of
    // place and without the "..." at the end.
    function oneLine(text) {
        return String(text ?? "").replace(/\s*[\r\n]+\s*/g, " ").trim();
    }

    // Measures plain text width with a hidden Text/Label item, capping input length for safety.
    function measurePlainTextWidth(probeItem, text) {
        if (text === undefined || text === null)
            return 0;
        const value = String(text);
        if (value.length === 0)
            return 0;
        probeItem.text = value.length > maxMeasuredLabelChars ? value.slice(0, maxMeasuredLabelChars) : value;
        return probeItem.implicitWidth;
    }
    readonly property int relationNodeMinWidth: 92
    readonly property int relationNodeHeight: 40
    readonly property int bottomPaneMinHeight: 280
    readonly property int bottomPaneMaxHeight: 380
    readonly property real bottomPaneHeightRatio: 0.34
    // Split "a" of the main window (owner 2026-12-03, tests/smoke/LayoutLab.qml): a lower band
    // with one line per filter, 258 of 940 px; split "b": the filters band under the table.
    readonly property int bottomPaneCompactMinHeight: 200
    readonly property int bottomPaneCompactMaxHeight: 320
    readonly property real bottomPaneCompactHeightRatio: 0.275
    readonly property int filterBandMinHeight: 160
    readonly property int filterBandMaxHeight: 260
    readonly property real filterBandHeightRatio: 0.2

    // ---------------------------------------------------------------------------
    // TypeScale - modular scale (base 12px, ratio 8:9 = 1.125, data-dense UI).
    // Every font.pixelSize in the app must reference one of these. No literal
    // font sizes in component bodies.
    // Base 12px is intentional for the dense SSA table UI.
    // ---------------------------------------------------------------------------
    // Owner 2026-12-03: the font size option of Aparencia ("small", "normal", "large", "larger",
    // UiSettingsViewModel.fontSize) moves the whole scale together, and no text is smaller than
    // 11 px: the 10 px caption is gone. "normal" keeps the sizes below. Owner 2026-12-20 (P157
    // (13)): "largest", one step above "larger".
    property string fontSize: "normal"
    readonly property real fontScale: fontSize === "small" ? 0.92 : fontSize === "large" ? 1.15 : fontSize === "larger" ? 1.3 : fontSize === "largest" ? 1.45 : 1.0
    // Rule 40 (owner answer "a", 2026-12-03): no text is smaller than this.
    readonly property int minimumFontSize: 11
    // Sizes that grow with a bigger font and never shrink below the normal font (boxes, table rows).
    readonly property real fontGrowth: Math.max(1, fontScale)
    readonly property int fontSizeCaption: Math.max(minimumFontSize, Math.round(11 * fontScale)) // badges, micro metadata
    readonly property int fontSizeMicro: Math.max(minimumFontSize, Math.round(11 * fontScale)) // ms(-1) - secondary value labels
    readonly property int fontSizeBody: Math.max(minimumFontSize, Math.round(12 * fontScale)) // ms(0) - body, inputs, base
    readonly property int fontSizeLabel: Math.max(minimumFontSize, Math.round(13 * fontScale)) // ms(1) - primary field labels
    readonly property int fontSizeTitle: Math.max(minimumFontSize, Math.round(14 * fontScale)) // ms(2) - card/section titles
    readonly property int fontSizeHeader: Math.max(minimumFontSize, Math.round(16 * fontScale)) // ms(3) - header/title text

    // P157 (13), rule 40: a column the user never widened (its width is the default) grows with the
    // font like the text in it; a width the user set stays as the user left it.
    // shortcut: a width the user set equal to the default reads as the default (as the 0.9.114 width
    // migration reads it); a saved "set by the user" mark per column would end that.
    function columnDisplayWidth(width, defaultWidth) {
        return typeof defaultWidth === "number" && width === defaultWidth ? Math.round(width * fontGrowth) : width;
    }

    // ---------------------------------------------------------------------------
    // SpacingScale - every margin/padding/spacing references these. Replaces
    // the ~16 distinct literals (0..26) that were scattered across components.
    // ---------------------------------------------------------------------------
    readonly property int spacingSm: 4
    readonly property int spacingMd: gap // 8 - alias of the canonical gap
    readonly property int spacingLg: 2 * gap // 16 - comfort room between groups of a bar; also the padding of a dialog (title, body, footer)
    readonly property int listFrameInset: 1 // inset inside a 1 px bordered list or table frame
    readonly property int filterPanelMargin: 10 // inner margin shared by Avancados and Por coluna, owner 2026-12-14
    readonly property int listColumnGap: spacingLg * 4 // 64 - gap between side-by-side list columns, owner 2026-12-09 and 2026-12-14
    readonly property int controlTextPadding: 10 // horizontal text inset inside inputs, combos and buttons

    // ---------------------------------------------------------------------------
    // ControlHeights - unified row/control heights. Ends the 26 vs 28 vs 24
    // misalignment between filter cards placed side by side in the grid.
    // ---------------------------------------------------------------------------
    readonly property int filterRowHeight: controlHeight - 2 // 28 - all filter cards
    readonly property int chipHeight: 26 // summary tag at normal density
    readonly property int chipHeightCompact: 24 // summary tag when >= 2 chips
    readonly property int statusShortcutHeight: 24 // status shortcut button
    readonly property int splitHandleThickness: 7 // thickness of a split view handle bar

    // ---------------------------------------------------------------------------
    // IconButton - owner 2026-12-03: every icon button is one of these two squares,
    // whatever the bar it sits in. The drawing has one size: a smaller one was hard to read.
    // ---------------------------------------------------------------------------
    readonly property int iconBox: 26 // beside inputs and in bars, at normal density
    readonly property int iconBoxSmall: 20 // inside a tab, a chip or a dense row
    readonly property int iconSize: 16 // the drawing, in both boxes
    readonly property int checkBoxSize: 16 // outer square of a check box
    readonly property int checkBoxMarkSize: 8 // inner mark of a checked check box
    readonly property int tabHeight: controlHeight // browser-style tab
    readonly property int tabSpacing: 2 // between browser-style tabs (SAM and search tabs)
    readonly property int chipFontSize: fontSizeBody // applied filter text, with one chip or many

    // ---------------------------------------------------------------------------
    // AnalyticsForm - owner 2026-12-08: a required field still missing wears two lines in the
    // accent color (items 1 and 2). Item 4 (nothing erased without a warning), assumed reading of
    // it: a checked item stays on screen when the lists no longer have it.
    // ---------------------------------------------------------------------------
    readonly property int requiredOutlineWidth: 1 // each of the two lines
    readonly property int requiredOutlineGap: 1 // between the two lines
    // Design recommendation, pending owner questionnaire A-Q1: the look of the old "ignored" list.
    readonly property real withoutDataOpacity: 0.55 // checked item the lists do not have
    readonly property int typedPeriodListsDelayMs: 250 // lists asked when year/week steps stop
    readonly property int slowLoadingDelayMs: 1000 // a load shows its indicator only after this
    readonly property int toolTipDelayMs: 400 // hover delay before showing a standard tooltip
    readonly property int analyticsCompactWidth: 900 // tab width below which analytics period controls switch to compact mode
    readonly property real analyticsCompactScale: 0.92 // width multiplier for analytics period controls below analyticsCompactWidth
    readonly property int analyticsCompactSpacing: Math.max(spacingSm, gap - 2) // spacing between analytics period controls below analyticsCompactWidth

    // ---------------------------------------------------------------------------
    // PopupMetrics - widths/heights/margins for value popups.
    // Widths are DATA-DRIVEN: measured from real max field widths in the SSA
    // database (run measurement via sqlite SELECT MAX(LENGTH(col)) before
    // changing these numbers). Three categories by data type, not by column:
    //   - code: short fixed codes (setor/situacao/localizacao/status), max 15 chars
    //   - name: long person names (solicitante/responsavel_*), max 43 chars
    //   - anomalia: code + long description, up to 78 chars (own category)
    // The "code" and "name" widths are NOT fixed here; callers derive them
    // from the trigger control width (combo Valor) or the card width so the
    // popup matches its source. Only anomalia (which needs a fixed minimum to
    // show the full sentence) has a fixed width here.
    // ---------------------------------------------------------------------------
    readonly property int popupMargin: 8 // edge margin when clamping to window
    readonly property int popupPadding: 10 // inner padding of value and selector popups
    readonly property int popupAnomaliaWidth: 520 // anomalia (up to 78 chars) - fixed minimum
    readonly property int toolTipMaxWidth: popupAnomaliaWidth // widest tooltip; the text wraps between words past it (owner 2026-12-18, P192): the width of the long-text value popup
    // Upper bound for standard code/name popups. The actual width is resolved
    // from the runtime maximum value length by valuePopupWidth().
    readonly property int popupNameValueWidth: Math.min(popupAnomaliaWidth, Math.max(popupMultiSelectMinWidth, 43 * popupGlyphWidthPx + popupMultiSelectMinWidth - 90))
    readonly property int popupMaxHeight: 360 // hard cap so popups fit small windows
    readonly property int popupPreferredHeight: 360 // preferred multi-select height
    readonly property int popupMinContentHeight: 120 // min height for list popups (multi-select)
    readonly property int popupOptionRowHeight: 22 // height of one option row in value-filter popups
    // Average glyph width for fontSizeMicro (11px). Measured from the SSA
    // data: a 43-char name renders ~284px wide, so ~6.6px/char at this font.
    readonly property real popupGlyphWidthPx: 6.6
    // A chart legend entry shows the longest measured person name (43 chars) before eliding.
    readonly property int chartLegendTextMaxWidth: Math.ceil(43 * popupGlyphWidthPx)
    // Minimum width of the multi-select popup so its fixed content always fits:
    // value label (~90) + Incluir column (choiceColumnWidth) + Excluir column
    // (choiceColumnWidth) + spacing (3 gaps) + popup padding (2*10).
    readonly property int popupMultiSelectMinWidth: 90 + choiceColumnWidth * 2 + 8 * 3 + popupPadding * 2
    // Limpar and Aplicar action buttons in the multi-select popup share one
    // width so the header stays balanced.
    readonly property int popupActionButtonWidth: Math.round(64 * fontGrowth)
    // Owner 2026-12-16 (P157 (2)): stage card SSA list popup sizing (initial chosen max width).
    readonly property int stageSsaListPopupMinWidth: 320
    readonly property int stageSsaListPopupMaxWidth: 680
    readonly property int stageSsaListNumberWidth: 96
    // Owner 2026-12-17 (P182): overdue square column, sort chevron and fixed-length location column.
    // The sizes below and the sample are design choices, not asked to the owner (shown to him in
    // the questionnaire of 2026-12-17).
    readonly property int stageSsaListStatusWidth: 14 // fixed first column for the stage SSA status square
    readonly property int stageSsaListStatusSquareSize: 8 // side of the small status square inside the status column
    readonly property int stageSsaListSortArrowSize: 12 // small chevron icon after a sorted column header
    readonly property string stageSsaListLocationSample: "M000M000" // fixed 8-char location code sample (widest format letters)
    readonly property int stageSsaListLocationPadding: gap // breathing room after the fixed-width location column

    // ---------------------------------------------------------------------------
    // FilterMetrics - geometry of the advanced filter cards. Replaces literals
    // like choiceColumnWidth: 52, commandWidth: 30, operatorWidth: 32.
    // ---------------------------------------------------------------------------
    // Grid of the advanced filter cards (owner 2026-12-03, one line per card):
    // AdvancedTextFilterGrid fits as many columns (at most filterCardMaxColumns)
    // as hold the label column plus the controls floor below. Owner 2026-12-04: no
    // label column; the widest field name in its short form takes its place.
    readonly property int filterCardMinWidth: 180 // floor so internal buttons fit
    readonly property int filterCardMaxColumns: 5
    readonly property int choiceColumnWidth: 52 // Incluir/Excluir checkbox column
    readonly property int commandWidth: 30 // "..." action button width
    readonly property int filterCommandWidth: 22 // compact x and ... filter commands
    readonly property int operatorWidth: 32 // operator combo (=, !=)
    readonly property int operatorPopupWidth: 96 // operator combo popup width
    readonly property int valueMinWidth: 82 // value combo minimum width
    readonly property int valuePreferredWidth: 96 // value combo preferred floor
    readonly property real valuePreferredRatio: 0.32 // value combo share of cardWidth
    readonly property int applyButtonWidth: 88 // "Aplicar" button in popups
    readonly property int weekFieldWidth: 70 // narrowest week/year field in the week filter cards (was 72 and unused; the cards had 70 written in place)
    // The narrowest controls of a week filter card after its label, all of fixed width: the two week
    // fields, the reserved "..." column, the clear button (counted while hidden, so applying a range
    // never reflows the grid) and the 4 gaps between those 5 controls (2026-12-16).
    readonly property int weekCardControlsMinWidth: 2 * weekFieldWidth + 2 * iconBoxSmall + 4 * spacingSm

    // ---------------------------------------------------------------------------
    // ChipMetrics - summary tag sizing. A tag is as wide as its text and its remove mark, an
    // icon button of the small box (owner 2026-12-04).
    // ---------------------------------------------------------------------------
    readonly property int chipLabelMargin: 8
    readonly property int chipRemoveTooltipTimeoutMs: 10000

    // ---------------------------------------------------------------------------
    // FilterSummaryBarMetrics - active-filter summary bar geometry.
    // ---------------------------------------------------------------------------
    readonly property int summaryMinWidth: 220 // minimum scroll area for the tag row
    readonly property int summaryClearButtonOffset: 12 // clearance after the clear button
    readonly property int summaryTagSpacing: 6 // spacing between summary tags
    readonly property int summaryLeftMargin: 4
    readonly property int filtersButtonWidth: 96 // width of the Filtros button and its slot in the search bar
    // Frame border: normal vs thicker when any exclusion (!) is active.
    // Border is drawn inside the bar bounds so status-shortcut spacing is untouched.
    readonly property int summaryBorderWidth: 1
    readonly property int summaryBorderWidthExcluded: 2

    // ---------------------------------------------------------------------------
    // WindowMetrics - clamp windows/dialogs to the available desktop area so
    // they never overflow small laptop screens (e.g. 1366x768).
    // ---------------------------------------------------------------------------
    readonly property int windowEdgeMargin: 24 // clearance from desktop edge
    readonly property int detailsWindowPreferredWidth: 885
    readonly property int detailsWindowPreferredHeight: 900
    readonly property int detailsWindowMinWidth: 880
    readonly property int detailsWindowMinHeight: 700
    readonly property int themeDialogPreferredWidth: 560
    readonly property int themeDialogPreferredHeight: 460
    readonly property int themeDialogMinWidth: 520
    readonly property int themeDialogMinHeight: 420
    readonly property int dialogFrameMargin: 10 // margin from a dialog window edge to its outer panel
    readonly property int dialogContentMargin: 14 // margin from a dialog panel border to its inner content

    // Clamp a preferred dimension to the available desktop area, leaving room
    // for windowEdgeMargin on both sides.
    function clampedWindowDimension(available, preferred, minimum) {
        const capped = Math.min(preferred, available - windowEdgeMargin * 2);
        return Math.max(minimum, capped);
    }

    // ---------------------------------------------------------------------------
    // StatusShortcutMetrics - status shortcut strip geometry.
    // ---------------------------------------------------------------------------
    readonly property int shortcutSpacing: 3
    readonly property int shortcutGap: 2 // popup y offset below the strip
    readonly property int statusShortcutPreferredWidth: 48 // preferred width of one status shortcut button
    readonly property int statusShortcutMinWidth: 38 // minimum width of one status shortcut button before compact scale
    // Owner 2026-12-15 (questionnaire item 4): single-step scale for PagerQuickFilters when the
    // whole row (page arrows, page-size spin box, all 26 status shortcuts at 38 px minimum and
    // the sector filter) would clip. At Main.minimumWidth (1180 px), Main (16 px) and
    // SearchAndPager (16 normal / 20 comfortable) margins leave 1148 px (1144 px comfortable).
    // Unscaled minimum width: 2*26 + 58 + (26*38 + 25*3 + 8 = 1071) + 31..35 ("Setor:" at 12 px)
    // + 104 + 5*8 (Theme.gap) = 1356..1360 px, plus the sector retry button (26 + 8 px) while the
    // sector list fails to load = 1390..1394 px. 0.82 is the largest two-decimal factor that fits
    // that worst case (1148 / 0.82 = 1400 px, 1144 / 0.82 = 1395.1 px; 0.83 gives 1383.1 px).
    // 0.84 (first value) still cut "STE" with the retry button shown (popup-smoke-1180 capture).
    readonly property real pagerRowCompactScale: 0.82

    // ---------------------------------------------------------------------------
    // ScrollBarMetrics - owner 2026-12-17 (P187, "ambos"): keep the discreet 6 px
    // Fusion handle at rest, widen the transparent grab padding around it, and grow
    // the handle while hovered or pressed. The active handle thickness (10 px) and
    // grab padding (5 px) are design choices, not asked to the owner.
    // ---------------------------------------------------------------------------
    readonly property int scrollBarHandleThickness: 6
    readonly property int scrollBarHandleActiveThickness: 10
    readonly property int scrollBarGrabPadding: 5

    readonly property var themeOptions: ["system", "ssa-dark", "classico", "mint-light", "paper", "solarized-light", "windows7", "catppuccin", "dark", "dracula", "grayscale", "gruvbox", "nord", "solarized-dark", "tokyo-night", "ayu-light", "ayu-mirage", "flexoki-dark", "flexoki-light", "kanagawa", "kanagawa-dragon", "rose-pine", "rose-pine-moon", "rose-pine-dawn", "primer-dark", "primer-light", "oxocarbon-light", "grayscalepy", "windows7py", "classicopy", "gruvboxpy", "darkpy", "draculapy", "solarized-darkpy", "solarized-lightpy", "mint-lightpy", "paperpy", "tokyo-nightpy", "catppuccinpy", "nordpy"]

    function densityValue(density, compactValue, normalValue, comfortableValue) {
        if (density === "normal") {
            return normalValue;
        }
        return density === "comfortable" ? comfortableValue : compactValue;
    }

    // ---------------------------------------------------------------------------
    // Popup clamping helpers. Single source of truth for keeping popups inside
    // the window/overlay. All return values are ABSOLUTE overlay coordinates
    // (callers must parent the popup to Overlay.overlay). Replaces the 3
    // divergent implementations that lived in AdvancedTextFilterCard,
    // AppComboBox and AdvancedReprogrammingFilterCard.
    // Callers resolve their own attached Overlay/Window (only valid in the
    // component scope) and pass primitives here, so the singleton never touches
    // attached properties it does not own.
    // ---------------------------------------------------------------------------
    // Horizontal: align the popup's RIGHT edge with the trigger's RIGHT edge
    // (originRightX), shifting left only when it would overflow the window.
    function clampedPopupX(boundsWidth, originRightX, popupWidth) {
        const preferredX = originRightX - popupWidth;
        const leftLimit = popupMargin;
        const rightLimit = boundsWidth - popupWidth - popupMargin;
        return Math.max(leftLimit, Math.min(preferredX, rightLimit));
    }

    // Vertical: open directly below the trigger, clamped to the window.
    function clampedPopupY(boundsHeight, originY, originHeight, popupHeight) {
        const preferredY = originY + originHeight + shortcutGap;
        const bottomLimit = boundsHeight - popupHeight - popupMargin;
        const topLimit = popupMargin;
        return Math.max(topLimit, Math.min(preferredY, bottomLimit));
    }

    // Export save dialogs suggest <base>-<yyyy-MM-dd_HH-mm-ss>.<suffix> in Documents, the pattern of
    // the import report: a new export never overwrites an earlier one (owner, 2026-11-24). ISO
    // time with ':' is not a valid Windows file name.
    function suggestedExportFile(baseName, suffix) {
        return StandardPaths.writableLocation(StandardPaths.DocumentsLocation) + "/" + baseName + "-" + Qt.formatDateTime(new Date(), "yyyy-MM-dd_HH-mm-ss") + "." + suffix;
    }

    function openExportDialog(dialog, baseName, suffix) {
        dialog.selectedFile = suggestedExportFile(baseName, suffix);
        dialog.open();
    }

    readonly property int offscreenExportX: -100000 // off-screen x for image export clones

    // Saves an image grabbed in QML. The app passes writer (C++ ChartImageExport: encodes and
    // writes on a worker, owner 2026-12-04); QML tests have no writer, so the grab result saves
    // itself there. done(ok) ends the export. The encoder reads the format from the extension.
    function writeGrabbedImage(writer, context, result, path, done) {
        const pngPath = ensureExportExtension(path, "png");
        if (typeof writer === "function")
            writer(context, result.image, pngPath, done);
        else
            done(result.saveToFile(pngPath));
    }

    // The path (or file URL) as given, or with the extension the user left out.
    function ensureExportExtension(path, extension) {
        const text = String(path);
        const suffix = "." + extension;
        return text.length === 0 || text.toLowerCase().endsWith(suffix) ? path : text + suffix;
    }

    // Opens a popup at a point of an item, in the window overlay (out of any clip), clamped to it.
    // The caller passes its Overlay.overlay: the attached property does not resolve in a singleton.
    function openPopupAt(popup, overlay, item, x, y) {
        const host = overlay !== null ? overlay : item;
        if (popup.parent !== host)
            popup.parent = host;
        const position = item.mapToItem(host, x, y);
        popup.x = clampedPopupX(host.width, position.x + popup.width, popup.width);
        popup.y = clampedPopupY(host.height, position.y, 0, popup.height);
        popup.open();
    }

    function clampedPopupHeight(boundsHeight, preferredHeight, minHeight) {
        const minH = minHeight !== undefined ? minHeight : popupMinContentHeight;
        return Math.max(minH, Math.min(preferredHeight, boundsHeight - popupMargin * 2));
    }

    // Height cap when the popup must open BELOW a trigger at originBottomY:
    // prefer opening below over clamping Y up. Falls back to preferredHeight
    // when there is plenty of room, otherwise shrinks to what fits below
    // (down to minHeight). Returns -1 if opening below cannot fit at all
    // (caller should then clamp Y up instead).
    function clampedPopupHeightBelow(boundsHeight, originBottomY, preferredHeight, minHeight) {
        const minH = minHeight !== undefined ? minHeight : popupMinContentHeight;
        const availableBelow = boundsHeight - originBottomY - popupMargin;
        if (availableBelow < minH)
            return -1;
        return Math.max(minH, Math.min(preferredHeight, availableBelow));
    }

    // Classify an advanced-filter column into a popup-width category based on
    // the data type it holds (measured from real max field widths). Categories:
    //   "code"     - short fixed codes (setor/situacao/localizacao/status)
    //   "name"     - long person names (solicitante/responsavel_*)
    //   "anomalia" - code + long description (own fixed width)
    // Single source of truth: add new columns here, not in each QML card.
    function valuePopupCategory(columnKey) {
        if (columnKey === "anomalia")
            return "anomalia";
        if (columnKey === "solicitante" || columnKey === "responsavel_programacao" || columnKey === "responsavel_execucao")
            return "name";
        return "code";
    }

    function valuePopupWidth(columnKey, maxValueLength, availableWidth) {
        const category = valuePopupCategory(columnKey);
        const normalizedLength = Math.max(0, Number(maxValueLength));
        const measuredWidth = Math.ceil(normalizedLength * popupGlyphWidthPx + popupMultiSelectMinWidth - 90);
        const categoryMaxWidth = category === "code" ? popupNameValueWidth : popupAnomaliaWidth;
        let resolvedWidth = Math.min(categoryMaxWidth, Math.max(popupMultiSelectMinWidth, measuredWidth));
        if (Number(availableWidth) > 0)
            resolvedWidth = Math.min(resolvedWidth, Math.max(0, Number(availableWidth) - popupMargin * 2));
        return Math.round(resolvedWidth);
    }

    function wcagLuminance(color) {
        function linearChannel(channel) {
            return channel <= 0.04045 ? channel / 12.92 : Math.pow((channel + 0.055) / 1.055, 2.4);
        }
        const value = Qt.color(color); // palette entries are "#rrggbb" strings
        return 0.2126 * linearChannel(value.r) + 0.7152 * linearChannel(value.g) + 0.0722 * linearChannel(value.b);
    }

    function contrastRatio(first, second) {
        const firstLuminance = wcagLuminance(first);
        const secondLuminance = wcagLuminance(second);
        return (Math.max(firstLuminance, secondLuminance) + 0.05) / (Math.min(firstLuminance, secondLuminance) + 0.05);
    }

    // colors: a palette other than the current theme (PNG export); the text candidates come from it.
    function readableText(background, preferred, colors) {
        if (preferred !== undefined && contrastRatio(preferred, background) >= 4.5)
            return preferred;
        const candidates = colors === undefined ? [text, accentText, panelRaised] : [colors.text, colors.accentText, colors.panelRaised];
        let best = candidates[0];
        let bestContrast = contrastRatio(best, background);
        for (let index = 1; index < candidates.length; ++index) {
            const candidateContrast = contrastRatio(candidates[index], background);
            if (candidateContrast > bestContrast) {
                best = candidates[index];
                bestContrast = candidateContrast;
            }
        }
        if (bestContrast >= 4.5)
            return best;
        const black = Qt.color("#000000");
        const white = Qt.color("#ffffff");
        return contrastRatio(black, background) >= contrastRatio(white, background) ? black : white;
    }

    function bottomPaneHeight(windowHeight) {
        return Math.max(bottomPaneMinHeight, Math.min(bottomPaneMaxHeight, Math.round(windowHeight * bottomPaneHeightRatio)));
    }

    function bottomPaneCompactHeight(windowHeight) {
        return Math.max(bottomPaneCompactMinHeight, Math.min(bottomPaneCompactMaxHeight, Math.round(windowHeight * bottomPaneCompactHeightRatio)));
    }

    function filterBandHeight(windowHeight) {
        return Math.max(filterBandMinHeight, Math.min(filterBandMaxHeight, Math.round(windowHeight * filterBandHeightRatio)));
    }
}
