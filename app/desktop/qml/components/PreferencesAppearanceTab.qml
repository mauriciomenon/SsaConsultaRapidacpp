// Aparencia tab of Preferencias: theme, density, font size, screen split and filters, and the
// colors of the theme on screen (owner 2026-12-03, A25; 2026-12-07, the theme in the "Tema" box
// only). Each choice shows at once; the window footer applies or discards them.
// Owner 2026-12-09: the choices in two columns, every box of the same width, and "Filtros" a box
// like the others ("porque nao padronizou tudo com caixa de selecao").
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

Rectangle {
    id: root
    required property var viewModel

    // Owner 2026-12-09: a test of colors not saved goes when Preferencias closes.
    function dropColorTest() {
        colorsEditor.dropDraft();
    }

    color: Theme.surface
    border.color: Theme.border
    radius: Theme.radius

    // P157 (12): every selection box in Aparencia shares Theme.controlHeight.
    component AppearanceComboBox: AppComboBox {
        Layout.preferredWidth: Theme.settingsWideBoxWidth
        Layout.preferredHeight: Theme.controlHeight
        Layout.minimumHeight: Theme.controlHeight
        Layout.maximumHeight: Theme.controlHeight
        topPadding: 0
        bottomPadding: 0
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.cardPadding
        spacing: Theme.cardGap

        // Name and box, twice a row; the second column starts after the gap between parts.
        GridLayout {
            objectName: "appearanceChoices"
            columns: 4
            columnSpacing: Theme.gap
            rowSpacing: Theme.gap

            SettingsLabel {
                text: "Tema"
            }
            AppearanceComboBox {
                id: themeCombo
                objectName: "preferencesThemeCombo"
                model: Theme.allThemeOptions
                currentIndex: Theme.allThemeOptions.indexOf(root.viewModel.ui.theme) >= 0 ? Theme.allThemeOptions.indexOf(root.viewModel.ui.theme) : Theme.allThemeOptions.indexOf("system")
                onActivated: function (index) {
                    root.viewModel.ui.theme = Theme.allThemeOptions[index];
                }
            }

            // Owner 2026-12-07 (questionnaire 3): the two choices of the Exibir menu, here too.
            SettingsLabel {
                Layout.leftMargin: 2 * Theme.cardPadding - Theme.gap
                text: "Divisão da tela"
            }
            AppearanceComboBox {
                id: mainLayoutCombo
                objectName: "preferencesMainLayout"
                readonly property var layoutOptions: ["today", "a", "b", "b2"]
                // The names of the Exibir menu, in the same order.
                readonly property var layoutLabels: ["Detalhes e filtros embaixo", "Faixa de baixo menor (padrão)", "Detalhes na lateral direita", "Detalhes e filtros na lateral direita"]
                readonly property int layoutIndex: layoutOptions.indexOf(root.viewModel.ui.mainLayout)

                model: layoutLabels
                currentIndex: layoutIndex >= 0 ? layoutIndex : layoutOptions.indexOf("a")
                onActivated: function (index) {
                    root.viewModel.ui.mainLayout = layoutOptions[index];
                }
            }

            SettingsLabel {
                text: "Densidade"
            }
            AppearanceComboBox {
                id: densityCombo
                objectName: "preferencesDensityCombo"
                readonly property var densityOptions: ["compact", "normal", "comfortable"]
                // What the list shows for each stored value above, in the same order.
                readonly property var densityLabels: ["Compacta", "Normal", "Confortável"]
                readonly property int densityIndex: densityOptions.indexOf(root.viewModel.ui.density)

                model: densityLabels
                currentIndex: densityIndex >= 0 ? densityIndex : densityOptions.indexOf("normal")
                onActivated: function (index) {
                    root.viewModel.ui.density = densityOptions[index];
                }
            }

            SettingsLabel {
                Layout.leftMargin: 2 * Theme.cardPadding - Theme.gap
                text: "Filtros"
            }
            AppearanceComboBox {
                id: filtersCombo
                objectName: "preferencesFiltersVisible"
                readonly property var filterLabels: ["Exibir", "Ocultar"]

                model: filterLabels
                currentIndex: root.viewModel.ui.filtersVisible ? 0 : 1
                onActivated: function (index) {
                    root.viewModel.ui.filtersVisible = index === 0;
                }
            }

            // Owner 2026-12-03: the whole family of text sizes moves together.
            SettingsLabel {
                text: "Tamanho da fonte"
            }
            AppearanceComboBox {
                id: fontSizeCombo
                objectName: "preferencesFontSize"
                readonly property var fontSizeOptions: ["small", "normal", "large", "larger"]
                // What the list shows for each stored value above, in the same order.
                readonly property var fontSizeLabels: ["Pequena", "Normal", "Grande", "Maior"]
                readonly property int fontSizeIndex: fontSizeOptions.indexOf(root.viewModel.ui.fontSize)

                model: fontSizeLabels
                currentIndex: fontSizeIndex >= 0 ? fontSizeIndex : fontSizeOptions.indexOf("normal")
                onActivated: function (index) {
                    root.viewModel.ui.fontSize = fontSizeOptions[index];
                }
            }
        }

        ThemeColorsEditor {
            id: colorsEditor
            Layout.fillWidth: true
            Layout.fillHeight: true
            viewModel: root.viewModel
            listVisible: false
            selectedTheme: root.viewModel.ui.theme
            onThemePicked: function (theme) {
                root.viewModel.ui.theme = theme;
            }
        }
    }
}
