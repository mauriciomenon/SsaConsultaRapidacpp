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
    readonly property string detailsWidthHelp: "Largura do painel de detalhes, em pixels: de " + root.detailsWidthMin + " a " + root.detailsWidthMax + " nesta janela (nunca mais que metade dela). Arrastar a divisória entre os detalhes e os filtros também grava a largura. Com \"Usar a proporção\" a largura vira uma proporção da janela."

    color: Theme.surface
    border.color: Theme.border
    radius: Theme.radius

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.cardPadding
        spacing: Theme.cardGap

        // Owner 2026-12-09: what is shown at the left, the width of the panel at the right ("usou
        // as duas opcoes que se referem aos detalhes de largura e proporcao e acompanhar janela na
        // coluna da direita mantendo mostrar detalhes diagrama na esquerda"). One letter on every
        // line. Claude choices, not asked to the owner: two cards' padding between the columns,
        // "px" after the width, and the switch named "Usar a proporcao" under the two boxes.
        RowLayout {
            spacing: 2 * Theme.cardPadding

            ColumnLayout {
                Layout.alignment: Qt.AlignTop
                spacing: Theme.gap

                // Owner 2026-12-09 (agy review, seen in the 22h04 capture): each check box line is
                // as high as a box (Theme.controlHeight), so the lines of this column and of the
                // width column at its right sit at the same heights (they were 1 to 4 px apart).
                AppCheckBox {
                    Layout.minimumHeight: Theme.controlHeight
                    text: "Mostrar detalhes"
                    font.pixelSize: Theme.fontSizeBody
                    checked: root.viewModel.ui.detailsVisible
                    onToggled: root.viewModel.ui.detailsVisible = checked
                }

                // Owner 2026-12-01 (lot E): only the details panel of the main window.
                AppCheckBox {
                    objectName: "detailsRelationsShownCheck"
                    Layout.minimumHeight: Theme.controlHeight
                    text: "Diagrama de relações aberto ao iniciar"
                    font.pixelSize: Theme.fontSizeBody
                    checked: root.viewModel.ui.detailsRelationsShown
                    onToggled: root.viewModel.ui.detailsRelationsShown = checked
                }

                AppCheckBox {
                    objectName: "detailsRelationsBelowCheck"
                    Layout.minimumHeight: Theme.controlHeight
                    text: "Diagrama de relações abaixo dos campos"
                    font.pixelSize: Theme.fontSizeBody
                    checked: root.viewModel.ui.detailsRelationsBelow
                    onToggled: root.viewModel.ui.detailsRelationsBelow = checked
                }

                // Owner 2026-12-08 (questionnaire 11): the columns of the compact grid; they
                // change nothing in the standard fields. Claude choice, not asked to the owner:
                // the box beside the switch.
                RowLayout {
                    spacing: Theme.gap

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
                        readonly property var columnLabels: ["Automático", "2", "3"]

                        // The width of the longest choice, so the box keeps its size on a new
                        // choice.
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
                    SettingsLabel {
                        text: "colunas"
                        color: Theme.mutedText
                    }
                }
            }

            // Three columns: the name, its box, the unit; the switch under the two boxes.
            GridLayout {
                objectName: "detailsWidthColumn"
                Layout.alignment: Qt.AlignTop
                columns: 3
                columnSpacing: Theme.gap
                rowSpacing: Theme.gap

                SettingsLabel {
                    objectName: "detailsWidthLabel"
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
                SettingsLabel {
                    text: "px"
                    color: Theme.mutedText
                }

                // Item 15 (a): the width as a share of the window, so it grows and shrinks with
                // it.
                SettingsLabel {
                    objectName: "detailsWidthShareLabel"
                    text: "Proporção detalhes"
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
                SettingsLabel {
                    text: "% da janela"
                    color: Theme.mutedText
                }

                // On: the details take the share above of the window and follow its width. Off:
                // they keep the width in pixels.
                Item {
                    Layout.preferredWidth: 0
                }
                AppCheckBox {
                    objectName: "detailsWidthFollowsWindowCheck"
                    Layout.columnSpan: 2
                    // Owner 2026-12-09: as high as a box, like the check boxes at the left.
                    Layout.minimumHeight: Theme.controlHeight
                    text: "Usar a proporção"
                    font.pixelSize: Theme.fontSizeBody
                    checked: root.viewModel.ui.detailsWidthFollowsWindow
                    ToolTip.visible: hovered
                    ToolTip.text: "Ligada: os detalhes ocupam essa porcentagem da janela e mudam de largura junto com ela. Desligada: ficam com a largura fixa em pixels."
                    ToolTip.delay: 500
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
            // Owner 2026-12-09: keep the sub-tab bar the exact same height as the main tab bar.
            Layout.preferredHeight: Theme.tabHeight
            Layout.minimumHeight: Theme.tabHeight
            Layout.maximumHeight: Theme.tabHeight
            currentIndex: root.viewModel.ui.detailsCompactFields ? 1 : 0
            titles: ["Campos padrão", "Campos compactos"]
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
