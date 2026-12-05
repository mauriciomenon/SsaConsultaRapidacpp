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
    // Compact: one label width for every cell, so the values of a column start at the same x.
    readonly property int detailsLabelWidth: Theme.detailsLabelColumnWidth(labelMetrics, root.viewModel.fields.labels, root.compactFields ? root.compactCellWidth : root.width)
    // Compact "Campos": 1 to 4 columns by the panel width (like the advanced filter grid).
    readonly property int compactMinimumCell: Theme.densityValue(root.density, 215, 235, 260)
    readonly property int compactColumns: Math.max(1, Math.min(4, Math.floor((compactGrid.width + Theme.gap) / (root.compactMinimumCell + Theme.gap))))
    // Width of one compact cell, for the shared label width.
    readonly property int compactCellWidth: Math.floor((compactGrid.width - (root.compactColumns - 1) * Theme.gap) / root.compactColumns)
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

    // The relations diagram; its own box collapses it for the session.
    Component {
        id: relationsBlock

        ColumnLayout {
            visible: root.relationsPresent

            DetailsRelationNavigator {
                Layout.fillWidth: true
                viewModel: root.viewModel
                density: root.density
                collapsible: true
                collapsed: root.relationsCollapsed
                onCollapseToggled: root.relationsCollapsed = !root.relationsCollapsed
                onGraphWindowRequested: root.graphWindowRequested()
                onLoadRelationRequested: relationIndex => root.loadRelationRequested(relationIndex)
            }
        }
    }

    // One field row (label and value), shared by the list and the compact grid.
    Component {
        id: fieldDelegateComponent

        Item {
            id: fieldDelegate
            required property string key
            required property string label
            required property var value
            property string rowValue: value === undefined || value === null ? "" : String(value)

            // Compact grid: one cell, or the whole row for a long text; the cells of a row take
            // its height, so their bottom lines meet.
            Layout.columnSpan: root.isLongField(fieldDelegate.key) || fieldDelegate.rowValue.indexOf("\n") >= 0 ? root.compactColumns : 1
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.alignment: Qt.AlignTop
            implicitHeight: fieldRow.implicitHeight + 1

            // The list gives each row its width; in the compact grid the layout does.
            Binding {
                target: fieldDelegate
                property: "width"
                value: Math.max(0, detailsList.width - detailsVerticalScrollBar.width - Theme.gap)
                when: !root.compactFields
            }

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
            }

            Rectangle {
                anchors.bottom: parent.bottom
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

        BrowserTabBar {
            id: detailsTabs
            objectName: "detailsTabs"
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.controlHeight
            visible: root.timelineViewModel !== null
            titles: ["Campos", "Linha do tempo", "Transicoes"]
            tabObjectNames: ["detailsFieldsTab", "detailsTimelineTab", "detailsTransitionsTab"]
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
                imageWriter: (item, image, path, done) => ChartImageExport.writePng(item, image, path, done)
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
            contentHeight: compactGrid.height
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {
                id: compactScrollBar
            }

            // A real grid: every cell the same width, so labels and values line up by column.
            GridLayout {
                id: compactGrid
                width: Math.max(0, compactArea.width - compactScrollBar.width - Theme.gap)
                columns: root.compactColumns
                columnSpacing: Theme.gap
                rowSpacing: 0
                uniformCellWidths: true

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
