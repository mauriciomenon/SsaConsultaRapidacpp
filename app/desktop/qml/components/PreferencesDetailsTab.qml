// Detalhes tab of Preferencias: the options and the width of the details panel, and the order of
// the fields in the tab itself (owner 2026-12-03, A24), the standard fields and the compact ones
// apart. Each change is applied and saved at once.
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

    color: Theme.surface
    border.color: Theme.border
    radius: Theme.radius

    component SettingsLabel: Label {
        color: Theme.text
        font.bold: true
        font.pixelSize: Theme.fontSizeLabel
    }

    // As wide as its title, as the tabs of the window, in the size of the controls (A23): the text
    // of FilterTabButton keeps the default font.
    component FieldOrderKindTab: FilterTabButton {
        id: kindTab
        horizontalPadding: Theme.cardGap
        width: implicitWidth

        contentItem: Text {
            text: kindTab.text
            color: kindTab.checked ? Theme.readableText(Theme.accent, Theme.accentText) : Theme.readableText(Theme.panelRaised, Theme.text)
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeBody
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.cardPadding
        spacing: Theme.cardGap

        GridLayout {
            columns: 2
            columnSpacing: Theme.gap
            rowSpacing: Theme.gap

            AppCheckBox {
                Layout.columnSpan: 2
                text: "Mostrar detalhes"
                font.pixelSize: Theme.fontSizeBody
                checked: root.viewModel.ui.detailsVisible
                onToggled: root.viewModel.ui.detailsVisible = checked
            }

            // Owner 2026-12-01 (lot E): only the details panel of the main window.
            AppCheckBox {
                objectName: "detailsRelationsShownCheck"
                Layout.columnSpan: 2
                text: "Diagrama de relacoes aberto ao iniciar"
                font.pixelSize: Theme.fontSizeBody
                checked: root.viewModel.ui.detailsRelationsShown
                onToggled: root.viewModel.ui.detailsRelationsShown = checked
            }

            AppCheckBox {
                objectName: "detailsRelationsBelowCheck"
                Layout.columnSpan: 2
                text: "Diagrama de relacoes abaixo dos campos"
                font.pixelSize: Theme.fontSizeBody
                checked: root.viewModel.ui.detailsRelationsBelow
                onToggled: root.viewModel.ui.detailsRelationsBelow = checked
            }

            AppCheckBox {
                objectName: "detailsCompactFieldsCheck"
                Layout.columnSpan: 2
                text: "Campos compactos (colunas pela largura)"
                font.pixelSize: Theme.fontSizeBody
                checked: root.viewModel.ui.detailsCompactFields
                onToggled: root.viewModel.ui.detailsCompactFields = checked
            }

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
                from: root.detailsWidthMin
                to: root.detailsWidthMax
                modelValue: root.detailsCurrentWidth
                stepSize: 5
                Layout.preferredWidth: 120
                ToolTip.visible: hovered
                ToolTip.text: root.detailsWidthHelp
                ToolTip.delay: 500
                onValueModified: root.viewModel.ui.detailsPanelWidth = value
            }

            // Item 15 (a): the width as a share of the window, so it grows and shrinks with it.
            SettingsLabel {
                text: "Proporcao detalhes"
            }
            RowLayout {
                spacing: Theme.gap

                AppCheckBox {
                    objectName: "detailsWidthFollowsWindowCheck"
                    text: "Acompanhar a janela"
                    font.pixelSize: Theme.fontSizeBody
                    checked: root.viewModel.ui.detailsWidthFollowsWindow
                    onToggled: root.viewModel.ui.detailsWidthFollowsWindow = checked
                }
                // Shows the share the details take now, also while it is off.
                AppSpinBox {
                    objectName: "detailsWidthPercentInput"
                    from: 1
                    to: root.viewModel.ui.detailsMaximumWidthPercent
                    modelValue: root.viewModel.ui.detailsWidthShare
                    enabled: root.viewModel.ui.detailsWidthFollowsWindow
                    Layout.preferredWidth: 120
                    onValueModified: root.viewModel.ui.detailsPanelWidthPercent = value
                }
                Label {
                    text: "% da largura da janela"
                    color: Theme.mutedText
                    font.pixelSize: Theme.fontSizeBody
                }
            }
        }

        // Which order the list below edits: the standard fields or the compact ones. It opens on
        // the kind in use; a click on the other one keeps it.
        TabBar {
            id: fieldOrderKind
            objectName: "preferencesFieldOrderKind"
            Layout.preferredHeight: Theme.controlHeight
            currentIndex: root.viewModel.ui.detailsCompactFields ? 1 : 0

            FieldOrderKindTab {
                text: "Campos padrao"
            }
            FieldOrderKindTab {
                text: "Campos compactos"
            }
        }

        DetailsFieldOrderList {
            objectName: "preferencesFieldOrderList"
            Layout.fillWidth: true
            Layout.fillHeight: true
            ui: root.viewModel.ui
            compact: fieldOrderKind.currentIndex === 1
        }

        PreferencesSectionDefaults {
            Layout.fillWidth: true
            preferenceFlow: root.viewModel.preferenceFlow
            section: "details"
        }
    }
}
