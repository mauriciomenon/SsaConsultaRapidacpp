// Detalhes tab of Preferencias: the options and the width of the details panel, the columns of
// the compact fields, and the order and the shown fields in the tab itself (owner 2026-12-03,
// A24), the standard fields and the compact ones apart. Each change is a draft until "Aplicar"
// (owner 2026-12-07, P154 questionnaire 4).
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

Rectangle {
    id: root
    required property var viewModel
    // While the details follow the window the width shown is the one the share gives now.
    readonly property int detailsCurrentWidth: root.viewModel.ui.detailsWidthFollowsWindow ? root.viewModel.ui.detailsPreferredWidth : root.viewModel.ui.detailsPanelWidth
    readonly property int detailsWidthMin: root.viewModel.ui.detailsMinimumWidth
    readonly property int detailsWidthMax: root.viewModel.ui.detailsMaximumWidth
    readonly property string detailsWidthHelp: "Largura do painel de detalhes, em pixels: de " + root.detailsWidthMin + " a " + root.detailsWidthMax + " nesta janela (nunca mais que metade dela). Arrastar a divisoria entre os detalhes e os filtros tambem grava a largura. Com \"Acompanhar a janela\" a largura vira uma proporcao da janela."
    // Where the text of a check box begins: a name without a box begins there too (AppCheckBox
    // pads its text by the box and the spacing).
    readonly property real checkTextOffset: compactFieldsCheck.leftPadding + compactFieldsCheck.indicator.width + compactFieldsCheck.spacing

    color: Theme.surface
    border.color: Theme.border
    radius: Theme.radius

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.cardPadding
        spacing: Theme.cardGap

        // Owner 2026-12-09: one letter on every line, and the lines with a check box and a value
        // aligned ("desalinhado entre as linhas com as caixas de selecao"). Claude choice
        // 2026-12-09, not asked to the owner: three columns (the name, its box, what follows),
        // "colunas" after its box, and "Acompanhar a janela" after "% da largura da janela".
        GridLayout {
            columns: 3
            columnSpacing: Theme.gap
            rowSpacing: Theme.gap

            AppCheckBox {
                Layout.columnSpan: 3
                text: "Mostrar detalhes"
                font.pixelSize: Theme.fontSizeBody
                checked: root.viewModel.ui.detailsVisible
                onToggled: root.viewModel.ui.detailsVisible = checked
            }

            // Owner 2026-12-01 (lot E): only the details panel of the main window.
            AppCheckBox {
                objectName: "detailsRelationsShownCheck"
                Layout.columnSpan: 3
                text: "Diagrama de relacoes aberto ao iniciar"
                font.pixelSize: Theme.fontSizeBody
                checked: root.viewModel.ui.detailsRelationsShown
                onToggled: root.viewModel.ui.detailsRelationsShown = checked
            }

            AppCheckBox {
                objectName: "detailsRelationsBelowCheck"
                Layout.columnSpan: 3
                text: "Diagrama de relacoes abaixo dos campos"
                font.pixelSize: Theme.fontSizeBody
                checked: root.viewModel.ui.detailsRelationsBelow
                onToggled: root.viewModel.ui.detailsRelationsBelow = checked
            }

            // Owner 2026-12-08 (questionnaire 11): the columns of the compact grid; they change
            // nothing in the standard fields. Claude choice, not asked to the owner: the box
            // beside the switch.
            AppCheckBox {
                id: compactFieldsCheck
                objectName: "detailsCompactFieldsCheck"
                text: "Campos compactos"
                font.pixelSize: Theme.fontSizeBody
                checked: root.viewModel.ui.detailsCompactFields
                onToggled: root.viewModel.ui.detailsCompactFields = checked
            }
            AppComboBox {
                id: compactColumnsCombo
                objectName: "detailsCompactColumnsCombo"
                // The stored values and what the list shows for each, in the same order.
                readonly property var columnOptions: [0, 2, 3]
                readonly property var columnLabels: ["Automatico", "2", "3"]

                // The width of the longest choice, so the box keeps its size on a new choice.
                Layout.preferredWidth: Math.ceil(compactColumnsWidest.advanceWidth) + 2 + 2 * (compactColumnsCombo.leftPadding + compactColumnsCombo.rightPadding)
                enabled: root.viewModel.ui.detailsCompactFields
                model: columnLabels
                currentIndex: Math.max(0, columnOptions.indexOf(root.viewModel.ui.detailsCompactColumns))
                onActivated: function (index) {
                    root.viewModel.ui.detailsCompactColumns = columnOptions[index];
                }

                TextMetrics {
                    id: compactColumnsWidest
                    font: compactColumnsCombo.font
                    text: compactColumnsCombo.columnLabels[0]
                }
            }
            Label {
                text: "colunas"
                color: Theme.mutedText
                font.pixelSize: Theme.fontSizeBody
            }

            SettingsLabel {
                objectName: "detailsWidthLabel"
                leftPadding: root.checkTextOffset
                text: "Largura detalhes"
                ToolTip.visible: detailsWidthLabelHover.hovered
                ToolTip.text: root.detailsWidthHelp
                ToolTip.delay: 500

                HoverHandler {
                    id: detailsWidthLabelHover
                }
            }
            AppSpinBox {
                id: detailsWidthInput
                objectName: "detailsWidthInput"
                from: root.detailsWidthMin
                to: root.detailsWidthMax
                modelValue: root.detailsCurrentWidth
                stepSize: 5
                Layout.preferredWidth: Theme.settingsNumberWidth
                ToolTip.visible: hovered
                ToolTip.text: root.detailsWidthHelp
                ToolTip.delay: 500
                onValueModified: root.viewModel.ui.detailsPanelWidth = value
            }
            Item {
                Layout.preferredWidth: 0
            }

            // Item 15 (a): the width as a share of the window, so it grows and shrinks with it.
            SettingsLabel {
                objectName: "detailsWidthShareLabel"
                leftPadding: root.checkTextOffset
                text: "Proporcao detalhes"
            }
            // Shows the share the details take now, also while it is off.
            AppSpinBox {
                objectName: "detailsWidthPercentInput"
                from: 1
                to: root.viewModel.ui.detailsMaximumWidthPercent
                modelValue: root.viewModel.ui.detailsWidthShare
                enabled: root.viewModel.ui.detailsWidthFollowsWindow
                Layout.preferredWidth: Theme.settingsNumberWidth
                onValueModified: root.viewModel.ui.detailsPanelWidthPercent = value
            }
            RowLayout {
                spacing: Theme.gap

                Label {
                    text: "% da largura da janela"
                    color: Theme.mutedText
                    font.pixelSize: Theme.fontSizeBody
                }
                AppCheckBox {
                    objectName: "detailsWidthFollowsWindowCheck"
                    text: "Acompanhar a janela"
                    font.pixelSize: Theme.fontSizeBody
                    checked: root.viewModel.ui.detailsWidthFollowsWindow
                    onToggled: root.viewModel.ui.detailsWidthFollowsWindow = checked
                }
            }
        }

        // Which order the list below edits: the standard fields or the compact ones. It opens on
        // the kind in use; a click on the other one keeps it. Claude reading of owner rule
        // 2026-12-08 (questionnaire item 10, standard tabs, asked for the Analyses window);
        // applying it to Preferences is a Claude choice, not asked to the owner: the tabs of the
        // details panel.
        BrowserTabBar {
            id: fieldOrderKind
            objectName: "preferencesFieldOrderKind"
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.controlHeight
            currentIndex: root.viewModel.ui.detailsCompactFields ? 1 : 0
            titles: ["Campos padrao", "Campos compactos"]
        }

        DetailsFieldOrderList {
            objectName: "preferencesFieldOrderList"
            Layout.fillWidth: true
            Layout.fillHeight: true
            ui: root.viewModel.ui
            compact: fieldOrderKind.currentIndex === 1
        }
    }
}
