// Per-column filters tab: a filter line for each column, in two columns when two fit, the count
// of active filters with the syntax hint and a button that clears all filters.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

Rectangle {
    id: root
    required property var filterViewModel
    required property var columnViewModel
    // Owner 2026-12-06 ("Campos..." as in the advanced filters): column keys whose line the user
    // chose not to show (UiSettingsViewModel.columnFilterHiddenColumns).
    property var hiddenColumns: []
    // Owner 2026-12-09 (P181 (3)): column keys in user order (empty keeps the catalog order).
    property var lineOrder: []
    // Indices into columnViewModel.rows sorted by lineOrder; missing keys stay at the end in
    // catalog order.
    readonly property var lineRows: {
        const rows = root.columnViewModel.rows;
        const byKey = {};
        for (let i = 0; i < rows.length; ++i)
            byKey[rows[i].key] = i;
        const ordered = [];
        const seen = {};
        const order = root.lineOrder ?? [];
        for (const key of order) {
            if (Object.prototype.hasOwnProperty.call(byKey, key) && !Object.prototype.hasOwnProperty.call(seen, key)) {
                seen[key] = true;
                ordered.push(byKey[key]);
            }
        }
        for (let i = 0; i < rows.length; ++i) {
            if (!Object.prototype.hasOwnProperty.call(seen, rows[i].key))
                ordered.push(i);
        }
        return ordered;
    }
    // The column of the last focus request (column header): its line shows even when hidden.
    property string revealedKey: ""
    // For the "Campos..." list: [{key, label}] in line order, and the keys of the lines shown.
    readonly property var columnChoices: root.lineRows.map(rowIndex => ({
                "key": root.columnViewModel.rows[rowIndex].key,
                "label": root.columnViewModel.rows[rowIndex].label
            }))
    readonly property var shownKeys: root.lineRows.map(rowIndex => root.columnViewModel.rows[rowIndex]).filter(row => root.lineShown(row)).map(row => row.key)
    property int focusRequest: filterViewModel.focusColumnRequest
    readonly property int footerSpacing: 6

    // A hidden line still shows while its filter is active, like a hidden advanced card.
    function lineShown(row) {
        return root.hiddenColumns.indexOf(row.key) < 0 || (row.value ?? "").length > 0 || row.key === root.revealedKey;
    }
    readonly property string filterPlaceholder: "Filtro"
    // Owner 2026-11-25: "~" compares the whole value, "." standing for any one letter
    // (TextFilterSqlCompiler safe pattern); the hint said "contem".
    readonly property string filterSyntaxHint: "Vírgula combina alternativas; ! exclui; = exato; ^ início; $ fim; ~ valor inteiro, . = qualquer letra"

    color: Theme.panel
    border.color: Theme.border
    radius: Theme.radius

    ColumnLayout {
        anchors.fill: parent
        // Owner 2026-12-14: shared inner margin token with the advanced filters tab.
        anchors.margins: Theme.filterPanelMargin
        spacing: root.footerSpacing

        Flickable {
            id: columnFilterList
            objectName: "columnFilterList"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            // A frame of no height clips nothing: in a very low band the lines were drawn over the
            // whole window. Not visible: false, which would keep the layout from giving it room again.
            opacity: height >= 1 ? 1 : 0
            contentWidth: width
            contentHeight: filterGrid.implicitHeight

            function rowIndexForKey(key) {
                const rows = root.columnViewModel.rows;
                const order = root.lineRows;
                for (let index = 0; index < order.length; ++index) {
                    const row = rows[order[index]];
                    if (row && row.key === key) {
                        return index;
                    }
                }
                return -1;
            }

            function focusRowForKey(key) {
                const index = rowIndexForKey(key);
                if (index < 0) {
                    return;
                }
                filterGrid.ensurePolished();
                const item = filterLines.itemAt(index) as ColumnFilterRow;
                if (item) {
                    // Brings the line into view as ListView.Contain did, inside the content.
                    const top = Math.max(Math.min(contentY, item.y), item.y + item.height - height);
                    contentY = Math.min(Math.max(0, contentHeight - height), top);
                    item.focusInput();
                }
            }

            GridLayout {
                id: filterGrid
                objectName: "columnFilterGrid"
                // Measured on the lines: the widest name, which every line takes, and the width
                // one line asks for; two side by side need twice that and the space between them.
                // Owner 2026-12-14: count only visible lines so a column hidden in "Campos" does
                // not widen the names.
                readonly property real labelWidth: {
                    let widest = 0;
                    for (const item of filterGrid.children) {
                        if (item.visible)
                            widest = Math.max(widest, (item as ColumnFilterRow)?.labelImplicitWidth ?? 0);
                    }
                    return widest;
                }
                readonly property real lineWidth: {
                    let widest = 0;
                    for (const item of filterGrid.children) {
                        if (item.visible)
                            widest = Math.max(widest, item.implicitWidth);
                    }
                    return widest;
                }

                width: columnFilterList.width
                columns: width >= 2 * lineWidth + columnSpacing ? 2 : 1
                // Owner 2026-12-14: keep the two columns apart with the shared list column gap.
                columnSpacing: Theme.listColumnGap
                rowSpacing: Theme.gap

                Repeater {
                    id: filterLines
                    objectName: "columnFilterLines"
                    // The count, not the list: every catalog column has a line, built once; a
                    // changed value or order only makes each line read its row again.
                    model: root.lineRows.length

                    ColumnFilterRow {
                        id: filterLine
                        required property int index
                        readonly property var currentRow: index < root.lineRows.length && root.lineRows[index] < root.columnViewModel.rows.length ? root.columnViewModel.rows[root.lineRows[index]] : null

                        // Reads the list, not filterLine.row (still unset when a new line first
                        // runs this), and skips the lines a shorter list leaves before the
                        // Repeater drops them: both were a TypeError in lineShown.
                        visible: currentRow !== null && currentRow !== undefined && root.lineShown(currentRow)
                        Layout.fillWidth: true
                        labelWidth: filterGrid.labelWidth
                        row: currentRow ?? ({
                                "key": "",
                                "label": "",
                                "value": ""
                            })
                        placeholderText: root.filterPlaceholder
                        onFilterSubmitted: (key, value) => root.columnViewModel.applyFilterFor(key, value)
                        onFilterCleared: key => root.columnViewModel.clearFilterFor(key)
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.gap

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 1

                Label {
                    Layout.fillWidth: true
                    text: root.columnViewModel.activeFilterCount === 0 ? "Sem filtros por coluna" : root.columnViewModel.activeFilterCount === 1 ? "1 filtro por coluna" : root.columnViewModel.activeFilterCount + " filtros por coluna"
                    color: Theme.mutedText
                    font.pixelSize: Theme.fontSizeBody
                    elide: Text.ElideRight
                }

                Label {
                    id: syntaxHintLabel
                    Layout.fillWidth: true
                    visible: root.columnViewModel.activeFilterCount > 0
                    text: root.filterSyntaxHint
                    color: Theme.mutedText
                    font.pixelSize: Theme.fontSizeCaption
                    elide: Text.ElideRight
                    ToolTip.visible: syntaxHintLabel.truncated && syntaxHintHover.hovered
                    ToolTip.text: syntaxHintLabel.text
                    ToolTip.delay: Theme.toolTipDelayMs

                    HoverHandler {
                        id: syntaxHintHover
                    }
                }
            }

            // Owner 2026-12-09 ("porque o botao limpar todos ficou imune a alteracoes por simbolos
            // svg"): the drawing and the hint of the clear button of the applied filters.
            IconButton {
                objectName: "columnFilterClearAll"
                symbol: "close"
                hint: "Limpar todos os filtros"
                onClicked: root.filterViewModel.resetFilters()
            }
        }
    }
    onHiddenColumnsChanged: {
        if (root.revealedKey.length > 0 && root.hiddenColumns.indexOf(root.revealedKey) >= 0)
            root.revealedKey = "";
    }
    onFocusRequestChanged: {
        if (root.filterViewModel.columnKey.length > 0) {
            root.revealedKey = root.filterViewModel.columnKey;
            columnFilterList.focusRowForKey(root.filterViewModel.columnKey);
        }
    }
}
