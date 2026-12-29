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
    // The message of an export belongs to the diagram it saved, not to the next SSA.
    onRowsChanged: root.statusMessage = ""
    // Palette of the next PNG export, chosen in the background menu.
    property var exportColors: Theme.palette
    // imageWriter(context, image, path, done): the app writes the PNG on a worker
    // (Theme.writeGrabbedImage).
    property var imageWriter: null
    readonly property int transitionSpacing: 6
    readonly property int arrowColumnWidth: 96
    readonly property int arrowGlyphSize: 22
    signal copyTextRequested(string text)

    // PNG at twice the size, drawn with the chosen palette by a copy of the diagram placed out of
    // sight, so the screen never changes colors.
    function savePng(fileUrl) {
        exportLoader.fileUrl = fileUrl;
        exportLoader.active = true;
    }

    function finishExport(succeeded) {
        root.statusMessage = succeeded ? "Diagrama exportado" : "Falha ao exportar diagrama";
        exportLoader.active = false;
    }

    component StateCard: Rectangle {
        id: card
        required property var colors
        required property string code
        required property string name
        required property string when
        // P1: "hora do relatorio", or empty when `when` is the span between two snapshots.
        property string source
        readonly property int contentMargin: 6
        readonly property int cardHeight: 52
        Layout.fillWidth: true
        Layout.preferredHeight: card.cardHeight
        color: card.colors.surface
        border.color: card.colors.border
        radius: Theme.radius

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: card.contentMargin
            spacing: 2

            Label {
                id: stateLabel
                Layout.fillWidth: true
                text: card.code + "  " + card.name
                textFormat: Text.PlainText
                color: card.colors.accentStrong
                font.bold: true
                font.pixelSize: Theme.fontSizeLabel
                elide: Text.ElideRight
                ToolTip.visible: stateLabel.truncated && stateHover.hovered
                ToolTip.text: stateLabel.text
                ToolTip.delay: Theme.toolTipDelayMs

                HoverHandler {
                    id: stateHover
                }
            }
            Label {
                text: card.source.length > 0 ? card.when + " - " + card.source : card.when
                textFormat: Text.PlainText
                color: card.colors.mutedText
                font.pixelSize: Theme.fontSizeMicro
            }
        }
    }

    component DiagramBody: Rectangle {
        id: body
        property var colors: Theme.palette
        // P145 (1): build row delegates only while shown on screen; the off-screen export loader
        // is active only during savePng() and sets renderRows: true so the PNG is never empty.
        property bool renderRows: body.visible
        height: diagramRows.implicitHeight + 2 * Theme.gap
        color: body.colors.panel

        ColumnLayout {
            id: diagramRows
            x: Theme.gap
            y: Theme.gap
            width: parent.width - 2 * Theme.gap
            spacing: Theme.gap

            Repeater {
                objectName: "transitionRepeater"
                model: body.renderRows ? root.rows : []

                delegate: RowLayout {
                    id: transitionRow
                    required property var modelData
                    objectName: "transitionRow"
                    Layout.fillWidth: true
                    spacing: root.transitionSpacing

                    StateCard {
                        colors: body.colors
                        code: transitionRow.modelData.fromCode
                        name: transitionRow.modelData.fromName
                        when: transitionRow.modelData.fromWhen
                        source: transitionRow.modelData.fromSource ?? ""
                    }
                    ColumnLayout {
                        Layout.preferredWidth: root.arrowColumnWidth
                        spacing: 0

                        Label {
                            Layout.alignment: Qt.AlignHCenter
                            text: String.fromCharCode(0x2192) // right arrow
                            color: body.colors.accent
                            font.pixelSize: root.arrowGlyphSize
                        }
                        Label {
                            Layout.alignment: Qt.AlignHCenter
                            text: transitionRow.modelData.elapsed
                            textFormat: Text.PlainText
                            color: body.colors.text
                            font.bold: true
                            font.pixelSize: Theme.fontSizeMicro
                        }
                    }
                    StateCard {
                        colors: body.colors
                        code: transitionRow.modelData.toCode
                        name: transitionRow.modelData.toName
                        when: transitionRow.modelData.toWhen
                        source: transitionRow.modelData.toSource ?? ""
                    }
                }
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.spacingSm

        RowLayout {
            Layout.fillWidth: true
            visible: root.rows.length > 0

            Label {
                Layout.fillWidth: true
                text: "Transições de situação"
                color: Theme.accentStrong
                font.bold: true
                font.pixelSize: Theme.fontSizeLabel
            }
            IconButton {
                objectName: "transitionsCopyButton"
                symbol: "copy"
                hint: "Copiar SVG"
                enabled: root.rows.length > 0
                onClicked: root.copyTextRequested(root.viewModel.transitionsSvg)
            }
            IconButton {
                id: pngButton
                objectName: "transitionsPngButton"
                symbol: "download"
                hint: "Salvar PNG"
                // One export at a time: a second one would reuse the loader and its file.
                enabled: root.rows.length > 0 && !exportLoader.active
                onClicked: exportMenu.openUnder(pngButton)
            }
        }

        Label {
            objectName: "transitionsStatus"
            Layout.fillWidth: true
            visible: text.length > 0
            text: !root.viewModel ? "Transições indisponíveis" : root.viewModel.loading ? "Carregando as transições..." : root.viewModel.error.length > 0 ? root.viewModel.error : root.rows.length === 0 ? "Nenhuma mudança de situação gravada para esta SSA" : root.statusMessage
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

            DiagramBody {
                id: diagram
                objectName: "transitionsDiagram"
                width: flick.width
            }
        }

        // Without rows only the message shows, at the top.
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: !flick.visible
        }
    }

    Loader {
        id: exportLoader
        property var fileUrl
        // Out of sight: a grab renders the item even where the window does not show it.
        x: Theme.offscreenExportX
        active: false
        sourceComponent: DiagramBody {
            objectName: "transitionsExportDiagram"
            width: diagram.width
            colors: root.exportColors
            renderRows: true
        }
        onLoaded: {
            const body = exportLoader.item as Item;
            const grabbed = body.grabToImage(result => Theme.writeGrabbedImage(root.imageWriter, body, result, exportLoader.fileUrl, ok => root.finishExport(ok)), Qt.size(body.width * 2, body.height * 2));
            if (!grabbed)
                root.finishExport(false);
        }
    }

    ExportBackgroundMenu {
        id: exportMenu
        onChosen: colors => {
            root.exportColors = colors;
            Theme.openExportDialog(pngDialog, "transicoes", "png");
        }
    }

    FileDialog {
        id: pngDialog
        title: "Exportar diagrama de transições"
        fileMode: FileDialog.SaveFile
        defaultSuffix: "png"
        nameFilters: ["PNG (*.png)"]
        onAccepted: root.savePng(pngDialog.selectedFile)
    }
}
