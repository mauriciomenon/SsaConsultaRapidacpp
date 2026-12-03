// Qt Quick Test of the saved filters in the "Filtros" button menu (P144): the "Aplicar" and
// "Remover" items exist only while the menu is open, and still apply and remove.
import QtQuick
import QtTest
import "../components" as Components

// The control sits beside the TestCase, not inside it: a TestCase is invisible.
Item {
    id: scene
    width: 480
    height: 480

    QtObject {
        id: preferenceFlow
        property var savedFilters: [
            {
                "name": "Alfa"
            },
            {
                "name": "Beta"
            }
        ]
        property string applied: ""
        property string removed: ""
        function applySavedFilter(name) {
            applied = name;
        }
        function removeSavedFilter(name) {
            removed = name;
        }
    }

    QtObject {
        id: filterViewModel
        function resetFilters() {
        }
    }

    Components.SavedFilterControls {
        id: controls
        width: 200
        height: 32
        viewModel: null
        filterViewModel: filterViewModel
        preferenceFlow: preferenceFlow
        inlineSavedFilters: false
    }

    TestCase {
        name: "SavedFilterControlsMenu"
        when: windowShown

        function menuItemWithText(menu, text) {
            for (let index = 0; index < menu.count; ++index) {
                const item = menu.itemAt(index);
                if (item !== null && item.text === text)
                    return item;
            }
            return null;
        }

        function test_saved_filter_items_exist_only_while_the_menu_is_open() {
            const menu = findChild(controls, "mainFiltersMenu");
            verify(menu !== null);
            verify(!menu.visible);
            const closedCount = menu.count;
            compare(menuItemWithText(menu, "Aplicar: Alfa"), null);

            menu.open();
            tryCompare(menu, "opened", true);
            tryCompare(menu, "count", closedCount + 4);
            const apply = menuItemWithText(menu, "Aplicar: Beta");
            verify(apply !== null);
            // A triggered item closes its menu, as a click does.
            apply.triggered();
            compare(preferenceFlow.applied, "Beta");
            tryCompare(menu, "visible", false);
            tryCompare(menu, "count", closedCount);

            menu.open();
            tryCompare(menu, "opened", true);
            tryCompare(menu, "count", closedCount + 4);
            const remove = menuItemWithText(menu, "Remover: Alfa");
            verify(remove !== null);
            remove.triggered();
            compare(preferenceFlow.removed, "Alfa");
            tryCompare(menu, "visible", false);
            tryCompare(menu, "count", closedCount);
        }
    }
}
