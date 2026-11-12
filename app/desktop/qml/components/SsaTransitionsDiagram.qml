pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import SsaConsultaRapida

// Changes of situation of one SSA as a diagram: each row goes from a situation to the next one,
// with the time between the daily spreadsheets that first showed them. Same exports as the
// derivadas graph (SVG to the clipboard, PNG to a file). The timeline view model loads the data.
Item {
    id: root
    required property var viewModel
    property string statusMessage: ""
    readonly property var rows: root.viewModel ? root.viewModel.transitions : []
    signal copyTextRequested(string text)

    function savePng(fileUrl) {
        const grabbed = diagram.grabToImage(result => {
            root.statusMessage = result.saveToFile(fileUrl) ? "Diagrama exportado" : "Falha ao exportar diagrama";
        });
        if (!grabbed)
            root.statusMessage = "Falha ao exportar diagrama";
    }

    component StateCard: Rectangle {
        id: card
        required property string code
        required property string name
        required property string when
        Layout.fillWidth: true
        Layout.preferredHeight: 52
        color: Theme.surface
        border.color: Theme.border
        radius: Theme.radius

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 6
            spacing: 2

            Label {
                Layout.fillWidth: true
                text: card.code + "  " + card.name
                textFormat: Text.PlainText
                color: Theme.accentStrong
                font.bold: true
                font.pixelSize: Theme.fontSizeLabel
                elide: Text.ElideRight
            }
            Label {
                text: card.when
                textFormat: Text.PlainText
                color: Theme.mutedText
                font.pixelSize: Theme.fontSizeMicro
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 4

        RowLayout {
            Layout.fillWidth: true

            Label {
                Layout.fillWidth: true
                text: "Transicoes de situacao"
                color: Theme.accentStrong
                font.bold: true
                font.pixelSize: Theme.fontSizeLabel
            }
            ActionButton {
                text: "Copiar"
                implicitWidth: 70
                implicitHeight: 26
                enabled: root.rows.length > 0
                ToolTip.visible: hovered
                ToolTip.text: "Copiar diagrama SVG"
                ToolTip.delay: 0
                onClicked: root.copyTextRequested(root.viewModel.transitionsSvg)
            }
            ActionButton {
                text: "PNG"
                implicitWidth: 54
                implicitHeight: 26
                enabled: root.rows.length > 0
                onClicked: pngDialog.open()
            }
        }

        Label {
            objectName: "transitionsStatus"
            Layout.fillWidth: true
            visible: text.length > 0
            text: !root.viewModel ? "Transicoes indisponiveis" : root.viewModel.loading ? "Carregando as transicoes..." : root.viewModel.error.length > 0 ? root.viewModel.error : root.rows.length === 0 ? "Nenhuma mudanca de situacao gravada para esta SSA" : root.statusMessage
            color: root.viewModel && root.viewModel.error.length > 0 ? Theme.danger : Theme.mutedText
            wrapMode: Text.Wrap
        }

        Flickable {
            id: flick
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.rows.length > 0
            clip: true
            contentWidth: width
            contentHeight: diagram.height
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}

            Rectangle {
                id: diagram
                objectName: "transitionsDiagram"
                width: flick.width
                height: diagramRows.implicitHeight + 16
                color: Theme.panel

                ColumnLayout {
                    id: diagramRows
                    x: 8
                    y: 8
                    width: parent.width - 16
                    spacing: 8

                    Repeater {
                        model: root.rows

                        delegate: RowLayout {
                            id: transitionRow
                            required property var modelData
                            objectName: "transitionRow"
                            Layout.fillWidth: true
                            spacing: 6

                            StateCard {
                                code: transitionRow.modelData.fromCode
                                name: transitionRow.modelData.fromName
                                when: transitionRow.modelData.fromWhen
                            }
                            ColumnLayout {
                                Layout.preferredWidth: 96
                                spacing: 0

                                Label {
                                    Layout.alignment: Qt.AlignHCenter
                                    text: "→"
                                    color: Theme.accent
                                    font.pixelSize: 22
                                }
                                Label {
                                    Layout.alignment: Qt.AlignHCenter
                                    text: transitionRow.modelData.elapsed
                                    textFormat: Text.PlainText
                                    color: Theme.text
                                    font.bold: true
                                    font.pixelSize: Theme.fontSizeMicro
                                }
                            }
                            StateCard {
                                code: transitionRow.modelData.toCode
                                name: transitionRow.modelData.toName
                                when: transitionRow.modelData.toWhen
                            }
                        }
                    }
                }
            }
        }

        Label {
            Layout.fillWidth: true
            text: "Cada data e a da primeira planilha diaria que mostrou a situacao; o tempo e entre essas planilhas, nao o horario exato do SAM."
            color: Theme.mutedText
            font.pixelSize: Theme.fontSizeMicro
            wrapMode: Text.Wrap
        }
    }

    FileDialog {
        id: pngDialog
        title: "Exportar diagrama de transicoes"
        fileMode: FileDialog.SaveFile
        nameFilters: ["PNG (*.png)"]
        onAccepted: root.savePng(pngDialog.selectedFile)
    }
}
