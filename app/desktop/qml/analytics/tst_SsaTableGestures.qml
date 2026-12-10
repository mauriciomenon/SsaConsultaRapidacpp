// Qt Quick Test of the SsaTable gestures on the SSA number (the owner asked for table gestures
// on 2026-12-02, P145; which click does what is a Claude choice 2026-12-03, not asked to the
// owner): a click copies it, a double click asks to open the SSA, and the cell menu offers the
// browser as a second item only in a build with the SAM tabs.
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
            return get(row).displayValue;
        }
        function rowText(row) {
            return get(row).displayValue;
        }
        ListElement {
            displayValue: "202600001"
        }
    }

    QtObject {
        id: columnFilters
        function canFilterByCell(columnKey) {
            return false;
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
                "key": "numero_ssa",
                "label": "No SSA",
                "width": 160,
                "opensSam": true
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

    SignalSpy {
        id: copySpy
        target: tabbedTable
        signalName: "copyTextRequested"
    }

    SignalSpy {
        id: openSpy
        target: tabbedTable
        signalName: "openRequested"
    }

    SignalSpy {
        id: externalSpy
        target: tabbedTable
        signalName: "openExternalRequested"
    }

    SignalSpy {
        id: detailsSpy
        target: tabbedTable
        signalName: "detailsWindowRequested"
    }

    TestCase {
        name: "SsaTableGestures"
        when: windowShown

        function numberCell(item) {
            if (item.columnConfig !== undefined && item.columnConfig.key === "numero_ssa")
                return item;
            for (const child of item.children) {
                const cell = numberCell(child);
                if (cell)
                    return cell;
            }
            return null;
        }

        function init() {
            copySpy.clear();
            openSpy.clear();
            externalSpy.clear();
            detailsSpy.clear();
            viewModel.currentRow = -1;
        }

        function test_click_on_the_number_copies_it_and_opens_nothing() {
            tryVerify(() => numberCell(tabbedTable) !== null);
            mouseClick(numberCell(tabbedTable));
            compare(viewModel.currentRow, 0);
            compare(copySpy.count, 1);
            compare(copySpy.signalArguments[0][0], "202600001");
            compare(openSpy.count, 0);
            compare(externalSpy.count, 0);
            compare(detailsSpy.count, 0);
        }

        function test_double_click_on_the_number_asks_to_open_once() {
            tryVerify(() => numberCell(tabbedTable) !== null);
            mouseDoubleClickSequence(numberCell(tabbedTable));
            compare(openSpy.count, 1);
            // Only the first click copies: the second one is the double click.
            compare(copySpy.count, 1);
            compare(externalSpy.count, 0);
            compare(detailsSpy.count, 0);
        }

        function test_right_double_click_on_the_number_opens_nothing() {
            tryVerify(() => numberCell(tabbedTable) !== null);
            const menu = findChild(tabbedTable, "cellContextMenu");
            const cell = numberCell(tabbedTable);
            // The menu opens at the pointer and normally takes the second press. Dismissed at once,
            // it stands for a second press that lands beside the menu (the pointer moved a little)
            // and reaches the cell as a double click.
            const dismiss = () => {
                if (menu.visible)
                    menu.visible = false;
            };
            menu.visibleChanged.connect(dismiss);
            mouseDoubleClickSequence(cell, cell.width / 2, cell.height / 2, Qt.RightButton);
            menu.visibleChanged.disconnect(dismiss);
            compare(openSpy.count, 0);
            compare(detailsSpy.count, 0);
        }

        function test_cell_menu_offers_the_browser_only_beside_the_sam_tabs() {
            const menu = findChild(tabbedTable, "cellContextMenu");
            const open = findChild(tabbedTable, "openSamAction");
            const external = findChild(tabbedTable, "openSamExternalAction");
            verify(open !== null);
            verify(external !== null);
            compare(open.text, "Abrir no SAM");
            compare(external.text, "Abrir no SAM (navegador)");
            compare(external.actionId, "open_sam_external");
            // The entries are enabled only for the row the right click fell on.
            verify(!external.enabled);
            tryVerify(() => numberCell(tabbedTable) !== null);
            const cell = numberCell(tabbedTable);
            mouseClick(cell, cell.width / 2, cell.height / 2, Qt.RightButton);
            tryVerify(() => menu.opened);
            verify(open.enabled);
            verify(external.enabled);
            external.triggered();
            compare(externalSpy.count, 1);
            compare(openSpy.count, 0);
            open.triggered();
            compare(openSpy.count, 1);
            menu.close();

            compare(findChild(plainTable, "openSamAction").text, "Abrir SAM");
            tryVerify(() => findChild(plainTable, "openSamExternalAction") === null);
        }
    }
}
