// Qt Quick Test of SsaTable accessibility: status cell name and description without hover.
import QtQuick
import QtTest
import "../components" as Components

TestCase {
    id: testCase
    name: "SsaTableAccessibility"
    when: windowShown
    width: 400
    height: 160

    ListModel {
        id: rows
        signal columnsChanged
        ListElement {
            displayValue: "APV"
        }
    }

    QtObject {
        id: statusProvider
        function statusDescription(code) {
            return code === "APV" ? "Description from view model" : "";
        }
    }

    QtObject {
        id: viewModel
        property var tableHeaders: [
            {
                "key": "situacao",
                "label": "Situacao",
                "width": 160
            }
        ]
        property var tableModel: rows
        property int currentRow: -1
        property var details: ({
                "graphModel": {
                    "nodeCount": 0
                }
            })
        property var filters: statusProvider
        property string sortColumnKey: ""
    }

    Components.SsaTable {
        id: table
        width: 400
        height: 160
        viewModel: viewModel
        density: "normal"
    }

    function statusCell(item) {
        if (item.columnConfig !== undefined && item.columnConfig.key === "situacao")
            return item;
        for (const child of item.children) {
            const cell = statusCell(child);
            if (cell)
                return cell;
        }
        return null;
    }

    function test_description_is_available_without_hover_and_updates() {
        tryVerify(() => statusCell(table) !== null);
        const cell = statusCell(table);
        compare(cell.Accessible.description, statusProvider.statusDescription("APV"));
        compare(cell.Accessible.role, Accessible.Cell);
        compare(cell.Accessible.name, "APV");
        rows.setProperty(0, "displayValue", "UNKNOWN");
        tryCompare(cell, "cellText", "UNKNOWN");
        compare(cell.Accessible.description, "");
        compare(cell.Accessible.name, "UNKNOWN");
    }
}
