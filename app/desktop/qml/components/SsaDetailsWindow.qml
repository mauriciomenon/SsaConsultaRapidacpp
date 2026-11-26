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
    readonly property int splitHandleSize: 7
    signal copyTextRequested(string text)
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

    function currentSsaNumber() {
        return root.detailsViewModel ? root.detailsViewModel.selectedSsaNumber : "";
    }

    function navigateToSsa(ssaNumber) {
        if (!root.detailsViewModel || ssaNumber.length === 0)
            return;
        // Always through the view model: for the SSA already shown it drops a pending load of
        // another SSA instead of querying again.
        root.graphStatusMessage = ssaNumber === root.currentSsaNumber() ? "SSA ja aberta" : "";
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
            handle: Rectangle {
                implicitWidth: root.splitHandleSize
                implicitHeight: root.splitHandleSize
                color: SplitHandle.pressed ? Theme.accent : SplitHandle.hovered ? Theme.accentSoft : Theme.borderSoft
                border.color: SplitHandle.pressed || SplitHandle.hovered ? Theme.accentStrong : Theme.border
                border.width: 1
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

                        ActionButton {
                            text: "Copiar"
                            implicitWidth: 70
                            implicitHeight: 26
                            enabled: root.detailsViewModel && root.detailsViewModel.graphModel.nodeCount > 0
                            ToolTip.visible: hovered
                            ToolTip.text: "Copiar diagrama SVG"
                            ToolTip.delay: 0
                            onClicked: root.copyTextRequested(root.detailsViewModel.graphModel.svg)
                        }

                        ActionButton {
                            id: graphPngButton
                            objectName: "graphPngButton"
                            text: "PNG"
                            implicitWidth: 54
                            implicitHeight: 26
                            enabled: root.detailsViewModel && root.detailsViewModel.graphModel.nodeCount > 0 && !derivadasGraph.exporting
                            onClicked: graphExportMenu.openUnder(graphPngButton)
                        }
                    }

                    Label {
                        visible: root.detailsViewModel && root.detailsViewModel.graphModel.nodeCount === 0
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        text: root.detailsViewModel && root.detailsViewModel.relationError.length > 0 ? root.detailsViewModel.relationError : root.detailsViewModel && root.detailsViewModel.relationLoading ? "Carregando detalhes" : "Sem relacoes de derivacao para esta SSA"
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
                        onNodeClicked: ssaNumber => root.navigateToSsa(ssaNumber)
                        onExportFinished: succeeded => root.graphStatusMessage = succeeded ? "Grafo exportado" : "Falha ao exportar grafo"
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
                SplitView.fillHeight: true
                SplitView.minimumHeight: 180
                color: Theme.panel
                border.color: Theme.border
                radius: Theme.radius
                clip: true

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 6
                    spacing: 4

                    TabBar {
                        id: windowTabs
                        objectName: "detailsWindowTabs"
                        Layout.fillWidth: true
                        Layout.preferredHeight: Theme.controlHeight
                        visible: root.timelineViewModel !== null

                        FilterTabButton {
                            text: "Detalhes"
                        }
                        FilterTabButton {
                            objectName: "detailsWindowTimelineTab"
                            text: "Linha do tempo"
                        }
                        FilterTabButton {
                            objectName: "detailsWindowTransitionsTab"
                            text: "Transicoes"
                        }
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
                                onCopyTextRequested: text => root.copyTextRequested(text)
                            }

                            ListView {
                                id: detailsList
                                readonly property int labelColumnWidth: Theme.detailsLabelColumnWidth(windowLabelMetrics, model ? model.labels : [], width)
                                anchors.fill: parent
                                anchors.margins: 4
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
                                anchors.margins: 10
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
