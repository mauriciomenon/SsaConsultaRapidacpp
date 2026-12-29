// Qt Quick Test of SsaTable header alignment across horizontal scrolling and column additions.
import QtQuick
import QtQuick.Controls
import Qt.labs.qmlmodels
import QtTest
import SsaConsultaRapida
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
    readonly property int fakeMinColumnWidth: 80
    readonly property int fakeMaxColumnWidth: 2400
    readonly property int longTextLength: 2000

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
            property var customColumnTexts: ({})
            signal columnsChanged
            function ssaNumberAt(row) {
                return "202600001";
            }
            function rowText(row) {
                return "row-" + row;
            }
            function columnTexts(column) {
                if (customColumnTexts !== undefined && customColumnTexts !== null && customColumnTexts[column] !== undefined)
                    return customColumnTexts[column];
                const result = [];
                const key = "c" + column;
                for (let index = 0; index < rows.length; ++index) {
                    const row = rows[index];
                    result.push(row !== undefined && row[key] !== undefined ? String(row[key]) : "");
                }
                return result;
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
        property string focusedColumnKey: ""
        function setFilterPanelFocusColumn(key) {
            focusedColumnKey = key;
        }
        function resetSort() {
        }
    }

    QtObject {
        id: columnFlowStub
        property int minColumnWidth: scene.fakeMinColumnWidth
        property int maxColumnWidth: scene.fakeMaxColumnWidth
        property var appliedMaps: []
        property var widthCalls: []
        property var moveCalls: []
        signal columnSettingsApplied

        function canHideColumn(key) {
            return true;
        }
        function setColumnVisibleAndApply(key, visible) {
            return true;
        }
        function setColumnWidthAndApply(key, width) {
            widthCalls = widthCalls.concat([
                {
                    "key": key,
                    "width": width
                }
            ]);
            return true;
        }
        function moveVisibleColumnAndApply(from, to) {
            moveCalls = moveCalls.concat([
                {
                    "from": from,
                    "to": to
                }
            ]);
            return true;
        }
        function setColumnWidthsAndApply(widths) {
            appliedMaps = appliedMaps.concat([widths]);
            return true;
        }
    }

    Text {
        id: measureText
        visible: false
        textFormat: Text.PlainText
        font.pixelSize: ssaTable.textSize
        font.bold: false
        font.weight: Font.Normal
    }

    Components.SsaTable {
        id: ssaTable
        width: scene.width
        height: scene.height
        viewModel: viewModel
        columnSettings: columnFlowStub
        columnFlow: columnFlowStub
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

        function findMenuItem(menu, name) {
            verify(menu !== null, "header menu for " + name);
            for (let index = 0; index < menu.count; ++index) {
                const item = menu.itemAt(index);
                if (item !== null && item.objectName === name)
                    return item;
            }
            return null;
        }

        // Review of PR 28: an open menu keeps its column when the order of the columns changes under
        // it, and does nothing when that column is gone.
        function test_open_header_menu_fits_its_own_column_after_a_change_of_order_data() {
            return [
                {
                    "tag": "moved",
                    "keep": true,
                    "applied": ["c1"]
                },
                {
                    "tag": "removed",
                    "keep": false,
                    "applied": []
                }
            ];
        }
        function test_open_header_menu_fits_its_own_column_after_a_change_of_order(data) {
            const cell = ssaTable.headerCellForSmoke("c1");
            verify(cell !== null);
            const menu = cell.contextMenuForSmoke;
            mouseClick(cell, cell.width / 2, cell.height / 2, Qt.RightButton);
            tryVerify(() => menu.opened);
            const headers = viewModel.tableHeaders.slice();
            const column = headers.splice(1, 1)[0];
            if (data.keep)
                headers.splice(3, 0, column);
            viewModel.tableHeaders = headers;
            tryVerify(() => ssaTable.headerCellForSmoke("c2") !== null && ssaTable.headerCellForSmoke("c2").section === 1);
            columnFlowStub.appliedMaps = [];
            const fitAction = findMenuItem(menu, "fitColumnAction");
            verify(fitAction !== null);
            mouseClick(fitAction);
            compare(columnFlowStub.appliedMaps.map(map => Object.keys(map)[0]), data.applied);
            scene.applyColumnCount(scene.initialColumnCount);
            wait(scene.relayoutSettleMs);
        }

        // P194: a page that arrives makes the header cells again; the menu the user has open stays,
        // its action still works on its column, and the menu goes away when it closes.
        function test_open_header_menu_outlives_its_cell() {
            const cell = ssaTable.headerCellForSmoke("c1");
            verify(cell !== null);
            const menu = cell.contextMenuForSmoke;
            verify(menu !== null);
            let discarded = 0;
            menu.Component.destruction.connect(() => ++discarded);
            viewModel.focusedColumnKey = "";
            mouseClick(cell, cell.width / 2, cell.height / 2, Qt.RightButton);
            tryVerify(() => menu.opened);

            scene.applyColumnCount(scene.initialColumnCount + scene.addedColumnCount);
            tryVerify(() => {
                const again = ssaTable.headerCellForSmoke("c1");
                return again !== null && again.contextMenuForSmoke !== null && again.contextMenuForSmoke !== menu;
            });
            compare(discarded, 0, "the menu died with its cell");
            verify(menu.opened);
            mouseClick(findMenuItem(menu, "filterColumnAction"));
            compare(viewModel.focusedColumnKey, "c1");
            tryVerify(() => discarded === 1);
        }

        // Seen in a real window on 2026-12-26: the name tooltip of the title stayed over its menu.
        function test_header_tooltip_is_off_while_a_header_menu_is_open() {
            // The table makes its header cells again while it settles.
            const settledCell = () => {
                tryVerify(() => !ssaTable.relayoutPendingForSmoke);
                wait(scene.relayoutSettleMs);
                const found = ssaTable.headerCellForSmoke("c1");
                verify(found !== null);
                return found;
            };
            const cell = settledCell();
            const menu = cell.contextMenuForSmoke;
            mouseMove(cell, cell.width / 2, cell.height / 2);
            tryVerify(() => cell.ToolTip.visible);
            mouseClick(cell, cell.width / 2, cell.height / 2, Qt.RightButton);
            tryVerify(() => menu.opened);
            verify(!cell.ToolTip.visible);

            // The cell a new page makes under the pointer shows no tooltip either.
            scene.applyColumnCount(scene.initialColumnCount + scene.addedColumnCount);
            const again = settledCell();
            verify(again.contextMenuForSmoke !== menu);
            mouseMove(again, again.width / 2 + 1, again.height / 2);
            verify(menu.opened && !again.ToolTip.visible);

            menu.close();
            tryCompare(ssaTable, "openHeaderMenus", 0);
            mouseMove(again, again.width / 2, again.height / 2);
            tryVerify(() => again.ToolTip.visible);
        }

        function test_best_fit_short_column_fits_widest_text_and_header() {
            const headerCell = ssaTable.headerCellForSmoke("c0");
            verify(headerCell !== null);
            const menu = headerCell.contextMenuForSmoke;
            const fitAction = findMenuItem(menu, "fitColumnAction");
            const fitAllAction = findMenuItem(menu, "fitVisibleColumnsAction");
            verify(fitAction !== null && fitAllAction !== null);
            verify(fitAction.enabled && fitAllAction.enabled);

            const sampleText = "Texto intermediario de teste";
            const wideHeaderLabel = "Cabecalho mais largo que celulas";
            const originalHeaders = viewModel.tableHeaders;
            columnFlowStub.appliedMaps = [];
            try {
                viewModel.tableModel.customColumnTexts = ({
                        "0": ["Curto", sampleText, "Outro"]
                    });
                measureText.text = sampleText;
                const expectedCellFit = Math.ceil(measureText.implicitWidth) + 2 * ssaTable.cellHorizontalMargin;
                fitAction.triggered();
                compare(columnFlowStub.appliedMaps.length, 1);
                compare(Object.keys(columnFlowStub.appliedMaps[0]), ["c0"]);
                verify(Math.abs(columnFlowStub.appliedMaps[0]["c0"] - expectedCellFit) <= scene.alignmentTolerancePx, "cell best fit " + columnFlowStub.appliedMaps[0]["c0"] + " vs expected " + expectedCellFit);

                // When the header label (plus sort mark) is wider than every cell, it sets the width.
                const updatedHeaders = originalHeaders.slice();
                updatedHeaders[0] = Object.assign({}, originalHeaders[0], {
                    "label": wideHeaderLabel
                });
                viewModel.tableHeaders = updatedHeaders;
                let updatedHeaderCell = null;
                tryVerify(() => (updatedHeaderCell = ssaTable.headerCellForSmoke("c0")) !== null);
                const updatedFitAction = findMenuItem(updatedHeaderCell.contextMenuForSmoke, "fitColumnAction");
                const updatedFitAllAction = findMenuItem(updatedHeaderCell.contextMenuForSmoke, "fitVisibleColumnsAction");
                verify(updatedFitAction !== null && updatedFitAllAction !== null);
                viewModel.tableModel.customColumnTexts = ({
                        "0": ["a", "b"]
                    });
                measureText.text = wideHeaderLabel;
                const expectedHeaderFit = Math.ceil(measureText.implicitWidth) + ssaTable.sortArrowRoom + 2 * ssaTable.cellHorizontalMargin;
                columnFlowStub.appliedMaps = [];
                updatedFitAction.triggered();
                compare(columnFlowStub.appliedMaps.length, 1);
                verify(Math.abs(columnFlowStub.appliedMaps[0]["c0"] - expectedHeaderFit) <= scene.alignmentTolerancePx, "header best fit " + columnFlowStub.appliedMaps[0]["c0"] + " vs expected " + expectedHeaderFit);

                // Without columnSettings or columnFlow the best-fit actions are disabled.
                ssaTable.columnSettings = null;
                verify(!updatedFitAction.enabled && !updatedFitAllAction.enabled);
                ssaTable.columnSettings = columnFlowStub;
                ssaTable.columnFlow = null;
                verify(!updatedFitAction.enabled && !updatedFitAllAction.enabled);
            } finally {
                ssaTable.columnSettings = columnFlowStub;
                ssaTable.columnFlow = columnFlowStub;
                viewModel.tableHeaders = originalHeaders;
                viewModel.tableModel.customColumnTexts = ({});
                columnFlowStub.appliedMaps = [];
                tryVerify(() => ssaTable.headerCellForSmoke("c0") !== null);
            }
        }

        // Owner 2026-12-28: the sorted column shows the arrow drawing after its title, never a
        // letter, also when the title is cut or centered.
        function test_the_sorted_column_draws_its_arrow_after_the_title() {
            const originalHeaders = viewModel.tableHeaders;
            const arrowOf = key => findChild(ssaTable.headerCellForSmoke(key), "ssaHeaderSortArrow");
            try {
                for (const title of ["Sit.", "Um titulo bem maior que a coluna que o mostra"]) {
                    for (const key of ["c0", "situacao"]) {
                        for (const ascending of [true, false]) {
                            const headers = originalHeaders.slice();
                            headers[0] = Object.assign({}, originalHeaders[0], {
                                "key": key,
                                "label": title,
                                "sorted": true,
                                "sortAscending": ascending
                            });
                            viewModel.tableHeaders = headers;
                            // The table makes its header cells again a moment after the headers change.
                            const drawing = ascending ? "chevron-up.svg" : "chevron-down.svg";
                            tryVerify(() => ssaTable.headerCellForSmoke(key) !== null && arrowOf(key).visible && String(arrowOf(key).source).endsWith(drawing));
                            const cell = ssaTable.headerCellForSmoke(key);
                            const arrow = arrowOf(key);
                            const what = title + " " + key;
                            let label = null;
                            for (let index = 0; index < cell.children.length; ++index)
                                label = cell.children[index].text === title ? cell.children[index] : label;
                            verify(label !== null, what);
                            const titleEnd = label.x + (cell.centerText ? (label.width + Math.min(label.contentWidth, label.width)) / 2 : Math.min(label.contentWidth, label.width));
                            verify(arrow.x >= titleEnd, what + ": " + arrow.x + " after " + titleEnd);
                            verify(arrow.x + arrow.width <= cell.width - ssaTable.cellHorizontalMargin + 1, what + ": ends at " + (arrow.x + arrow.width) + " of " + cell.width);
                            verify(!arrowOf("c1").visible);
                        }
                    }
                }
            } finally {
                viewModel.tableHeaders = originalHeaders;
                tryVerify(() => ssaTable.headerCellForSmoke("c0") !== null);
            }
        }

        function test_best_fit_clamps_long_text_to_half_table_width() {
            const body = bodyView();
            const headerCell = ssaTable.headerCellForSmoke("c0");
            verify(body !== null && headerCell !== null);
            const fitAction = findMenuItem(headerCell.contextMenuForSmoke, "fitColumnAction");
            verify(fitAction !== null);

            columnFlowStub.appliedMaps = [];
            try {
                viewModel.tableModel.customColumnTexts = ({
                        "0": ["A".repeat(scene.longTextLength)]
                    });
                const expectedLimit = Math.floor(body.width * ssaTable.bestFitMaxShareOfTable);
                verify(expectedLimit > columnFlowStub.minColumnWidth && expectedLimit < columnFlowStub.maxColumnWidth);
                fitAction.triggered();
                compare(columnFlowStub.appliedMaps.length, 1);
                compare(columnFlowStub.appliedMaps[0]["c0"], expectedLimit);
            } finally {
                viewModel.tableModel.customColumnTexts = ({});
                columnFlowStub.appliedMaps = [];
            }
        }

        function test_best_fit_raises_narrow_column_to_minimum_width() {
            const originalHeaders = viewModel.tableHeaders;
            columnFlowStub.appliedMaps = [];
            try {
                const updatedHeaders = originalHeaders.slice();
                updatedHeaders[0] = Object.assign({}, originalHeaders[0], {
                    "label": "X"
                });
                viewModel.tableHeaders = updatedHeaders;
                let updatedHeaderCell = null;
                tryVerify(() => (updatedHeaderCell = ssaTable.headerCellForSmoke("c0")) !== null);
                const fitAction = findMenuItem(updatedHeaderCell.contextMenuForSmoke, "fitColumnAction");
                verify(fitAction !== null);
                viewModel.tableModel.customColumnTexts = ({
                        "0": ["1"]
                    });
                measureText.text = "X";
                verify(Math.ceil(measureText.implicitWidth) + ssaTable.sortArrowRoom + 2 * ssaTable.cellHorizontalMargin < columnFlowStub.minColumnWidth);
                fitAction.triggered();
                compare(columnFlowStub.appliedMaps.length, 1);
                compare(columnFlowStub.appliedMaps[0]["c0"], columnFlowStub.minColumnWidth);
            } finally {
                viewModel.tableHeaders = originalHeaders;
                viewModel.tableModel.customColumnTexts = ({});
                columnFlowStub.appliedMaps = [];
                tryVerify(() => ssaTable.headerCellForSmoke("c0") !== null);
            }
        }

        function test_fit_visible_columns_applies_once_with_every_key() {
            const body = bodyView();
            const headerCell = ssaTable.headerCellForSmoke("c0");
            verify(body !== null && headerCell !== null);
            const fitAllAction = findMenuItem(headerCell.contextMenuForSmoke, "fitVisibleColumnsAction");
            verify(fitAllAction !== null && fitAllAction.enabled);

            columnFlowStub.appliedMaps = [];
            try {
                fitAllAction.triggered();
                compare(columnFlowStub.appliedMaps.length, 1);
                const applied = columnFlowStub.appliedMaps[0];
                const expectedLimit = Math.floor(body.width * ssaTable.bestFitMaxShareOfTable);
                compare(Object.keys(applied).length, viewModel.tableHeaders.length);
                for (let column = 0; column < viewModel.tableHeaders.length; ++column) {
                    const key = viewModel.tableHeaders[column].key;
                    verify(applied[key] !== undefined, "missing key " + key);
                    verify(applied[key] >= columnFlowStub.minColumnWidth && applied[key] <= expectedLimit, key + " width " + applied[key]);
                }
            } finally {
                columnFlowStub.appliedMaps = [];
            }
        }

        function test_column_settings_applied_signal_keeps_header_aligned() {
            const header = headerView();
            const body = bodyView();
            verify(header !== null && body !== null);

            body.contentX = body.originX + Math.round(body.contentWidth / 2);
            waitForViewport(header, body, scene.initialColumnCount, "middle");
            verifyVisibleColumnsAligned(header, body);

            columnFlowStub.columnSettingsApplied();
            wait(scene.relayoutSettleMs);
            waitForViewport(header, body, scene.initialColumnCount, "any");
            verifyVisibleColumnsAligned(header, body);

            const visibleKey = viewModel.tableHeaders[body.leftColumn].key;
            const visibleHeaderCell = ssaTable.headerCellForSmoke(visibleKey);
            verify(visibleHeaderCell !== null);
            const realignAction = findMenuItem(visibleHeaderCell.contextMenuForSmoke, "realignColumnsAction");
            verify(realignAction !== null && realignAction.enabled);
            realignAction.triggered();
            wait(scene.relayoutSettleMs);
            waitForViewport(header, body, scene.initialColumnCount, "any");
            verifyVisibleColumnsAligned(header, body);
        }

        // Review 2026-12-17: while a column is resized live, the header cells follow the
        // preview width of the body, and the preview ends cleanly.
        function test_live_resize_preview_keeps_header_aligned() {
            const header = headerView();
            const body = bodyView();
            verify(header !== null && body !== null);
            waitForViewport(header, body, scene.initialColumnCount, "start");
            const column = body.leftColumn;
            const previewWidth = viewModel.tableHeaders[column].width + 137;

            ssaTable.previewColumnIndex = column;
            ssaTable.previewColumnWidth = previewWidth;
            body.forceLayout();
            tryVerify(() => {
                const cell = header.itemAtCell(Qt.point(column, 0));
                return cell !== null && Math.abs(cell.width - previewWidth) <= scene.alignmentTolerancePx;
            }, 5000, "header cell follows the preview width");
            verifyVisibleColumnsAligned(header, body);

            ssaTable.endColumnPreview();
            tryVerify(() => {
                const cell = header.itemAtCell(Qt.point(column, 0));
                return cell !== null && Math.abs(cell.width - viewModel.tableHeaders[column].width) <= scene.alignmentTolerancePx;
            }, 5000, "header cell back to its width");
            verifyVisibleColumnsAligned(header, body);
        }

        // Owner 2026-12-18 ("o redimensionamento das colunas com mouse esta absolutamente quebrado arrasta de
        // forma desvinculada e nao faz nada"): a mouse drag on the right edge of a header cell follows the
        // pointer while it moves and sets that width when released.
        function test_mouse_drag_on_the_resize_handle_sets_the_column_width() {
            const header = headerView();
            const body = bodyView();
            verify(header !== null && body !== null);
            waitForViewport(header, body, scene.initialColumnCount, "start");
            const column = body.leftColumn;
            const cell = header.itemAtCell(Qt.point(column, 0));
            verify(cell !== null);
            const startWidth = cell.width;
            const step = 60;
            const handleX = cell.width - ssaTable.resizeHandleWidth / 2;
            const y = cell.height / 2;
            columnFlowStub.widthCalls = [];
            mousePress(cell, handleX, y, Qt.LeftButton);
            for (let moved = 10; moved <= step; moved += 10) {
                mouseMove(cell, handleX + moved, y, -1, Qt.LeftButton);
                const live = header.itemAtCell(Qt.point(column, 0));
                verify(live !== null && Math.abs(live.width - (startWidth + moved)) <= scene.alignmentTolerancePx, "live width " + (live ? live.width : "none") + " vs " + (startWidth + moved));
            }
            mouseRelease(cell, handleX + step, y, Qt.LeftButton);
            compare(columnFlowStub.widthCalls.length, 1);
            verify(Math.abs(columnFlowStub.widthCalls[0].width - (startWidth + step)) <= scene.alignmentTolerancePx, "applied width " + columnFlowStub.widthCalls[0].width + " vs " + (startWidth + step));
            ssaTable.endColumnPreview();
        }

        // 2026-12-24: a click on the resize edge with no drag sets no width. With a larger font a column
        // at its default width is drawn wider than stored, and the click stored that width as one the
        // user chose.
        function test_click_on_the_resize_handle_without_a_drag_sets_no_width() {
            const header = headerView();
            verify(header !== null);
            const savedFontSize = Theme.fontSize;
            const originalHeaders = viewModel.tableHeaders;
            const headers = scene.buildHeaders(scene.initialColumnCount);
            headers[0].defaultWidth = headers[0].width; // never set by the user
            try {
                viewModel.tableHeaders = headers;
                Theme.fontSize = "larger";
                const shownWidth = ssaTable.columnWidthFor(0);
                verify(shownWidth > headers[0].width, "drawn " + shownWidth + ", stored " + headers[0].width);
                let cell = null;
                tryVerify(() => {
                    cell = header.itemAtCell(Qt.point(0, 0));
                    return cell !== null && Math.abs(cell.width - shownWidth) <= scene.alignmentTolerancePx;
                }, 5000, "title cell at the drawn width");
                columnFlowStub.widthCalls = [];
                mouseClick(cell, cell.width - ssaTable.resizeHandleWidth / 2, cell.height / 2, Qt.LeftButton);
                compare(columnFlowStub.widthCalls.length, 0);
                compare(ssaTable.previewColumnIndex, -1);
                compare(ssaTable.columnWidthFor(0), shownWidth);
            } finally {
                columnFlowStub.widthCalls = [];
                Theme.fontSize = savedFontSize;
                viewModel.tableHeaders = originalHeaders;
                wait(scene.relayoutSettleMs);
            }
        }

        // Review of PR #23: every header cell got column 0, so "Ajustar largura" on a later
        // column fitted the first one; the fit goes to the column of the menu.
        function test_fit_on_a_later_column_sets_that_column() {
            const key = "c2";
            const headerCell = ssaTable.headerCellForSmoke(key);
            verify(headerCell !== null);
            const fitAction = findMenuItem(headerCell.contextMenuForSmoke, "fitColumnAction");
            verify(fitAction !== null && fitAction.enabled);
            columnFlowStub.appliedMaps = [];
            try {
                fitAction.triggered();
                compare(columnFlowStub.appliedMaps.length, 1);
                compare(Object.keys(columnFlowStub.appliedMaps[0]), [key]);
            } finally {
                columnFlowStub.appliedMaps = [];
            }
        }

        // Review of PR #23: dragging the title of a later column onto the column on its left
        // moves that column, not the first one.
        function test_header_drag_reorders_a_later_column() {
            const header = headerView();
            const body = bodyView();
            verify(header !== null && body !== null);
            waitForViewport(header, body, scene.initialColumnCount, "start");
            const from = 2;
            const to = 1;
            const source = header.itemAtCell(Qt.point(from, 0));
            const target = header.itemAtCell(Qt.point(to, 0));
            verify(source !== null && target !== null);
            const pressX = ssaTable.reorderHandleWidth / 2;
            const y = source.height / 2;
            const dropX = target.mapToItem(source, target.width / 2, y).x;
            columnFlowStub.moveCalls = [];
            mousePress(source, pressX, y, Qt.LeftButton);
            mouseMove(source, (pressX + dropX) / 2, y, -1, Qt.LeftButton);
            mouseMove(source, dropX, y, -1, Qt.LeftButton);
            mouseRelease(source, dropX, y, Qt.LeftButton);
            compare(columnFlowStub.moveCalls.length, 1);
            compare(columnFlowStub.moveCalls[0].from, from);
            compare(columnFlowStub.moveCalls[0].to, to);
        }

        // P157 (13), rule 40: the font size option moves the table text, the row and title heights
        // and a column at its default width; a width the user set stays. "normal" is today's table.
        function test_table_follows_the_font_size_option() {
            const header = headerView();
            const body = bodyView();
            verify(header !== null && body !== null);
            const savedFontSize = Theme.fontSize;
            const originalHeaders = viewModel.tableHeaders;
            const headers = scene.buildHeaders(scene.initialColumnCount);
            headers[0].defaultWidth = headers[0].width; // never set by the user
            headers[1].defaultWidth = headers[1].width + 30; // set by the user
            try {
                viewModel.tableHeaders = headers;
                body.contentX = body.originX;
                for (const size of ["normal", "larger"]) {
                    Theme.fontSize = size;
                    const growth = Math.max(1, Theme.fontScale);
                    const shownDefault = Math.round(headers[0].width * growth);
                    compare(ssaTable.textSize, Math.max(11, Math.round(13 * Theme.fontScale)), size + " text");
                    compare(ssaTable.rowHeight, Math.round(30 * growth), size + " row");
                    compare(ssaTable.headerHeight, Math.round(30 * growth), size + " title");
                    compare(ssaTable.columnWidthFor(0), shownDefault, size + " default width");
                    compare(ssaTable.columnWidthFor(1), headers[1].width, size + " width set by the user");
                    tryVerify(() => {
                        const titleCell = header.itemAtCell(Qt.point(0, 0));
                        const bodyCell = body.itemAtCell(Qt.point(0, body.topRow));
                        const userCell = body.itemAtCell(Qt.point(1, body.topRow));
                        return titleCell !== null && bodyCell !== null && userCell !== null && Math.abs(titleCell.width - shownDefault) <= scene.alignmentTolerancePx && Math.abs(bodyCell.width - shownDefault) <= scene.alignmentTolerancePx && Math.abs(bodyCell.height - ssaTable.rowHeight) <= scene.alignmentTolerancePx && Math.abs(userCell.width - headers[1].width) <= scene.alignmentTolerancePx;
                    }, 5000, size + " cells");
                }
            } finally {
                Theme.fontSize = savedFontSize;
                viewModel.tableHeaders = originalHeaders;
                wait(scene.relayoutSettleMs);
            }
        }

        // P157 (13), rule 40: the "f" mark of a filtered column is never below 11 px (it was 9 px
        // at the compact density and 10 px at the normal one).
        function test_filter_mark_never_below_eleven_px() {
            const header = headerView();
            const body = bodyView();
            verify(header !== null && body !== null);
            const savedFontSize = Theme.fontSize;
            const originalHeaders = viewModel.tableHeaders;
            const headers = scene.buildHeaders(scene.initialColumnCount);
            headers[0].filtered = true;
            try {
                viewModel.tableHeaders = headers;
                body.contentX = body.originX;
                for (const density of ["compact", "normal"]) {
                    ssaTable.density = density;
                    for (const size of ["small", "normal"]) {
                        Theme.fontSize = size;
                        let mark = null;
                        tryVerify(() => {
                            const cell = header.itemAtCell(Qt.point(0, 0));
                            mark = cell !== null ? findChild(cell, "ssaHeaderFilterMark") : null;
                            return mark !== null && mark.visible;
                        }, 5000, density + " " + size + " mark");
                        verify(mark.font.pixelSize >= 11, density + " " + size + ": " + mark.font.pixelSize + " px");
                    }
                }
            } finally {
                ssaTable.density = "normal";
                Theme.fontSize = savedFontSize;
                viewModel.tableHeaders = originalHeaders;
                wait(scene.relayoutSettleMs);
            }
        }
    }
}
