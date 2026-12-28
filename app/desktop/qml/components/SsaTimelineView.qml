pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

// P102: situation bands and event states of one SSA, newest first. Loads only while shown.
Item {
    id: root
    required property var viewModel
    property string ssaNumber: ""
    property bool shown: false
    property int textSize: 13
    readonly property int statusSpacing: 3
    readonly property int entryHeaderSpacing: 5
    readonly property int entryVerticalPadding: 3

    function reload() {
        if (root.shown && root.viewModel !== null)
            root.viewModel.load(root.ssaNumber);
    }

    onShownChanged: reload()
    onSsaNumberChanged: reload()

    ColumnLayout {
        anchors.fill: parent
        spacing: root.statusSpacing

        Label {
            objectName: "timelineStatus"
            Layout.fillWidth: true
            visible: text.length > 0
            text: root.viewModel.loading ? "Carregando a linha do tempo..." : root.viewModel.error.length > 0 ? root.viewModel.error : root.ssaNumber.length === 0 ? "Selecione uma linha da tabela para ver a linha do tempo" : root.viewModel.entries.length === 0 ? "Nenhuma observação gravada para esta SSA" : ""
            color: Theme.mutedText
            font.pixelSize: root.textSize
            wrapMode: Text.Wrap
        }

        ListView {
            id: timelineList
            objectName: "timelineList"
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.viewModel.entries.length > 0
            clip: true
            model: root.viewModel.entries
            spacing: 0
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {
                id: timelineScrollBar
            }

            delegate: Column {
                id: entryDelegate
                required property var modelData
                readonly property bool situation: modelData.kind === "situacao"
                width: Math.max(0, timelineList.width - timelineScrollBar.width - Theme.gap)
                spacing: 1
                topPadding: root.entryVerticalPadding
                bottomPadding: root.entryVerticalPadding

                RowLayout {
                    width: parent.width
                    spacing: root.entryHeaderSpacing

                    Label {
                        objectName: "timelineWhen"
                        // P1: a situation says where its time came from.
                        text: (entryDelegate.modelData.whenSource ?? "").length > 0 ? entryDelegate.modelData.when + " - " + entryDelegate.modelData.whenSource : entryDelegate.modelData.when
                        color: Theme.mutedText
                        font.pixelSize: root.textSize - 1
                        Layout.alignment: Qt.AlignTop
                    }
                    // The state of a partial execution, highlighted like a change of situation.
                    Label {
                        objectName: "timelineEventState"
                        visible: text.length > 0
                        text: entryDelegate.modelData.state
                        color: Theme.readableText(Theme.panel, Theme.accent)
                        font.pixelSize: root.textSize
                        font.bold: true
                        Layout.alignment: Qt.AlignTop
                    }
                    Label {
                        Layout.fillWidth: true
                        text: entryDelegate.modelData.title + (entryDelegate.modelData.version.length > 0 ? " (" + entryDelegate.modelData.version + ")" : "")
                        color: entryDelegate.situation ? Theme.readableText(Theme.panel, Theme.accent) : Theme.text
                        font.pixelSize: root.textSize
                        font.bold: entryDelegate.situation
                        wrapMode: Text.Wrap
                    }
                }
                TextEdit {
                    width: parent.width
                    visible: text.length > 0
                    text: entryDelegate.modelData.detail
                    textFormat: TextEdit.PlainText
                    readOnly: true
                    selectByMouse: true
                    selectedTextColor: Theme.accentText
                    selectionColor: Theme.accent
                    wrapMode: TextEdit.Wrap
                    color: Theme.text
                    font.pixelSize: root.textSize - 1
                }
                Rectangle {
                    width: parent.width
                    height: 1
                    color: Theme.border
                    opacity: 0.8
                }
            }
        }

        // Without rows the message stays at the top instead of the layout spreading it out.
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: !timelineList.visible
        }
    }
}
