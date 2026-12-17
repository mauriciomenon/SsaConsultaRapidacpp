pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import SsaConsultaRapida

// Dedicated details window opened on double-click: shows the derivadas
// relation graph and the SSA fields. Mirrors the Python details_dialog.
ApplicationWindow {
    id: root
    objectName: DesktopSmokeObjectNames.detailsWindow
    property var detailsViewModel: null
    // A timeline of this window (Linha do tempo and Transicoes tabs); null hides both tabs.
    property var timelineViewModel: null
    property string graphStatusMessage: ""
    // Field keys in display order (user preference); null keeps the model default.
    property var fieldOrder: null
    // Field keys the user chose not to show (user preference); null keeps the model's list.
    property var hiddenFields: null
    readonly property int splitHandleSize: 7
    signal copyTextRequested(string text)
    // Owner 2026-12-09: a right click on a field or on a node of the graph opens the SSA in the SAM.
    property bool internalBrowserAvailable: false
    signal openSsaRequested(string ssaNumber)
    signal openSsaExternalRequested(string ssaNumber)
    title: detailsViewModel && detailsViewModel.selectedSsaNumber.length > 0 ? "Detalhes da SSA " + detailsViewModel.selectedSsaNumber : "Detalhes da SSA"
    width: Theme.clampedWindowDimension(Screen.desktopAvailableWidth, Theme.detailsWindowPreferredWidth, Theme.detailsWindowMinWidth)
    height: Theme.clampedWindowDimension(Screen.desktopAvailableHeight, Theme.detailsWindowPreferredHeight, Theme.detailsWindowMinHeight)
    minimumWidth: Theme.detailsWindowMinWidth
    minimumHeight: Theme.detailsWindowMinHeight
    visible: false
    color: Theme.window
    font.family: Theme.fontFamily

    palette.toolTipBase: Theme.panelRaised
    palette.toolTipText: Theme.text
    onClosing: root.destroy()

    Binding {
        target: root.detailsViewModel ? root.detailsViewModel.fields : null
        property: "fieldOrder"
        value: root.fieldOrder
        when: root.detailsViewModel !== null && root.fieldOrder !== null
        restoreMode: Binding.RestoreNone
    }

    Binding {
        target: root.detailsViewModel ? root.detailsViewModel.fields : null
        property: "hiddenFields"
        value: root.hiddenFields
        when: root.detailsViewModel !== null && root.hiddenFields !== null
        restoreMode: Binding.RestoreNone
    }

    function currentSsaNumber() {
        return root.detailsViewModel ? root.detailsViewModel.selectedSsaNumber : "";
    }

    function navigateToSsa(ssaNumber) {
        if (!root.detailsViewModel || ssaNumber.length === 0)
            return;
        // Always through the view model: for the SSA already shown it drops a pending load of
        // another SSA instead of querying again.
        root.graphStatusMessage = ssaNumber === root.currentSsaNumber() ? "SSA já aberta" : "";
        root.detailsViewModel.requestLoadBySsaNumber(ssaNumber);
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 8
        spacing: Theme.gap

        SplitView {
            id: detailsSplit
            Layout.fillWidth: true
            Layout.fillHeight: true
            orientation: Qt.Vertical
            handle: SplitBar {
                implicitWidth: root.splitHandleSize
                implicitHeight: root.splitHandleSize
            }

            Rectangle {
                id: graphPane
                objectName: "detailsWindowGraphPane"
                // Item 12 (d): the pane height that shows the whole diagram without scrolling.
                readonly property real diagramHeight: graphColumn.anchors.margins * 2 + graphHeader.implicitHeight + graphSummary.implicitHeight + graphColumn.spacing * 2 + (root.detailsViewModel ? root.detailsViewModel.graphModel.graphHeight : 0)
                // Never below the old 290 px nor taking the SSA information below its minimum.
                SplitView.preferredHeight: Math.max(290, Math.min(detailsSplit.height - infoPane.SplitView.minimumHeight - root.splitHandleSize, graphPane.diagramHeight))
                SplitView.minimumHeight: 210
                color: Theme.panel
                border.color: Theme.border
                radius: Theme.radius
                clip: true

                ColumnLayout {
                    id: graphColumn
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 4

                    RowLayout {
                        id: graphHeader
                        Layout.fillWidth: true

                        Label {
                            Layout.fillWidth: true
                            text: "Grafo de derivadas"
                            color: Theme.accentStrong
                            font.bold: true
                            font.pixelSize: Theme.fontSizeLabel
                        }

                        IconButton {
                            symbol: "copy"
                            hint: "Copiar SVG"
                            enabled: root.detailsViewModel && root.detailsViewModel.graphModel.nodeCount > 0
                            onClicked: root.copyTextRequested(root.detailsViewModel.graphModel.svg)
                        }

                        IconButton {
                            id: graphPngButton
                            objectName: "graphPngButton"
                            symbol: "download"
                            hint: "Salvar PNG"
                            enabled: root.detailsViewModel && root.detailsViewModel.graphModel.nodeCount > 0 && !derivadasGraph.exporting
                            onClicked: graphExportMenu.openUnder(graphPngButton)
                        }

                        // Owner 2026-12-17 (P183): open the current SSA in the SAM (in-app and browser).
                        IconButton {
                            objectName: "graphOpenSamButton"
                            symbol: "globe"
                            hint: "Abrir SSA " + root.currentSsaNumber() + " no programa"
                            visible: root.internalBrowserAvailable
                            enabled: root.currentSsaNumber().length > 0
                            onClicked: root.openSsaRequested(root.currentSsaNumber())
                        }

                        IconButton {
                            objectName: "graphOpenExternalButton"
                            symbol: "external"
                            hint: root.internalBrowserAvailable ? "Abrir SSA " + root.currentSsaNumber() + " no navegador externo" : "Abrir SSA " + root.currentSsaNumber() + " no SAM"
                            enabled: root.currentSsaNumber().length > 0
                            onClicked: root.openSsaExternalRequested(root.currentSsaNumber())
                        }
                    }

                    Label {
                        visible: root.detailsViewModel && root.detailsViewModel.graphModel.nodeCount === 0
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        text: root.detailsViewModel && root.detailsViewModel.relationError.length > 0 ? root.detailsViewModel.relationError : root.detailsViewModel && root.detailsViewModel.relationLoading ? "Carregando detalhes" : "Sem relações de derivação para esta SSA"
                        textFormat: Text.PlainText
                        color: root.detailsViewModel && root.detailsViewModel.relationError.length > 0 ? Theme.danger : Theme.mutedText
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }

                    DerivadasGraph {
                        id: derivadasGraph
                        objectName: "detailsWindowGraph"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        visible: root.detailsViewModel && root.detailsViewModel.graphModel.nodeCount > 0
                        graphModel: root.detailsViewModel ? root.detailsViewModel.graphModel : null
                        imageWriter: (item, image, path, done) => ChartImageExport.writePng(item, image, path, done)
                        onNodeClicked: ssaNumber => root.navigateToSsa(ssaNumber)
                        onNodeContextRequested: (ssaNumber, x, y) => {
                            nodeMenu.ssaNumber = ssaNumber;
                            Theme.openPopupAt(nodeMenu, Overlay.overlay, derivadasGraph, x, y);
                        }
                        onExportFinished: succeeded => root.graphStatusMessage = succeeded ? "Grafo exportado" : "Falha ao exportar grafo"
                    }

                    // Owner 2026-12-09: the open menu of a node of the graph, as the table one.
                    // Owner 2026-12-17 (P183): follow the widest item with its SSA number plus
                    // padding, never below the style background minimum width.
                    Menu {
                        id: nodeMenu
                        objectName: "detailsGraphNodeMenu"
                        property string ssaNumber: ""
                        readonly property real itemsWidth: {
                            let widest = 0;
                            for (let index = 0; index < nodeMenu.count; ++index) {
                                const item = nodeMenu.itemAt(index);
                                if (item !== null)
                                    widest = Math.max(widest, item.implicitWidth);
                            }
                            return Math.ceil(widest + nodeMenu.leftPadding + nodeMenu.rightPadding);
                        }
                        implicitWidth: Math.max(nodeMenu.implicitBackgroundWidth + nodeMenu.leftInset + nodeMenu.rightInset, nodeMenu.itemsWidth)

                        Component.onCompleted: {
                            if (!root.internalBrowserAvailable)
                                nodeMenu.removeItem(nodeOpenExternalItem);
                        }

                        MenuItem {
                            objectName: "detailsGraphOpenSsaAction"
                            text: root.internalBrowserAvailable ? "Abrir SSA " + nodeMenu.ssaNumber + " no programa" : "Abrir SSA " + nodeMenu.ssaNumber + " no SAM"
                            onTriggered: root.internalBrowserAvailable ? root.openSsaRequested(nodeMenu.ssaNumber) : root.openSsaExternalRequested(nodeMenu.ssaNumber)
                        }
                        MenuItem {
                            id: nodeOpenExternalItem
                            objectName: "detailsGraphOpenSsaExternalAction"
                            text: "Abrir SSA " + nodeMenu.ssaNumber + " no navegador externo"
                            onTriggered: root.openSsaExternalRequested(nodeMenu.ssaNumber)
                        }
                    }

                    Label {
                        id: graphSummary
                        visible: root.detailsViewModel && root.detailsViewModel.graphModel.nodeCount > 0
                        text: root.detailsViewModel && root.detailsViewModel.relationError.length > 0 ? root.detailsViewModel.relationError : root.detailsViewModel && root.detailsViewModel.relationLoading ? "Carregando detalhes" : root.graphStatusMessage.length > 0 ? root.graphStatusMessage : root.detailsViewModel ? root.detailsViewModel.graphModel.summary + " | Cheia: derivada | tracejada: relacionada | faixa: papel da SSA" : ""
                        textFormat: Text.PlainText
                        color: root.detailsViewModel && root.detailsViewModel.relationError.length > 0 ? Theme.danger : Theme.mutedText
                        font.pixelSize: Theme.fontSizeMicro
                    }
                }
            }

            // SSA information: fields, timeline and transitions as tabs under the diagram.
            Rectangle {
                id: infoPane
                objectName: "detailsWindowInfoPane"
                SplitView.fillHeight: true
                SplitView.minimumHeight: 180
                color: Theme.panel
                border.color: Theme.border
                radius: Theme.radius
                clip: true

                ColumnLayout {
                    anchors.fill: parent
                    // Owner 2026-12-15 (questionnaire item 2, "8 px nos dois"): 8 px between the
                    // list border and the field names, as in DetailsPanel.qml.
                    anchors.margins: Theme.gap
                    spacing: 4

                    BrowserTabBar {
                        id: windowTabs
                        objectName: "detailsWindowTabs"
                        Layout.fillWidth: true
                        Layout.preferredHeight: Theme.controlHeight
                        visible: root.timelineViewModel !== null
                        // Owner rule 19 (one feature, one form): the same field list is "Campos"
                        // here as in the details panel (questionnaire 2026-12-15, item 1).
                        titles: ["Campos", "Linha do tempo", "Transições"]
                        tabObjectNames: ["", "detailsWindowTimelineTab", "detailsWindowTransitionsTab"]
                    }

                    StackLayout {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        currentIndex: windowTabs.currentIndex

                        Item {
                            FontMetrics {
                                id: windowLabelMetrics
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSizeLabel
                            }

                            DetailsFieldMenu {
                                id: windowFieldMenu
                                fieldsModel: root.detailsViewModel ? root.detailsViewModel.fields : null
                                ssaNumber: root.detailsViewModel ? root.detailsViewModel.selectedSsaNumber : ""
                                internalBrowserAvailable: root.internalBrowserAvailable
                                onCopyTextRequested: text => root.copyTextRequested(text)
                                onOpenSsaRequested: ssaNumber => root.openSsaRequested(ssaNumber)
                                onOpenSsaExternalRequested: ssaNumber => root.openSsaExternalRequested(ssaNumber)
                            }

                            ListView {
                                id: detailsList
                                readonly property int labelColumnWidth: Theme.detailsLabelColumnWidth(windowLabelMetrics, model ? model.labels : [], width)
                                anchors.fill: parent
                                clip: true
                                interactive: true
                                model: root.detailsViewModel ? root.detailsViewModel.fields : null
                                spacing: 0
                                boundsBehavior: Flickable.StopAtBounds
                                ScrollBar.vertical: ScrollBar {}

                                delegate: Column {
                                    id: fieldDelegate
                                    required property string label
                                    required property var value
                                    property string rowValue: value === undefined || value === null ? "" : String(value)

                                    width: detailsList.width
                                    spacing: 2

                                    RowLayout {
                                        id: windowFieldRow
                                        width: parent.width
                                        spacing: Theme.gap

                                        TapHandler {
                                            acceptedButtons: Qt.RightButton
                                            onTapped: eventPoint => windowFieldMenu.openFor(windowFieldRow, eventPoint.position.x, eventPoint.position.y, windowValueText, fieldDelegate.label, fieldDelegate.rowValue)
                                        }

                                        Label {
                                            objectName: "detailsWindowFieldLabel"
                                            Layout.preferredWidth: detailsList.labelColumnWidth
                                            font.pixelSize: Theme.fontSizeLabel
                                            font.bold: false
                                            text: fieldDelegate.label + ":"
                                            color: Theme.text
                                            wrapMode: Text.Wrap
                                        }

                                        TextEdit {
                                            id: windowValueText
                                            objectName: "detailsWindowFieldValue"
                                            Layout.fillWidth: true
                                            Layout.preferredHeight: Math.max(18, contentHeight)
                                            text: fieldDelegate.rowValue
                                            textFormat: TextEdit.PlainText
                                            color: Theme.text
                                            readOnly: true
                                            selectByMouse: true
                                            selectedTextColor: Theme.accentText
                                            selectionColor: Theme.accent
                                            wrapMode: TextEdit.Wrap
                                            font.pixelSize: Theme.fontSizeLabel
                                            font.bold: false
                                            // Ctrl+C copies through the menu so the user sees the copy feedback.
                                            Keys.onPressed: event => {
                                                if (event.matches(StandardKey.Copy) && windowValueText.selectedText.length > 0) {
                                                    windowFieldMenu.copy(windowValueText.selectedText, windowValueText);
                                                    event.accepted = true;
                                                }
                                            }
                                        }
                                    }

                                    Rectangle {
                                        width: parent.width
                                        height: 1
                                        color: Theme.border
                                        opacity: 0.8
                                    }
                                }
                            }

                            Label {
                                anchors.fill: parent
                                anchors.margins: Theme.gap
                                visible: root.detailsViewModel && root.detailsViewModel.fieldCount === 0
                                text: "Selecione uma linha da tabela para ver os detalhes"
                                color: Theme.mutedText
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                                wrapMode: Text.Wrap
                            }
                        }

                        // One load serves both tabs: the timeline view loads while either is shown.
                        Loader {
                            active: root.timelineViewModel !== null
                            sourceComponent: SsaTimelineView {
                                objectName: "detailsWindowTimeline"
                                viewModel: root.timelineViewModel
                                ssaNumber: root.currentSsaNumber()
                                shown: windowTabs.currentIndex > 0
                            }
                        }

                        Loader {
                            active: root.timelineViewModel !== null
                            sourceComponent: SsaTransitionsDiagram {
                                objectName: "detailsWindowTransitions"
                                viewModel: root.timelineViewModel
                                imageWriter: (item, image, path, done) => ChartImageExport.writePng(item, image, path, done)
                                onCopyTextRequested: text => root.copyTextRequested(text)
                            }
                        }
                    }
                }
            }
        }
    }

    ExportBackgroundMenu {
        id: graphExportMenu
        onChosen: colors => {
            derivadasGraph.exportColors = colors;
            Theme.openExportDialog(graphExportDialog, "grafo-derivadas", "png");
        }
    }

    FileDialog {
        id: graphExportDialog
        title: "Exportar grafo de derivadas"
        fileMode: FileDialog.SaveFile
        nameFilters: ["PNG (*.png)"]
        onAccepted: derivadasGraph.savePng(graphExportDialog.selectedFile)
    }
}
