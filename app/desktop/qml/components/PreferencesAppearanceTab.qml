// Aparencia tab of Preferencias: theme, density, font size, screen split and filters, and the
// colors of the theme on screen (owner 2026-12-03, A25; 2026-12-07, the theme in the "Tema" box
// only). Each choice shows at once; the window footer applies or discards them.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

Rectangle {
    id: root
    required property var viewModel

    // Width of a combo that shows its longest choice whole (AppComboBox keeps twice its paddings
    // in its width).
    function choiceComboWidth(combo, choices) {
        // A binding follows properties, not advanceWidth(): until the metrics have the font of
        // the combo the measure is of another font, and reading it here measures again then.
        if (choiceMetrics.font.family !== combo.font.family || choiceMetrics.font.pixelSize !== combo.font.pixelSize)
            return combo.implicitWidth;
        let widest = 0;
        for (const choice of choices)
            widest = Math.max(widest, choiceMetrics.advanceWidth(choice));
        return Math.ceil(widest) + 2 + 2 * (combo.leftPadding + combo.rightPadding);
    }
    // Owner 2026-12-09: Tema, Densidade and Tamanho da fonte in one width (the widest of their
    // lists); only "Divisao da tela", far longer, keeps its own.
    readonly property int lookComboWidth: Math.max(choiceComboWidth(themeCombo, Theme.themeOptions), choiceComboWidth(densityCombo, densityCombo.densityLabels), choiceComboWidth(fontSizeCombo, fontSizeCombo.fontSizeLabels))

    color: Theme.surface
    border.color: Theme.border
    radius: Theme.radius

    FontMetrics {
        id: choiceMetrics
        font: themeCombo.font
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.cardPadding
        spacing: Theme.cardGap

        GridLayout {
            columns: 2
            columnSpacing: Theme.gap
            rowSpacing: Theme.gap

            SettingsLabel {
                text: "Tema"
            }
            AppComboBox {
                id: themeCombo
                objectName: "preferencesThemeCombo"
                Layout.preferredWidth: root.lookComboWidth
                model: Theme.themeOptions
                currentIndex: Theme.themeOptions.indexOf(root.viewModel.ui.theme) >= 0 ? Theme.themeOptions.indexOf(root.viewModel.ui.theme) : Theme.themeOptions.indexOf("system")
                onActivated: function (index) {
                    root.viewModel.ui.theme = Theme.themeOptions[index];
                }
            }

            SettingsLabel {
                text: "Densidade"
            }
            AppComboBox {
                id: densityCombo
                objectName: "preferencesDensityCombo"
                readonly property var densityOptions: ["compact", "normal", "comfortable"]
                // What the list shows for each stored value above, in the same order.
                readonly property var densityLabels: ["Compacta", "Normal", "Confortavel"]
                readonly property int densityIndex: densityOptions.indexOf(root.viewModel.ui.density)

                Layout.preferredWidth: root.lookComboWidth
                model: densityLabels
                currentIndex: densityIndex >= 0 ? densityIndex : densityOptions.indexOf("normal")
                onActivated: function (index) {
                    root.viewModel.ui.density = densityOptions[index];
                }
            }

            // Owner 2026-12-03: the whole family of text sizes moves together.
            SettingsLabel {
                text: "Tamanho da fonte"
            }
            AppComboBox {
                id: fontSizeCombo
                objectName: "preferencesFontSize"
                readonly property var fontSizeOptions: ["small", "normal", "large", "larger"]
                // What the list shows for each stored value above, in the same order.
                readonly property var fontSizeLabels: ["Pequena", "Normal", "Grande", "Maior"]
                readonly property int fontSizeIndex: fontSizeOptions.indexOf(root.viewModel.ui.fontSize)

                Layout.preferredWidth: root.lookComboWidth
                model: fontSizeLabels
                currentIndex: fontSizeIndex >= 0 ? fontSizeIndex : fontSizeOptions.indexOf("normal")
                onActivated: function (index) {
                    root.viewModel.ui.fontSize = fontSizeOptions[index];
                }
            }

            // Owner 2026-12-07 (questionnaire 3): the two choices of the Exibir menu, here too.
            SettingsLabel {
                text: "Divisao da tela"
            }
            AppComboBox {
                id: mainLayoutCombo
                objectName: "preferencesMainLayout"
                readonly property var layoutOptions: ["today", "a", "b", "b2"]
                // The names of the Exibir menu, in the same order.
                readonly property var layoutLabels: ["Detalhes e filtros embaixo", "Faixa de baixo menor (padrao)", "Detalhes na lateral direita", "Detalhes e filtros na lateral direita"]
                readonly property int layoutIndex: layoutOptions.indexOf(root.viewModel.ui.mainLayout)

                Layout.preferredWidth: root.choiceComboWidth(mainLayoutCombo, layoutLabels)
                model: layoutLabels
                currentIndex: layoutIndex >= 0 ? layoutIndex : layoutOptions.indexOf("a")
                onActivated: function (index) {
                    root.viewModel.ui.mainLayout = layoutOptions[index];
                }
            }

            SettingsLabel {
                text: "Filtros"
            }
            AppCheckBox {
                objectName: "preferencesFiltersVisible"
                text: "Exibir"
                checked: root.viewModel.ui.filtersVisible
                onToggled: root.viewModel.ui.filtersVisible = checked
            }
        }

        ThemeColorsEditor {
            Layout.fillWidth: true
            Layout.fillHeight: true
            listVisible: false
            selectedTheme: root.viewModel.ui.theme
            onThemePicked: function (theme) {
                root.viewModel.ui.theme = theme;
            }
        }
    }
}
