// Log history window: list of the recent events, the full text of the selected one and the
// copy buttons.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import SsaConsultaRapida

Window {
    id: root
    required property var viewModel
    readonly property int logTextPadding: 10

    title: "Histórico de logs e erros"
    modality: Qt.ApplicationModal
    flags: Qt.Window | Qt.WindowTitleHint | Qt.WindowSystemMenuHint | Qt.WindowCloseButtonHint
    color: Theme.window
    minimumWidth: Math.min(760, Screen.desktopAvailableWidth)
    minimumHeight: Math.min(480, Screen.desktopAvailableHeight)
    width: Math.min(980, Screen.desktopAvailableWidth)
    height: Math.min(680, Screen.desktopAvailableHeight)

    // Owner 2026-12-09 (rule 87): Esc leaves any box without choosing anything.
    Shortcut {
        sequence: "Esc"
        onActivated: root.close()
    }

    Rectangle {
        anchors.fill: parent
        anchors.margins: Theme.dialogFrameMargin
        color: Theme.panel
        border.color: Theme.border
        border.width: 1
        radius: Theme.radius

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: Theme.dialogContentMargin
            spacing: Theme.gap

            Label {
                objectName: "logHistoryCountLabel"
                text: root.viewModel.logs.count === 1 ? "Último evento (limite: 30)" : "Últimos " + root.viewModel.logs.count + " eventos (limite: 30)"
                color: Theme.text
                font.bold: true
                font.pixelSize: Theme.fontSizeBody
            }

            SplitView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                orientation: Qt.Horizontal
                handle: SplitBar {}

                ListView {
                    id: eventList
                    objectName: "logHistoryList"
                    SplitView.preferredWidth: 330
                    clip: true
                    model: root.viewModel.logs
                    currentIndex: count > 0 ? 0 : -1

                    delegate: ItemDelegate {
                        id: eventLine
                        required property int index
                        required property string timestamp
                        required property string severity
                        required property string source
                        required property string message
                        width: ListView.view.width
                        highlighted: ListView.isCurrentItem
                        font.pixelSize: Theme.fontSizeBody
                        text: timestamp + "  [" + severity + "] " + source + "\n" + message
                        onClicked: eventList.currentIndex = index

                        // The start of each line, with "..." where it is cut; the event at the
                        // right is whole.
                        contentItem: Column {
                            Repeater {
                                model: [eventLine.timestamp + "  [" + eventLine.severity + "] " + eventLine.source, Theme.oneLine(eventLine.message)]

                                Label {
                                    required property string modelData
                                    width: eventLine.availableWidth
                                    text: modelData
                                    textFormat: Text.PlainText
                                    color: eventLine.highlighted ? Theme.readableText(Theme.accentSoft, Theme.accentText) : Theme.text
                                    font: eventLine.font
                                    elide: Text.ElideRight
                                }
                            }
                        }
                        background: Rectangle {
                            color: eventLine.highlighted ? Theme.accentSoft : "transparent"
                            radius: Theme.radiusSoft
                        }
                    }
                }

                // Long diagnostics must scroll instead of being cut at the bottom.
                ScrollView {
                    SplitView.fillWidth: true

                    TextArea {
                        id: eventDetail
                        objectName: "logHistoryDetail"
                        text: eventList.currentIndex >= 0 ? root.viewModel.logs.entryText(eventList.currentIndex) : ""
                        readOnly: true
                        selectByMouse: true
                        wrapMode: TextEdit.Wrap
                        color: Theme.text
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeBody
                        padding: root.logTextPadding
                        background: Rectangle {
                            color: Theme.panelRaised
                            border.color: Theme.border
                            border.width: 1
                            radius: Theme.radius
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true

                ActionButton {
                    objectName: "copySelectedLogButton"
                    text: "Copiar evento"
                    enabled: eventDetail.text.length > 0
                    onClicked: root.viewModel.copyTextToClipboard(eventDetail.text)
                }
                ActionButton {
                    objectName: "copyAllLogsButton"
                    text: "Copiar todos"
                    enabled: root.viewModel.logs.count > 0
                    onClicked: root.viewModel.copyTextToClipboard(root.viewModel.logs.allText())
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
