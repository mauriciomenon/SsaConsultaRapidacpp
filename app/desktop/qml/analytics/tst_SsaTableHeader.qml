// Qt Quick Test of SsaTable header alignment across horizontal scrolling and column additions.
import QtQuick
import QtQuick.Controls
import Qt.labs.qmlmodels
import QtTest
import "../components" as Components

// The table sits beside the TestCase, not inside it: a TestCase is invisible and its children
// do not receive layout polish or input events reliably.
Item {
    id: scene
    width: 800
    height: 360

    readonly property var columnWidthCycle: [84, 150, 420, 250]
    readonly property int initialColumnCount: 40
    readonly property int addedColumnCount: 5
    readonly property int tableRowCount: 100
    readonly property real alignmentTolerancePx: 1
    readonly property real scrollBarEndTolerance: 0.01
    readonly property int relayoutSettleMs: 50

    function buildHeaders(columnCount) {
        const headers = [];
        for (let column = 0; column < columnCount; ++column) {
            headers.push({
                "key": "c" + column,
                "label": "Col " + column,
                "labelFull": "Column " + column,
                "width": columnWidthCycle[column % columnWidthCycle.length],
                "sorted": false,
                "sortAscending": true,
                "filtered": false,
                "opensSam": false
            });
        }
        return headers;
    }

    // A TableModel fixes its columns when it completes: each count gets a new model, with its
    // columns given as initial properties of the declared component.
    function buildTableModel(columnCount, rowCount) {
        const columns = [];
        for (let column = 0; column < columnCount; ++column)
            columns.push(tableColumnComponent.createObject(scene, {
                "display": "c" + column
            }));
        const model = tableModelComponent.createObject(scene, {
            "columns": columns
        });
        const dataRows = [];
        for (let row = 0; row < rowCount; ++row) {
            const entry = {};
            for (let column = 0; column < columnCount; ++column)
                entry["c" + column] = "r" + row + "c" + column;
            dataRows.push(entry);
        }
        model.rows = dataRows;
        return model;
    }

    function sumWidths(headers) {
        let total = 0;
        for (let column = 0; column < headers.length; ++column)
            total += headers[column].width;
        return total;
    }

    function applyColumnCount(columnCount) {
        const nextHeaders = buildHeaders(columnCount);
        const nextModel = buildTableModel(columnCount, tableRowCount);
        viewModel.tableHeaders = nextHeaders;
        viewModel.tableModel = nextModel;
        nextModel.columnsChanged();
    }

    Component {
        id: tableColumnComponent

        TableModelColumn {}
    }

    Component {
        id: tableModelComponent

        TableModel {
            signal columnsChanged
            function ssaNumberAt(row) {
                return "202600001";
            }
            function rowText(row) {
                return "row-" + row;
            }
        }
    }

    QtObject {
        id: columnFilters
        function canFilterByCell(key) {
            return true;
        }
        function filterByCellValue(key, cellValue, excluded) {
        }
    }

    QtObject {
        id: filterProvider
        property var columns: columnFilters
        function statusDescription(code) {
            return "";
        }
    }

    QtObject {
        id: viewModel
        property var tableHeaders: []
        property var tableModel: null
        property int currentRow: -1
        property int totalRows: scene.tableRowCount
        property bool canSelectNextRow: false
        property bool canSelectPreviousRow: false
        property var details: ({
                "graphModel": {
                    "nodeCount": 0
                }
            })
        property var filters: filterProvider
        property string sortColumnKey: ""
        function selectRow(row) {
            currentRow = row;
        }
        function sortByColumn(column) {
        }
        function setFilterPanelFocusColumn(key) {
        }
        function resetSort() {
        }
    }

    Components.SsaTable {
        id: ssaTable
        width: scene.width
        height: scene.height
        viewModel: viewModel
        density: "normal"
    }

    Component.onCompleted: applyColumnCount(initialColumnCount)

    TestCase {
        name: "SsaTableHeader"
        when: windowShown

        function headerView() {
            return findChild(ssaTable, "ssaTableHeaderView");
        }

        function bodyView() {
            return findChild(ssaTable, "ssaTableBodyView");
        }

        function viewportCellsLoaded(header, body, expectedColumns) {
            if (body.columns !== expectedColumns || header.columns !== expectedColumns)
                return false;
            if (body.rows !== scene.tableRowCount)
                return false;
            if (body.leftColumn < 0 || body.rightColumn < body.leftColumn || body.rightColumn >= expectedColumns)
                return false;
            if (body.topRow < 0)
                return false;
            if (header.leftColumn < 0 || header.leftColumn > body.leftColumn || header.rightColumn < body.rightColumn)
                return false;
            for (let col = body.leftColumn; col <= body.rightColumn; ++col) {
                if (header.itemAtCell(Qt.point(col, 0)) === null)
                    return false;
                if (body.itemAtCell(Qt.point(col, body.topRow)) === null)
                    return false;
            }
            return true;
        }

        function waitForViewport(header, body, expectedColumns, positionKind) {
            tryVerify(() => {
                if (!viewportCellsLoaded(header, body, expectedColumns))
                    return false;
                if (positionKind === "start")
                    return body.leftColumn === 0;
                if (positionKind === "middle")
                    return body.leftColumn > 0 && body.rightColumn < expectedColumns - 1;
                if (positionKind === "end")
                    return body.rightColumn === expectedColumns - 1;
                return true;
            });
        }

        function verifyVisibleColumnsAligned(header, body) {
            verify(body.leftColumn >= 0 && body.rightColumn >= body.leftColumn);
            verify(body.topRow >= 0);
            for (let col = body.leftColumn; col <= body.rightColumn; ++col) {
                const headerCell = header.itemAtCell(Qt.point(col, 0));
                const bodyCell = body.itemAtCell(Qt.point(col, body.topRow));
                verify(headerCell !== null, "missing header cell for column " + col);
                verify(bodyCell !== null, "missing body cell for column " + col);
                const headerX = headerCell.mapToItem(null, 0, 0).x;
                const bodyX = bodyCell.mapToItem(null, 0, 0).x;
                verify(Math.abs(headerX - bodyX) <= scene.alignmentTolerancePx, "column " + col + " header x " + headerX + " != body x " + bodyX);
                verify(Math.abs(headerCell.width - bodyCell.width) <= scene.alignmentTolerancePx, "column " + col + " header width " + headerCell.width + " != body width " + bodyCell.width);
            }
        }

        function verifyAlignmentAcrossScrollPositions(header, body, expectedColumns) {
            body.contentX = body.originX;
            waitForViewport(header, body, expectedColumns, "start");
            verifyVisibleColumnsAligned(header, body);

            body.contentX = body.originX + Math.round(body.contentWidth / 2);
            waitForViewport(header, body, expectedColumns, "middle");
            verifyVisibleColumnsAligned(header, body);

            body.contentX = body.originX + body.contentWidth - body.width;
            waitForViewport(header, body, expectedColumns, "end");
            // Re-pin to the exact right bound in case loading the final columns shifted originX.
            body.contentX = body.originX + body.contentWidth - body.width;
            waitForViewport(header, body, expectedColumns, "end");
            verifyVisibleColumnsAligned(header, body);
        }

        function init() {
            const header = headerView();
            const body = bodyView();
            verify(header !== null);
            verify(body !== null);
            if (viewModel.tableHeaders.length !== scene.initialColumnCount) {
                scene.applyColumnCount(scene.initialColumnCount);
                wait(scene.relayoutSettleMs);
            }
            body.contentX = body.originX;
            waitForViewport(header, body, scene.initialColumnCount, "start");
        }

        function test_body_content_width_equals_column_width_sum() {
            const body = bodyView();
            verify(body !== null);
            tryCompare(body, "contentWidth", scene.sumWidths(viewModel.tableHeaders));
        }

        function test_header_aligns_across_scroll_and_scrollbar_reaches_end() {
            const header = headerView();
            const body = bodyView();
            verify(header !== null);
            verify(body !== null);
            tryCompare(body, "contentWidth", scene.sumWidths(viewModel.tableHeaders));

            verifyAlignmentAcrossScrollPositions(header, body, scene.initialColumnCount);

            const hbar = body.ScrollBar.horizontal;
            verify(hbar !== null);
            tryVerify(() => hbar.size > 0 && hbar.size < 1);
            tryVerify(() => Math.abs((hbar.position + hbar.size) - 1.0) <= scene.scrollBarEndTolerance);
        }

        function test_header_stays_aligned_after_adding_columns_in_middle() {
            const header = headerView();
            const body = bodyView();
            verify(header !== null);
            verify(body !== null);

            body.contentX = body.originX + Math.round(body.contentWidth / 2);
            waitForViewport(header, body, scene.initialColumnCount, "middle");
            verifyVisibleColumnsAligned(header, body);

            const expandedCount = scene.initialColumnCount + scene.addedColumnCount;
            scene.applyColumnCount(expandedCount);
            tryCompare(body, "contentWidth", scene.sumWidths(viewModel.tableHeaders));
            wait(scene.relayoutSettleMs);
            waitForViewport(header, body, expandedCount, "any");
            verifyVisibleColumnsAligned(header, body);

            verifyAlignmentAcrossScrollPositions(header, body, expandedCount);
        }
    }
}
