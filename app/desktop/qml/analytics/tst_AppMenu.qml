// Qt Quick Test of AppMenu (owner 2026-12-17, item g): the menu widens to fit items wider than
// the Fusion 200 px default without truncating them, and caps at half the window width with
// elision when an item exceeds that limit.
import QtQuick
import QtQuick.Controls
import QtTest
import SsaConsultaRapida
import "../components" as Components

Item {
    id: scene

    readonly property int windowWidth: 1000
    readonly property int windowHeight: 400
    readonly property int fusionDefaultMenuWidth: 200
    readonly property int overflowTextLength: 500
    readonly property real halfWindowShare: 0.5
    readonly property int waitTimeoutMs: 2000

    width: scene.windowWidth
    height: scene.windowHeight

    Components.AppMenu {
        id: wideMenu

        MenuItem {
            id: wideItem
            text: "Atualizar agora (desligado em Preferências > SAM)"
        }
    }

    Components.AppMenu {
        id: overflowMenu

        MenuItem {
            id: overflowItem
            text: "W".repeat(scene.overflowTextLength)
        }
    }

    TestCase {
        name: "AppMenu"
        when: windowShown

        function findTextItem(item) {
            if (item === null || item === undefined)
                return null;
            if (typeof item.truncated === "boolean")
                return item;
            const list = item.children;
            for (let index = 0; index < list.length; ++index) {
                const found = findTextItem(list[index]);
                if (found !== null)
                    return found;
            }
            return null;
        }

        function cleanup() {
            wideMenu.close();
            overflowMenu.close();
        }

        function test_wide_item_widens_menu_without_truncation() {
            wideMenu.open();
            tryVerify(() => wideMenu.opened && wideItem.visible && wideItem.width > 0, scene.waitTimeoutMs, "wide menu opened");
            verify(waitForPolish(scene.Window.window));

            verify(wideItem.implicitWidth > scene.fusionDefaultMenuWidth, "item implicitWidth " + wideItem.implicitWidth + " should exceed " + scene.fusionDefaultMenuWidth);
            const expectedWidth = Math.ceil(wideItem.implicitWidth + wideMenu.leftPadding + wideMenu.rightPadding);
            verify(wideMenu.width >= expectedWidth, "menu width " + wideMenu.width + " < expected " + expectedWidth);
            compare(wideMenu.width, Math.max(wideMenu.minBackgroundWidth, expectedWidth));

            const textItem = findTextItem(wideItem.contentItem);
            verify(textItem !== null, "text item inside MenuItem.contentItem");
            compare(textItem.truncated, false);
        }

        function test_overflow_item_caps_at_half_window_and_elides() {
            overflowMenu.open();
            tryVerify(() => overflowMenu.opened && overflowItem.visible && overflowItem.width > 0, scene.waitTimeoutMs, "overflow menu opened");
            verify(waitForPolish(scene.Window.window));

            const expectedMax = Math.floor(scene.Window.window.width * scene.halfWindowShare);
            compare(overflowMenu.width, expectedMax);

            const textItem = findTextItem(overflowItem.contentItem);
            verify(textItem !== null, "text item inside overflow MenuItem.contentItem");
            verify(textItem.elide !== Text.ElideNone, "overflow text must elide");
            compare(textItem.truncated, true);
        }
    }
}
