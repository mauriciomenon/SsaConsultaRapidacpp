// Qt Quick Test of the search tabs (owner 2026-12-03, A13 and A14): browser-style tabs, the live
// search first and without a close, each other tab with its close mark inside, and no long close
// button beside the tabs.
import QtQuick
import QtTest
import "../components" as Components

// The bar sits beside the TestCase, not inside it: a TestCase is invisible and its children get
// no mouse events.
Item {
    id: scene
    width: 520
    height: 80

    // Stand-in for SearchTabsViewModel: it records the close asked for and selects on request.
    QtObject {
        id: searchTabs
        signal closeAsked(int index)
        property var entries: [
            {
                "title": "Pesquisa atual",
                "tooltip": "Dados atuais do banco"
            },
            {
                "title": "Pesquisa 1",
                "tooltip": "Busca: bomba"
            },
            {
                "title": "Pesquisa 2",
                "tooltip": "Busca: motor"
            }
        ]
        property int activeIndex: 0
        function select(index) {
            activeIndex = index;
        }
        function close(index) {
            closeAsked(index);
        }
    }

    Components.FrozenSearchTabBar {
        id: bar
        x: 10
        y: 10
        width: 500
        tabs: searchTabs
    }

    SignalSpy {
        id: closeSpy
        target: searchTabs
        signalName: "closeAsked"
    }

    SignalSpy {
        id: switchingSpy
        target: bar
        signalName: "switching"
    }

    TestCase {
        name: "FrozenTabs"
        when: windowShown

        function init() {
            searchTabs.activeIndex = 0;
            closeSpy.clear();
            switchingSpy.clear();
        }

        function tab(index) {
            return findChild(bar, "frozenTabButton_" + index);
        }

        function closeOf(index) {
            return findChild(bar, "closeFrozenTabButton_" + index);
        }

        function itemsWithText(item, text) {
            let found = item.text === text ? [item] : [];
            for (const child of item.children)
                found = found.concat(itemsWithText(child, text));
            return found;
        }

        function test_live_tab_has_no_close() {
            tryVerify(() => tab(0) !== null);
            compare(tab(0).text, "Pesquisa atual");
            const close = closeOf(0);
            verify(close === null || !close.visible);
        }

        function test_frozen_tab_close_sits_inside_its_own_tab() {
            tryVerify(() => tab(1) !== null && closeOf(1) !== null);
            const frozen = tab(1);
            const close = closeOf(1);
            verify(close.visible);
            compare(close.hint, "Fechar aba");
            const corner = close.mapToItem(frozen, 0, 0);
            verify(corner.x >= 0, "close starts inside the tab");
            verify(corner.y >= 0, "close starts inside the tab");
            verify(corner.x + close.width <= frozen.width, "close ends inside the tab");
            verify(corner.y + close.height <= frozen.height, "close ends inside the tab");
        }

        function test_close_click_asks_to_close_that_tab() {
            tryVerify(() => closeOf(2) !== null && closeOf(2).visible);
            mouseClick(closeOf(2));
            compare(closeSpy.count, 1);
            compare(closeSpy.signalArguments[0][0], 2);
            compare(switchingSpy.count, 1);
            compare(searchTabs.activeIndex, 0);
        }

        function test_click_on_the_tab_body_selects_it() {
            tryVerify(() => tab(1) !== null);
            const frozen = tab(1);
            mouseClick(frozen, frozen.leftPadding + 2, frozen.height / 2);
            compare(searchTabs.activeIndex, 1);
            compare(switchingSpy.count, 1);
            compare(closeSpy.count, 0);
            tryVerify(() => frozen.checked && !tab(0).checked);
        }

        function test_click_on_the_tab_in_front_changes_nothing() {
            tryVerify(() => tab(0) !== null);
            mouseClick(tab(0), tab(0).leftPadding + 2, tab(0).height / 2);
            compare(switchingSpy.count, 0);
            compare(searchTabs.activeIndex, 0);
        }

        function test_chosen_tab_follows_the_view_model() {
            tryVerify(() => tab(2) !== null);
            searchTabs.activeIndex = 2;
            tryVerify(() => tab(2).checked && !tab(0).checked && !tab(1).checked);
            searchTabs.activeIndex = 0;
            tryVerify(() => tab(0).checked && !tab(2).checked);
        }

        function test_no_long_close_button_beside_the_tabs() {
            searchTabs.activeIndex = 1;
            tryVerify(() => tab(1) !== null && tab(1).checked);
            compare(findChild(bar, "unfreezeSearchButton"), null);
            compare(itemsWithText(bar, "Fechar aba (voltar a pesquisa atual)").length, 0);
        }
    }
}
