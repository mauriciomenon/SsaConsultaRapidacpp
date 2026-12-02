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
    // Owner 2026-12-01 (lot E): preferences of this panel only, not of the details window.
    property bool relationsShownAtStart: true
    property bool relationsBelow: false
    property bool compactFields: false
    // Collapsing the relations lasts for the session; each start follows the preference. The main
    // window keeps it, since hiding the details destroys this panel (audit 2026-12-01 night, A2).
    property bool relationsCollapsed: !relationsShownAtStart
    readonly property bool relationsPresent: root.viewModel.relationCount > 0 || root.viewModel.relationLoading || root.viewModel.relationError.length > 0
    readonly property int labelTextSize: Theme.densityValue(root.density, 12, 13, 14)
    readonly property int valueTextSize: Theme.densityValue(root.density, 12, 13, 15)
    readonly property int detailsLabelWidth: Theme.detailsLabelColumnWidth(labelMetrics, root.viewModel.fields.labels, root.width)
    // Compact "Campos": 1 to 4 columns by the panel width (like the advanced filter grid).
    readonly property int compactMinimumCell: Theme.densityValue(root.density, 215, 235, 260)
    readonly property int compactColumns: Math.max(1, Math.min(4, Math.floor((compactFlow.width + Theme.gap) / (root.compactMinimumCell + Theme.gap))))
    // Whole pixels: fractional cells added up past the Flow width and broke a full row in two.
    readonly property int compactCellWidth: Math.floor((compactFlow.width - (root.compactColumns - 1) * Theme.gap) / root.compactColumns)
    // "Grafo" and the relation pager beside the SSA number (the widths of the delegate below).
    readonly property int numberControlsWidth: 42 + 20 + 24 + 20 + 4 + 2 * 5
    signal graphWindowRequested
    signal copyTextRequested(string text)
    // Emitted when the user clicks a relation node: the main view loads that
    // SSA into the details panel (not open SAM).
    signal loadRelationRequested(int relationIndex)

    function isLongField(key) {
        return key === "descricao_ssa" || key === "descricao_execucao" || key === "justificativa" || key === "parciais";
    }

    // Cells a field takes in the compact grid: long text a whole row, the rest by its width.
    function compactSpan(key, label, value) {
        if (root.isLongField(key) || value.indexOf("\n") >= 0)
            return root.compactColumns;
        let needed = labelMetrics.advanceWidth(label + ":") + 5 + valueMetrics.advanceWidth(value) + Theme.gap;
        if (key === "numero_ssa" && root.viewModel.relationCount > 0)
            needed += root.numberControlsWidth;
        for (let span = 1; span < root.compactColumns; ++span) {
            if (needed <= span * root.compactCellWidth + (span - 1) * Theme.gap)
                return span;
        }
        return root.compactColumns;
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

    FontMetrics {
        id: valueMetrics
        font.family: Theme.fontFamily
        font.pixelSize: root.valueTextSize
    }

    // The relations diagram under a one-line header that collapses it for the session.
    Component {
        id: relationsBlock

        ColumnLayout {
            spacing: 2
            visible: root.relationsPresent

            RowLayout {
                objectName: "detailsRelationsHeader"
                Layout.fillWidth: true
                Layout.leftMargin: Theme.gap
                Layout.rightMargin: Theme.gap
                spacing: Theme.gap

                ActionButton {
                    objectName: "detailsRelationsToggle"
                    text: String.fromCharCode(root.relationsCollapsed ? 0x25B8 : 0x25BE) + "  Relacoes (" + root.viewModel.relationCount + ")"
                    implicitHeight: 19
                    padding: 0
                    leftPadding: Theme.gap
                    rightPadding: Theme.gap
                    font.pixelSize: Theme.fontSizeCaption
                    Accessible.name: root.relationsCollapsed ? "Mostrar o diagrama de relacoes" : "Recolher o diagrama de relacoes"
                    onClicked: root.relationsCollapsed = !root.relationsCollapsed
                }

                Item {
                    Layout.fillWidth: true
                }
            }

            DetailsRelationNavigator {
                Layout.fillWidth: true
                visible: root.relationsPresent && !root.relationsCollapsed
                viewModel: root.viewModel
                density: root.density
                onGraphWindowRequested: root.graphWindowRequested()
                onLoadRelationRequested: relationIndex => root.loadRelationRequested(relationIndex)
            }
        }
    }

    // One field row (label, value, and beside the SSA number "Grafo" and the relation pager),
    // shared by the list and the compact grid.
    Component {
        id: fieldDelegateComponent

        Column {
            id: fieldDelegate
            required property string key
            required property string label
            required property var value
            property string rowValue: value === undefined || value === null ? "" : String(value)
            property bool longField: root.isLongField(key)
            readonly property int span: root.compactFields ? root.compactSpan(key, label, rowValue) : 1

            width: root.compactFields ? span * root.compactCellWidth + (span - 1) * Theme.gap : Math.max(0, detailsList.width - detailsVerticalScrollBar.width - Theme.gap)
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
                    // Compact: the label takes its own width, not the column of the list.
                    Layout.preferredWidth: root.compactFields ? -1 : root.detailsLabelWidth
                    Layout.alignment: Qt.AlignTop
                    font.pixelSize: root.labelTextSize
                    font.bold: false
                    text: fieldDelegate.label + ":"
                    color: root.compactFields ? Theme.mutedText : Theme.text
                    wrapMode: Text.Wrap
                }

                TextEdit {
                    id: valueText
                    objectName: "detailsFieldValue"
                    Layout.fillWidth: true
                    // Audit 2026-12-01 (E5d): every value grows with its text; names, local and
                    // anomaly were cut at the first line before.
                    Layout.preferredHeight: Math.max(root.valueTextSize + 5, contentHeight)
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

        Loader {
            objectName: "detailsRelationsTop"
            Layout.fillWidth: true
            active: !root.relationsBelow
            visible: active && root.relationsPresent
            sourceComponent: relationsBlock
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
            visible: !root.compactFields && root.viewModel.fieldCount > 0 && detailsTabs.currentIndex === 0
            clip: true
            interactive: true
            model: root.compactFields ? null : root.viewModel.fields
            spacing: 0
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {
                id: detailsVerticalScrollBar
                objectName: "detailsVerticalScrollBar"
            }
            delegate: fieldDelegateComponent
        }

        Flickable {
            id: compactArea
            objectName: "detailsCompactFields"
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.compactFields && root.viewModel.fieldCount > 0 && detailsTabs.currentIndex === 0
            clip: true
            contentHeight: compactFlow.height
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {
                id: compactScrollBar
            }

            Flow {
                id: compactFlow
                width: Math.max(0, compactArea.width - compactScrollBar.width - Theme.gap)
                spacing: Theme.gap

                Repeater {
                    model: root.compactFields ? root.viewModel.fields : null
                    delegate: fieldDelegateComponent
                }
            }
        }

        Loader {
            objectName: "detailsRelationsBottom"
            Layout.fillWidth: true
            active: root.relationsBelow
            visible: active && root.relationsPresent
            sourceComponent: relationsBlock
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
