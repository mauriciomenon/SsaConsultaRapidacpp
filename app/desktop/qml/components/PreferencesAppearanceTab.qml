// Aparencia tab of Preferencias: theme, density, font size and, in the tab itself, the list of
// themes beside the colors of the theme on screen (owner 2026-12-03, A25). Each choice is applied
// and saved at once.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

Rectangle {
    id: root
    required property var viewModel

    // Width of a combo that shows its longest choice whole (AppComboBox pads its text twice).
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

    color: Theme.surface
    border.color: Theme.border
    radius: Theme.radius

    component SettingsLabel: Label {
        color: Theme.text
        font.bold: true
        font.pixelSize: Theme.fontSizeLabel
    }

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
                Layout.preferredWidth: root.choiceComboWidth(themeCombo, Theme.themeOptions)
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

                Layout.preferredWidth: root.choiceComboWidth(densityCombo, densityLabels)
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

                Layout.preferredWidth: root.choiceComboWidth(fontSizeCombo, fontSizeLabels)
                model: fontSizeLabels
                currentIndex: fontSizeIndex >= 0 ? fontSizeIndex : fontSizeOptions.indexOf("normal")
                onActivated: function (index) {
                    root.viewModel.ui.fontSize = fontSizeOptions[index];
                }
            }
        }

        ThemeColorsEditor {
            Layout.fillWidth: true
            Layout.fillHeight: true
            selectedTheme: root.viewModel.ui.theme
            onThemePicked: function (theme) {
                root.viewModel.ui.theme = theme;
            }
        }

        PreferencesSectionDefaults {
            Layout.fillWidth: true
            preferenceFlow: root.viewModel.preferenceFlow
            section: "appearance"
        }
    }
}
