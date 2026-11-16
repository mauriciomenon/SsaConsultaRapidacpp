pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import SsaConsultaRapida

// Order of the SSA fields in the details panel and in the details window. Every change is
// applied and saved at once, like the other interface settings.
Window {
    id: root
    objectName: "detailsFieldOrderDialog"

    required property var ui

    title: "Ordem dos campos de detalhes"
    modality: Qt.ApplicationModal
    flags: Qt.Window | Qt.WindowTitleHint | Qt.WindowSystemMenuHint | Qt.WindowCloseButtonHint
    color: Theme.window
    minimumWidth: Theme.fieldOrderDialogMinWidth
    minimumHeight: Theme.fieldOrderDialogMinHeight
    width: Theme.clampedWindowDimension(Screen.desktopAvailableWidth, Theme.fieldOrderDialogPreferredWidth, Theme.fieldOrderDialogMinWidth)
    height: Theme.clampedWindowDimension(Screen.desktopAvailableHeight, Theme.fieldOrderDialogPreferredHeight, Theme.fieldOrderDialogMinHeight)

    function open() {
        root.show();
        root.raise();
        root.requestActivate();
    }

    Rectangle {
        anchors.fill: parent
        anchors.margins: 10
        color: Theme.panel
        border.color: Theme.border
        border.width: 1
        radius: Theme.radius

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 14
            spacing: Theme.cardGap

            Label {
                Layout.fillWidth: true
                text: "Ordem dos campos no painel de detalhes e na janela de detalhes da SSA. Os campos em cinza nao tem posicao definida: aparecem depois dos demais, na ordem do registro."
                color: Theme.mutedText
                wrapMode: Text.Wrap
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: Theme.window
                border.color: Theme.border
                radius: Theme.radius
                clip: true

                ListView {
                    id: fieldList
                    objectName: "detailsFieldOrderList"
                    anchors.fill: parent
                    anchors.margins: 1
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    model: root.ui.detailsFieldOrder
                    ScrollBar.vertical: ScrollBar {
                        id: fieldListScrollBar
                    }

                    delegate: Rectangle {
                        id: fieldDelegate
                        required property int index
                        required property string fieldKey
                        required property string fieldLabel
                        required property bool fieldOrdered

                        width: fieldList.width - fieldListScrollBar.width
                        height: Theme.controlHeight + Theme.gap
                        color: fieldDelegate.index % 2 === 0 ? Theme.panel : Theme.rowAlt
                        border.color: Theme.border

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: Theme.gap
                            anchors.rightMargin: Theme.gap
                            spacing: Theme.gap

                            Label {
                                Layout.preferredWidth: Theme.detailsLabelWidth
                                text: fieldDelegate.fieldLabel
                                color: fieldDelegate.fieldOrdered ? Theme.text : Theme.mutedText
                                elide: Text.ElideRight
                            }
                            Label {
                                Layout.fillWidth: true
                                text: fieldDelegate.fieldKey
                                color: Theme.mutedText
                                elide: Text.ElideRight
                            }
                            ActionButton {
                                text: "+"
                                implicitWidth: Theme.orderButtonWidth
                                visible: !fieldDelegate.fieldOrdered
                                Accessible.name: "Incluir campo na ordem"
                                ToolTip.visible: hovered
                                ToolTip.text: "Incluir campo na ordem"
                                onClicked: root.ui.includeDetailsField(fieldDelegate.index)
                            }
                            ActionButton {
                                text: "^"
                                implicitWidth: Theme.orderButtonWidth
                                visible: fieldDelegate.fieldOrdered
                                enabled: fieldDelegate.index > 0
                                Accessible.name: "Mover campo para cima"
                                ToolTip.visible: hovered
                                ToolTip.text: "Mover campo para cima"
                                onClicked: root.ui.moveDetailsField(fieldDelegate.index, fieldDelegate.index - 1)
                            }
                            ActionButton {
                                text: "v"
                                implicitWidth: Theme.orderButtonWidth
                                visible: fieldDelegate.fieldOrdered
                                enabled: fieldDelegate.index < root.ui.detailsFieldOrder.orderedCount - 1
                                Accessible.name: "Mover campo para baixo"
                                ToolTip.visible: hovered
                                ToolTip.text: "Mover campo para baixo"
                                onClicked: root.ui.moveDetailsField(fieldDelegate.index, fieldDelegate.index + 1)
                            }
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.gap

                ActionButton {
                    objectName: "detailsFieldOrderResetButton"
                    text: "Restaurar padrao"
                    onClicked: root.ui.resetDetailsFieldOrder()
                }

                Item {
                    Layout.fillWidth: true
                }

                ActionButton {
                    text: "Fechar"
                    onClicked: root.close()
                }
            }
        }
    }
}
