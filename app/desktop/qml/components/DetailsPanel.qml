// Details pane of the selected SSA: relation navigator, the fields with their copy menu and,
// when a timeline is given, the timeline and transitions tabs.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

Rectangle {
    id: root
    required property var viewModel
    // P102: when given, "Linha do tempo" and "Transicoes" tabs sit beside the fields.
    property var timelineViewModel: null
    property string density: "normal"
    // Field keys in display order (user preference); null keeps the model default.
    property var fieldOrder: null
    readonly property int labelTextSize: Theme.densityValue(root.density, 12, 13, 14)
    readonly property int valueTextSize: Theme.densityValue(root.density, 12, 13, 15)
    readonly property int detailsLabelWidth: Theme.detailsLabelColumnWidth(labelMetrics, root.viewModel.fields.labels, root.width)
    signal graphWindowRequested
    signal copyTextRequested(string text)
    // Emitted when the user clicks a relation node: the main view loads that
    // SSA into the details panel (not open SAM).
    signal loadRelationRequested(int relationIndex)

    function isLongField(key) {
        return key === "descricao_ssa" || key === "descricao_execucao" || key === "justificativa" || key === "parciais";
    }

    color: Theme.panel
    border.color: Theme.border
    radius: Theme.radius
    clip: true

    FontMetrics {
        id: labelMetrics
        font.family: Theme.fontFamily
        font.pixelSize: root.labelTextSize
    }

    DetailsFieldMenu {
        id: fieldMenu
        fieldsModel: root.viewModel.fields
        onCopyTextRequested: text => root.copyTextRequested(text)
    }

    Binding {
        target: root.viewModel.fields
        property: "fieldOrder"
        value: root.fieldOrder
        when: root.fieldOrder !== null
        restoreMode: Binding.RestoreNone
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 5
        spacing: 3

        DetailsRelationNavigator {
            Layout.fillWidth: true
            viewModel: root.viewModel
            density: root.density
            onGraphWindowRequested: root.graphWindowRequested()
            onLoadRelationRequested: relationIndex => root.loadRelationRequested(relationIndex)
        }

        TabBar {
            id: detailsTabs
            objectName: "detailsTabs"
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.controlHeight
            visible: root.timelineViewModel !== null

            FilterTabButton {
                objectName: "detailsFieldsTab"
                text: "Campos"
            }
            FilterTabButton {
                objectName: "detailsTimelineTab"
                text: "Linha do tempo"
            }
            FilterTabButton {
                objectName: "detailsTransitionsTab"
                text: "Transicoes"
            }
        }

        // One load serves both tabs: the timeline view loads while either is shown.
        Loader {
            objectName: "detailsTimelineLoader"
            Layout.fillWidth: true
            Layout.fillHeight: true
            active: root.timelineViewModel !== null
            visible: active && detailsTabs.currentIndex === 1
            sourceComponent: SsaTimelineView {
                viewModel: root.timelineViewModel
                ssaNumber: root.viewModel.selectedSsaNumber
                shown: detailsTabs.currentIndex > 0
                textSize: root.valueTextSize
            }
        }

        Loader {
            objectName: "detailsTransitionsLoader"
            Layout.fillWidth: true
            Layout.fillHeight: true
            active: root.timelineViewModel !== null
            visible: active && detailsTabs.currentIndex === 2
            sourceComponent: SsaTransitionsDiagram {
                viewModel: root.timelineViewModel
                onCopyTextRequested: text => root.copyTextRequested(text)
            }
        }

        ListView {
            id: detailsList
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.viewModel.fieldCount > 0 && detailsTabs.currentIndex === 0
            clip: true
            interactive: true
            model: root.viewModel.fields
            spacing: 0
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {
                id: detailsVerticalScrollBar
                objectName: "detailsVerticalScrollBar"
            }

            delegate: Column {
                id: fieldDelegate
                required property string key
                required property string label
                required property var value
                property string rowValue: value === undefined || value === null ? "" : String(value)
                property bool longField: root.isLongField(key)

                width: Math.max(0, detailsList.width - detailsVerticalScrollBar.width - Theme.gap)
                spacing: 0

                RowLayout {
                    id: fieldRow
                    width: parent.width
                    spacing: 5

                    TapHandler {
                        acceptedButtons: Qt.RightButton
                        onTapped: eventPoint => fieldMenu.openFor(fieldRow, eventPoint.position.x, eventPoint.position.y, valueText, fieldDelegate.label, fieldDelegate.rowValue)
                    }

                    Label {
                        objectName: "detailsFieldLabel"
                        Layout.preferredWidth: root.detailsLabelWidth
                        Layout.alignment: Qt.AlignTop
                        font.pixelSize: root.labelTextSize
                        font.bold: false
                        text: fieldDelegate.label + ":"
                        color: Theme.text
                        wrapMode: Text.Wrap
                    }

                    TextEdit {
                        id: valueText
                        objectName: "detailsFieldValue"
                        Layout.fillWidth: true
                        Layout.preferredHeight: fieldDelegate.longField ? Math.max(root.valueTextSize + 5, contentHeight) : root.valueTextSize + 5
                        Layout.maximumHeight: fieldDelegate.longField ? 10000 : root.valueTextSize + 5
                        text: fieldDelegate.rowValue
                        textFormat: TextEdit.PlainText
                        color: Theme.text
                        readOnly: true
                        selectByMouse: true
                        selectedTextColor: Theme.accentText
                        selectionColor: Theme.accent
                        wrapMode: TextEdit.Wrap
                        font.pixelSize: root.valueTextSize
                        font.bold: false
                        clip: true
                        // Ctrl+C copies through the menu so the user sees the copy feedback.
                        Keys.onPressed: event => {
                            if (event.matches(StandardKey.Copy) && valueText.selectedText.length > 0) {
                                fieldMenu.copy(valueText.selectedText, valueText);
                                event.accepted = true;
                            }
                        }
                    }

                    ActionButton {
                        objectName: visible ? "detailsGraphButton" : ""
                        Layout.alignment: Qt.AlignVCenter
                        visible: fieldDelegate.key === "numero_ssa" && root.viewModel.relationCount > 0
                        text: "Grafo"
                        implicitWidth: 42
                        implicitHeight: 19
                        padding: 0
                        font.pixelSize: Theme.fontSizeCaption
                        enabled: root.viewModel.selectedSsaNumber.length > 0
                        ToolTip.visible: hovered
                        ToolTip.text: "Abrir grafo"
                        ToolTip.delay: 0
                        onClicked: root.graphWindowRequested()
                    }

                    Row {
                        objectName: visible ? "detailsRelationPager" : ""
                        Layout.alignment: Qt.AlignVCenter
                        visible: fieldDelegate.key === "numero_ssa" && root.viewModel.relationCount > 0
                        spacing: 2

                        ActionButton {
                            text: "<"
                            Accessible.name: "Relacao anterior"
                            implicitWidth: 20
                            implicitHeight: 19
                            padding: 0
                            font.pixelSize: Theme.fontSizeCaption
                            enabled: root.viewModel.canSelectPreviousRelation
                            onClicked: root.viewModel.selectPreviousRelation()
                        }

                        Label {
                            text: (root.viewModel.currentRelationIndex + 1) + "/" + root.viewModel.relationCount
                            color: Theme.mutedText
                            font.pixelSize: Theme.fontSizeMicro
                            font.weight: Font.Normal
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            width: 24
                            height: 19
                        }

                        ActionButton {
                            text: ">"
                            Accessible.name: "Proxima relacao"
                            implicitWidth: 20
                            implicitHeight: 19
                            padding: 0
                            font.pixelSize: Theme.fontSizeCaption
                            enabled: root.viewModel.canSelectNextRelation
                            onClicked: root.viewModel.selectNextRelation()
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
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.viewModel.fieldCount === 0 && detailsTabs.currentIndex === 0
            text: "Selecione uma linha da tabela para ver os detalhes"
            color: Theme.mutedText
            font.pixelSize: root.valueTextSize
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            wrapMode: Text.Wrap
        }
    }
}
