// Qt Quick Test of the SsaTable cell menu (owner 2026-12-03, A18-A20): the open items come
// first, then filter, copy and columns; the filter texts never carry the cell value, and the
// open items say "Abrir no SAM".
import QtQuick
import QtTest
import "../components" as Components

// The tables sit beside the TestCase, not inside it: a TestCase is invisible and its children
// get no mouse events.
Item {
    id: scene
    width: 400
    height: 320

    ListModel {
        id: rows
        signal columnsChanged
        function ssaNumberAt(row) {
            return "202600001";
        }
        function rowText(row) {
            return get(row).displayValue;
        }
        ListElement {
            displayValue: "Troca de motor"
        }
    }

    QtObject {
        id: columnFilters
        property int calls: 0
        property string columnKey: ""
        property string value: ""
        property bool exclude: false
        function canFilterByCell(key) {
            return true;
        }
        function filterByCellValue(key, cellValue, excluded) {
            calls += 1;
            columnKey = key;
            value = cellValue;
            exclude = excluded;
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
        property var tableHeaders: [
            {
                "key": "descricao",
                "label": "Descricao",
                "width": 360
            }
        ]
        property var tableModel: rows
        property int currentRow: -1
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
    }

    Components.SsaTable {
        id: tabbedTable
        width: 400
        height: 160
        viewModel: viewModel
        density: "normal"
        internalBrowserAvailable: true
    }

    Components.SsaTable {
        id: plainTable
        y: 160
        width: 400
        height: 160
        viewModel: viewModel
        density: "normal"
    }

    TestCase {
        name: "SsaTableMenu"
        when: windowShown

        // 200 characters with "&": the menu text never shows it, the filter gets all of it.
        readonly property string longValue: "Troca de motor & bomba ".repeat(9).substring(0, 200)

        // Separators have no actionId and show as "-".
        function actionIds(table) {
            const menu = findChild(table, "cellContextMenu");
            const ids = [];
            for (let index = 0; index < menu.count; ++index) {
                const item = menu.itemAt(index);
                ids.push(item.actionId !== undefined ? item.actionId : "-");
            }
            return ids;
        }

        function descriptionCell(item) {
            if (item.columnConfig !== undefined && item.columnConfig.key === "descricao")
                return item;
            for (const child of item.children) {
                const cell = descriptionCell(child);
                if (cell)
                    return cell;
            }
            return null;
        }

        function init() {
            columnFilters.calls = 0;
            columnFilters.columnKey = "";
            columnFilters.value = "";
            columnFilters.exclude = false;
        }

        function test_menu_order_beside_the_sam_tabs() {
            compare(actionIds(tabbedTable), ["open_sam", "open_sam_external", "open_details", "-", "filter_equals_cell", "filter_different_cell", "-", "copy_cell", "copy_row", "copy_ssa", "copy_graph_svg", "-", "configure_columns_from_cell"]);
        }

        function test_menu_order_without_the_sam_tabs() {
            tryVerify(() => findChild(plainTable, "openSamExternalAction") === null);
            compare(actionIds(plainTable), ["open_sam", "open_details", "-", "filter_equals_cell", "filter_different_cell", "-", "copy_cell", "copy_row", "copy_ssa", "copy_graph_svg", "-", "configure_columns_from_cell"]);
            compare(findChild(plainTable, "openSamAction").text, "Abrir SAM");
        }

        function test_menu_texts() {
            compare(findChild(tabbedTable, "openSamAction").text, "Abrir no SAM");
            compare(findChild(tabbedTable, "openSamExternalAction").text, "Abrir no SAM (navegador)");
            compare(findChild(tabbedTable, "filterEqualsCellAction").text, "Filtrar igual");
            compare(findChild(tabbedTable, "filterDifferentCellAction").text, "Filtrar diferente");
        }

        function test_long_value_stays_out_of_the_texts_and_goes_whole_to_the_filter() {
            compare(longValue.length, 200);
            const menu = findChild(tabbedTable, "cellContextMenu");
            const equals = findChild(tabbedTable, "filterEqualsCellAction");
            const different = findChild(tabbedTable, "filterDifferentCellAction");
            rows.setProperty(0, "displayValue", longValue);
            tryVerify(() => descriptionCell(tabbedTable) !== null && descriptionCell(tabbedTable).cellText === longValue);
            const cell = descriptionCell(tabbedTable);
            mouseClick(cell, cell.width / 2, cell.height / 2, Qt.RightButton);
            tryVerify(() => menu.opened);
            compare(equals.text, "Filtrar igual");
            compare(different.text, "Filtrar diferente");
            verify(equals.enabled);
            verify(different.enabled);

            equals.triggered();
            compare(columnFilters.calls, 1);
            compare(columnFilters.columnKey, "descricao");
            compare(columnFilters.value, longValue);
            compare(columnFilters.exclude, false);

            different.triggered();
            compare(columnFilters.calls, 2);
            compare(columnFilters.value, longValue);
            compare(columnFilters.exclude, true);
            menu.close();
            tryCompare(menu, "visible", false);
        }

        // PR #18 review: the column menu opened at the right end of a header ends inside the
        // window.
        function test_header_menu_stays_inside_the_window() {
            const cell = findChild(tabbedTable, "ssaHeaderCell_descricao");
            verify(cell !== null);
            const menu = cell.contextMenuForSmoke;
            verify(menu !== null);
            mouseClick(cell, cell.width - 12, cell.height / 2, Qt.RightButton);
            tryVerify(() => menu.opened);
            const overlay = menu.parent;
            const r = menu.background.mapToItem(overlay, 0, 0, menu.background.width, menu.background.height);
            console.info("header menu at", r.x, r.y, r.width, r.height, "in", overlay.width, overlay.height);
            verify(r.x >= 0 && r.y >= 0 && r.x + r.width <= overlay.width && r.y + r.height <= overlay.height);
            menu.close();
            tryCompare(menu, "visible", false);
        }

        function test_cell_label_property_is_gone() {
            verify(tabbedTable.contextCellLabel === undefined);
        }
    }
}
