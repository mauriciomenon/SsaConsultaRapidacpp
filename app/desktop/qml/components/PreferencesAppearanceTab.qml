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
    // Owner 2026-12-20 (P157 (9)): the bottom band of the main window, as Main gives it: the
    // height shown now, the most it can take, and whether a height is kept (the details below).
    property int bottomPaneShownHeight: 0
    property int bottomPaneMaximumHeight: 0
    property bool bottomPaneHeightKept: true
    readonly property string bottomPaneHelp: "Segue a janela (padrão): a faixa de baixo muda de altura com a janela. Fixa em px: fica com a altura em pixels; arrastar a divisória acima da faixa também grava a altura. Só vale com os detalhes embaixo (Divisão da tela)."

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
                // Owner 2026-12-20 (P157 (13)): one step above "Maior"; its name "Muito grande" is a
                // design choice, not asked to the owner.
                readonly property var fontSizeOptions: ["small", "normal", "large", "larger", "largest"]
                // What the list shows for each stored value above, in the same order.
                readonly property var fontSizeLabels: ["Pequena", "Normal", "Grande", "Maior", "Muito grande"]
                readonly property int fontSizeIndex: fontSizeOptions.indexOf(root.viewModel.ui.fontSize)

                model: fontSizeLabels
                currentIndex: fontSizeIndex >= 0 ? fontSizeIndex : fontSizeOptions.indexOf("normal")
                onActivated: function (index) {
                    root.viewModel.ui.fontSize = fontSizeOptions[index];
                }
            }

            // Owner 2026-12-20 (P157 (9)): the height a drag of the band saves, here too, in the
            // form of "Largura dos detalhes" (a choice and the number in px, never a 0 that means
            // "follows the window"). Both under the screen split is a design choice, not asked to
            // the owner.
            SettingsLabel {
                Layout.leftMargin: 2 * Theme.cardPadding - Theme.gap
                text: "Faixa de baixo"
            }
            AppearanceComboBox {
                id: bottomPaneModeCombo
                objectName: "preferencesBottomPaneMode"
                enabled: root.bottomPaneHeightKept
                model: ["Segue a janela", "Fixa em px"]
                currentIndex: root.viewModel.ui.bottomPaneHeight > 0 ? 1 : 0
                ToolTip.visible: hovered
                ToolTip.text: root.bottomPaneHelp
                ToolTip.delay: Theme.toolTipDelayMs
                onActivated: function (index) {
                    root.viewModel.ui.bottomPaneHeight = index === 1 ? Math.max(root.viewModel.ui.minimumBottomPaneHeight, root.bottomPaneShownHeight) : 0;
                }
            }

            Item {}
            Item {}
            SettingsLabel {
                Layout.leftMargin: 2 * Theme.cardPadding - Theme.gap
                text: "Altura da faixa (px)"
            }
            // Shows the height of the band now, also while it follows the window; a height typed
            // there is kept.
            AppSpinBox {
                id: bottomPaneHeightInput
                objectName: "preferencesBottomPaneHeight"
                enabled: root.bottomPaneHeightKept
                from: root.viewModel.ui.minimumBottomPaneHeight
                to: Math.max(from, root.bottomPaneMaximumHeight)
                modelValue: root.viewModel.ui.bottomPaneHeight > 0 ? root.viewModel.ui.bottomPaneHeight : root.bottomPaneShownHeight
                stepSize: 5
                Layout.preferredWidth: Theme.settingsWideBoxWidth
                ToolTip.visible: hovered
                ToolTip.text: root.bottomPaneHelp
                ToolTip.delay: Theme.toolTipDelayMs
                onValueModified: root.viewModel.ui.bottomPaneHeight = value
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
