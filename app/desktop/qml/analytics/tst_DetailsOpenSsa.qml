// Owner 2026-12-09 ("o botao direito ... em cima do numero da ssa ou outros locais em detalhes da
// ssa"): the right-click menu of a details field opens the SSA of the details in the program or
// in the external browser, as the table menu; without the SAM tabs it has one open item.
import QtQuick
import QtTest
import "../components" as Components

Item {
    id: scene
    width: 400
    height: 300

    Components.DetailsFieldMenu {
        id: withTabs
        ssaNumber: "202500003"
        internalBrowserAvailable: true
    }

    Components.DetailsFieldMenu {
        id: withoutTabs
        ssaNumber: "202500003"
        internalBrowserAvailable: false
    }

    Components.DetailsFieldMenu {
        id: noSsa
        internalBrowserAvailable: true
    }

    SignalSpy {
        id: openSpy
        target: withTabs
        signalName: "openSsaRequested"
    }

    SignalSpy {
        id: externalSpy
        target: withTabs
        signalName: "openSsaExternalRequested"
    }

    SignalSpy {
        id: fallbackSpy
        target: withoutTabs
        signalName: "openSsaExternalRequested"
    }

    TestCase {
        name: "DetailsOpenSsa"
        when: windowShown

        function item(menu, name) {
            for (let index = 0; index < menu.count; ++index) {
                const entry = menu.itemAt(index);
                if (entry && entry.objectName === name)
                    return entry;
            }
            return null;
        }

        function test_both_items_send_the_ssa_of_the_details() {
            const open = item(withTabs, "detailsOpenSsaAction");
            const external = item(withTabs, "detailsOpenSsaExternalAction");
            verify(open !== null && external !== null);
            compare(open.text, "Abrir SSA no programa");
            compare(external.text, "Abrir SSA no navegador externo");
            open.triggered();
            compare(openSpy.count, 1);
            compare(openSpy.signalArguments[0][0], "202500003");
            external.triggered();
            compare(externalSpy.count, 1);
            compare(externalSpy.signalArguments[0][0], "202500003");
            // The copy items stay after the two open items.
            verify(item(withTabs, "detailsCopyValueAction") !== null);
        }

        function test_without_the_sam_tabs_one_item_opens_the_browser() {
            compare(item(withoutTabs, "detailsOpenSsaExternalAction"), null);
            const open = item(withoutTabs, "detailsOpenSsaAction");
            compare(open.text, "Abrir SSA no SAM");
            open.triggered();
            compare(fallbackSpy.count, 1);
            compare(fallbackSpy.signalArguments[0][0], "202500003");
        }

        function test_no_ssa_no_open() {
            verify(!item(noSsa, "detailsOpenSsaAction").enabled);
            verify(!item(noSsa, "detailsOpenSsaExternalAction").enabled);
        }
    }
}
