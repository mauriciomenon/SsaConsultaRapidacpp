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

    // At the bottom of the window, with the strip of tags and its "..." menu.
    Components.SavedFilterControls {
        id: inlineControls
        y: scene.height - height
        width: 340
        height: 32
        viewModel: null
        filterViewModel: filterViewModel
        preferenceFlow: preferenceFlow
        savedFiltersMaximumWidth: 200
    }

    TestCase {
        name: "SavedFilterControlsMenu"
        when: windowShown

        property var startFilters: []

        function initTestCase() {
            startFilters = preferenceFlow.savedFilters;
        }

        // A test that fails midway still gives the next one the two filters.
        function cleanup() {
            preferenceFlow.savedFilters = startFilters;
        }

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

        function insideWindow(menu) {
            const overlay = menu.parent;
            const r = menu.background.mapToItem(overlay, 0, 0, menu.background.width, menu.background.height);
            console.info(menu.objectName, "at", r.x, r.y, r.width, r.height, "in", overlay.width, overlay.height);
            return r.x >= 0 && r.y >= 0 && r.x + r.width <= overlay.width && r.y + r.height <= overlay.height;
        }

        // PR #18 review: the saved filters of these menus are made only when they open, after the
        // menu is placed; with 30 filters each menu still ends inside the window.
        function test_long_menus_stay_inside_the_window() {
            const many = [];
            for (let index = 0; index < 30; ++index)
                many.push({
                    "name": "Filtro " + index
                });
            preferenceFlow.savedFilters = many;

            const menu = findChild(inlineControls, "mainFiltersMenu");
            mouseClick(findChild(inlineControls, "mainFiltersButton"));
            tryVerify(() => menu.opened, 1000, "Filtros menu did not open");
            // Measured once the 60 saved filter items are laid out, not when they are created.
            tryVerify(() => menu.count > 60 && menu.contentItem.contentHeight > 600, 2000, "Filtros menu items");
            waitForRendering(menu.contentItem);
            verify(insideWindow(menu), "Filtros menu outside the window");
            menu.close();
            tryCompare(menu, "visible", false);

            const overflowButton = findChild(inlineControls, "savedFilterOverflowButton");
            tryVerify(() => overflowButton.visible, 1000, "no overflow button");
            const overflow = findChild(inlineControls, "savedFilterOverflowMenu");
            mouseClick(overflowButton);
            tryVerify(() => overflow.opened, 1000, "overflow menu did not open");
            tryVerify(() => overflow.count > 60 && overflow.contentItem.contentHeight > 600, 2000, "overflow menu items");
            waitForRendering(overflow.contentItem);
            verify(insideWindow(overflow), "overflow menu outside the window");
            overflow.close();
            tryCompare(overflow, "visible", false);
        }
    }
}
