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
    // Field keys the user chose not to show (user preference); null keeps the model's list.
    property var hiddenFields: null
    // Owner 2026-12-01 (lot E): preferences of this panel only, not of the details window.
    property bool relationsShownAtStart: true
    property bool relationsBelow: false
    property bool compactFields: false
    property bool compactToggleable: false
    // Owner 2026-12-08 (questionnaire 11): columns of the compact grid, 2 or 3; 0 lets the panel
    // width choose.
    property int compactColumnsChoice: 0
    // Collapsing the relations lasts for the session; each start follows the preference. The main
    // window keeps it, since hiding the details destroys this panel (audit 2026-12-01 night, A2).
    property bool relationsCollapsed: !relationsShownAtStart
    readonly property bool relationsPresent: root.viewModel.relationCount > 0 || root.viewModel.relationLoading || root.viewModel.relationError.length > 0
    // The density gives the size and the letter size option moves it, as in the table (SsaTable.qml);
    // at the normal letter they are the sizes of the density alone.
    readonly property int labelTextSize: Math.max(Theme.minimumFontSize, Math.round(Theme.densityValue(root.density, 12, 13, 14) * Theme.fontScale))
    readonly property int valueTextSize: Math.max(Theme.minimumFontSize, Math.round(Theme.densityValue(root.density, 12, 13, 15) * Theme.fontScale))
    readonly property int blockSpacing: 3
    // Compact (owner 2026-12-08, questionnaire 13): one label width for every cell, the widest
    // label, with no cap and never wrapped. It comes from the text measure alone, never from the
    // cell width: the smallest cell is built from it (no binding loop). The labels measured are
    // those of every field a record can show, so the column keeps its width from one record to
    // the next (design choice; the labels on screen are root.viewModel.fields.labels).
    readonly property int detailsLabelWidth: {
        // CI 2026-12-09: the compact column is the widest label as a Label lays it out (the
        // hidden labelFontProbe below) plus the 2 px of Theme.detailsLabelFullWidth. FontMetrics
        // and the drawn Text differ by a pixel or two, either way, by font and size (Windows
        // test runner: "Prioridade:" at 14 px 49 measured and 47 drawn; the Preferences tab
        // title "Tabela" at the "larger" font size 43 measured and 44 drawn).
        if (root.compactFields)
            return Math.ceil(labelFontProbe.implicitWidth) + 2;
        // Normal mode: the measure it always had, unchanged (owner 2026-12-08, item 11).
        // advanceWidth() inside the Theme call is no binding dependency: read the font so a
        // font or size change measures again.
        void labelMetrics.font;
        return Theme.detailsLabelColumnWidth(labelMetrics, root.viewModel.fields.labels, root.width);
    }
    // Room a compact value keeps beside its label (design choice).
    readonly property int compactValueFloor: Math.round(Theme.densityValue(root.density, 124, 136, 151) * Theme.fontGrowth)
    // The smallest compact cell: margin, label, gap, value floor, margin. It grows with the label.
    readonly property int compactMinimumCell: root.detailsLabelWidth + root.compactValueFloor + 3 * Theme.gap
    // Compact "Campos": the columns the user chose or, in automatic, as many smallest cells as
    // fit, from 1 to 3 (the single column of a narrow panel is a design choice). The chosen
    // columns hold while a cell shows an SSA number on one line beside its label (owner
    // 2026-12-28).
    readonly property int compactChosenCell: root.detailsLabelWidth + Math.ceil(ssaNumberProbe.implicitWidth) + 2 + 3 * Theme.gap
    readonly property int compactColumns: Math.max(1, Math.min(root.compactColumnsChoice > 0 ? root.compactColumnsChoice : 3, Math.floor(compactGrid.width / (root.compactColumnsChoice > 0 ? root.compactChosenCell : root.compactMinimumCell))))
    // Span and row end of each compact cell, by row of the model; empty in the list.
    readonly property var compactCells: root.compactFields ? root.compactCellPlan(root.viewModel.fields.keys, root.compactColumns) : []
    signal graphWindowRequested
    signal compactFieldsToggled
    signal copyTextRequested(string text)
    // Owner 2026-12-09: a right click on a field opens the SSA in the SAM, as in the table.
    property bool internalBrowserAvailable: false
    signal openSsaRequested(string ssaNumber)
    signal openSsaExternalRequested(string ssaNumber)
    // Emitted when the user clicks a relation node: the main view loads that
    // SSA into the details panel (not open SAM).
    signal loadRelationRequested(int relationIndex)

    function isLongField(key) {
        return key === "descricao_ssa" || key === "descricao_execucao" || key === "justificativa" || key === "parciais";
    }

    // Owner 2026-12-08 (questionnaire 14): a long text takes a whole row in its place and the
    // cell before it stretches to the end of its row; so does the last cell (design choice).
    // Planned from the keys in order and the number of columns alone: reading where a cell
    // landed would loop with the layout.
    function compactCellPlan(keys, columns) {
        const cells = [];
        let used = 0;
        const closeRow = () => {
            if (used === 0)
                return;
            const last = cells[cells.length - 1];
            last.span += columns - used;
            last.endsRow = true;
            used = 0;
        };
        for (const key of keys) {
            if (root.isLongField(key)) {
                closeRow();
                cells.push({
                    "span": columns,
                    "endsRow": true
                });
                continue;
            }
            used += 1;
            cells.push({
                "span": 1,
                "endsRow": used === columns
            });
            if (used === columns)
                used = 0;
        }
        closeRow();
        return cells;
    }

    color: Theme.panel
    border.color: Theme.border
    radius: Theme.radius
    clip: true

    FontMetrics {
        id: labelMetrics
        font: labelFontProbe.font
    }

    // Takes the font the field labels inherit from their window, so the measure is the drawn
    // width wherever the panel sits (the same idea as the hidden Text measure of P155).
    Label {
        id: labelFontProbe
        visible: false
        font.pixelSize: root.labelTextSize
        font.bold: false
        // CI 2026-12-09: compact only, every label a record can show, one per line: the
        // implicit width is the widest of them as drawn.
        text: root.compactFields ? root.viewModel.fields.allLabels.join(":\n") + ":" : ""
    }

    // The width of an SSA number as the values are drawn.
    Label {
        id: ssaNumberProbe
        visible: false
        font.pixelSize: root.valueTextSize
        font.bold: false
        text: "888888888"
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
                compactToggleable: root.compactToggleable
                compactFields: root.compactFields
                onCollapseToggled: root.relationsCollapsed = !root.relationsCollapsed
                onCompactFieldsToggled: root.compactFieldsToggled()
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
            required property int index
            required property string key
            required property string label
            required property var value
            property string rowValue: value === undefined || value === null ? "" : String(value)
            // Compact grid: the planned span and row end of this cell; undefined in the list and
            // while a new record replaces the cells.
            readonly property var compactCell: root.compactCells[fieldDelegate.index]

            // The cells of a row take its height, so their bottom lines meet.
            Layout.columnSpan: fieldDelegate.compactCell !== undefined ? fieldDelegate.compactCell.span : 1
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

            // Compact: the room between two columns is a margin inside each cell, so the lines of
            // neighbor cells meet.
            RowLayout {
                id: fieldRow
                x: root.compactFields ? Theme.gap : 0
                width: parent.width - 2 * x
                spacing: root.compactFields ? Theme.gap : 5

                TapHandler {
                    acceptedButtons: Qt.RightButton
                    onTapped: eventPoint => fieldMenu.openFor(fieldRow, eventPoint.position.x, eventPoint.position.y, valueText, fieldDelegate.label, fieldDelegate.rowValue)
                }

                // Compact: label and value start at the top of the cell, the one with the smaller
                // font pushed down so the first line of the value sits on the label baseline.
                Label {
                    id: fieldLabel
                    objectName: "detailsFieldLabel"
                    Layout.preferredWidth: root.detailsLabelWidth
                    Layout.alignment: Qt.AlignTop
                    Layout.topMargin: root.compactFields ? Math.max(0, Math.round(valueText.baselineOffset - fieldLabel.baselineOffset)) : 0
                    font.pixelSize: root.labelTextSize
                    font.bold: false
                    text: fieldDelegate.label + ":"
                    color: root.compactFields ? Theme.mutedText : Theme.text
                    wrapMode: root.compactFields ? Text.NoWrap : Text.Wrap
                }

                TextEdit {
                    id: valueText
                    objectName: "detailsFieldValue"
                    Layout.fillWidth: true
                    Layout.alignment: root.compactFields ? Qt.AlignTop : Qt.AlignVCenter
                    Layout.topMargin: root.compactFields ? Math.max(0, Math.round(fieldLabel.baselineOffset - valueText.baselineOffset)) : 0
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

            // Owner 2026-12-08 (questionnaire 12): in the compact grid the lines take the soft
            // border; the cells touch, so the bottom lines of a row make one line from end to end.
            Rectangle {
                objectName: "detailsFieldRowLine"
                anchors.bottom: parent.bottom
                width: parent.width
                height: 1
                color: root.compactFields ? Theme.borderSoft : Theme.border
                opacity: root.compactFields ? 1 : 0.8
            }

            // The line between this cell and the next one of its row. Anchored in the cell and
            // not in the row layout, so it never changes the implicit size.
            Rectangle {
                objectName: "detailsFieldColumnLine"
                anchors.right: parent.right
                width: 1
                height: parent.height
                visible: fieldDelegate.compactCell !== undefined && !fieldDelegate.compactCell.endsRow
                color: Theme.borderSoft
            }
        }
    }

    DetailsFieldMenu {
        id: fieldMenu
        fieldsModel: root.viewModel.fields
        ssaNumber: root.viewModel.selectedSsaNumber
        internalBrowserAvailable: root.internalBrowserAvailable
        onCopyTextRequested: text => root.copyTextRequested(text)
        onOpenSsaRequested: ssaNumber => root.openSsaRequested(ssaNumber)
        onOpenSsaExternalRequested: ssaNumber => root.openSsaExternalRequested(ssaNumber)
    }

    Binding {
        target: root.viewModel.fields
        property: "fieldOrder"
        value: root.fieldOrder
        when: root.fieldOrder !== null
        restoreMode: Binding.RestoreNone
    }

    Binding {
        target: root.viewModel.fields
        property: "hiddenFields"
        value: root.hiddenFields
        when: root.hiddenFields !== null
        restoreMode: Binding.RestoreNone
    }

    ColumnLayout {
        anchors.fill: parent
        // Owner 2026-12-15 (questionnaire item 2): 8 px between the list border and the field
        // names, as in SsaDetailsWindow.qml.
        anchors.margins: Theme.gap
        spacing: root.blockSpacing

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
            titles: ["Campos", "Linha do tempo", "Transições"]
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

            // A real grid: every column the same width, so labels and values line up by column.
            // No room between the columns: the cells carry their own margin and their lines meet.
            GridLayout {
                id: compactGrid
                width: Math.max(0, compactArea.width - compactScrollBar.width - Theme.gap)
                columns: root.compactColumns
                columnSpacing: 0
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
