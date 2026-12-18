// Qt Quick Test of AppScrollBar: wider grab area and handle growth while pressed.
import QtQuick
import QtQuick.Controls
import QtTest
import SsaConsultaRapida
import "../components" as Components

Item {
    id: scene
    width: 320
    height: 240

    readonly property int viewWidth: 240
    readonly property int viewHeight: 180
    readonly property int contentScale: 4
    readonly property int fusionDefaultGrabSize: 10
    readonly property int paddingProbeOffset: 1
    readonly property int neutralProbePos: 10

    Flickable {
        id: flick
        width: scene.viewWidth
        height: scene.viewHeight
        contentWidth: scene.viewWidth * scene.contentScale
        contentHeight: scene.viewHeight * scene.contentScale
        clip: true
        ScrollBar.horizontal: Components.AppScrollBar {}
        ScrollBar.vertical: Components.AppScrollBar {}
    }

    TestCase {
        name: "AppScrollBar"
        when: windowShown

        function expectedGrabSize() {
            return Theme.scrollBarHandleThickness + 2 * Theme.scrollBarGrabPadding;
        }

        function test_grab_area_is_wider_than_fusion_default() {
            const hbar = flick.ScrollBar.horizontal;
            const vbar = flick.ScrollBar.vertical;
            verify(hbar !== null && vbar !== null);
            tryVerify(() => hbar.size > 0 && hbar.size < 1 && vbar.size > 0 && vbar.size < 1);

            const grabSize = expectedGrabSize();
            verify(grabSize > scene.fusionDefaultGrabSize);
            compare(hbar.height, grabSize);
            compare(vbar.width, grabSize);
        }

        function test_horizontal_handle_grows_while_pressed_and_accepts_grab_padding() {
            const hbar = flick.ScrollBar.horizontal;
            verify(hbar !== null && hbar.contentItem !== null);
            tryVerify(() => hbar.size > 0 && hbar.size < 1 && hbar.contentItem.width > 0);

            // A pointer left over the bar by an earlier test keeps it hovered (full run of 2026-12-17).
            mouseMove(flick, scene.neutralProbePos, scene.neutralProbePos);
            tryCompare(hbar.contentItem, "height", Theme.scrollBarHandleThickness);
            const pressX = Math.round(hbar.contentItem.x + hbar.contentItem.width / 2);
            verify(scene.paddingProbeOffset < hbar.topPadding);
            mousePress(hbar, pressX, scene.paddingProbeOffset);
            try {
                tryCompare(hbar, "pressed", true);
                tryCompare(hbar.contentItem, "height", Theme.scrollBarHandleActiveThickness);
                verify(hbar.contentItem.height > Theme.scrollBarHandleThickness);
                compare(hbar.height, expectedGrabSize());
            } finally {
                mouseRelease(hbar, pressX, scene.paddingProbeOffset);
                mouseMove(flick, scene.neutralProbePos, scene.neutralProbePos);
            }
            // Offscreen QuickTest gives no hover leave after the release, so the bar stays hovered:
            // only the end of the press is checked here (run of 2026-12-17).
            tryCompare(hbar, "pressed", false);
        }

        function test_vertical_handle_grows_while_pressed_and_accepts_grab_padding() {
            const vbar = flick.ScrollBar.vertical;
            verify(vbar !== null && vbar.contentItem !== null);
            tryVerify(() => vbar.size > 0 && vbar.size < 1 && vbar.contentItem.height > 0);

            mouseMove(flick, scene.neutralProbePos, scene.neutralProbePos);
            tryCompare(vbar.contentItem, "width", Theme.scrollBarHandleThickness);
            const pressY = Math.round(vbar.contentItem.y + vbar.contentItem.height / 2);
            verify(scene.paddingProbeOffset < vbar.leftPadding);
            mousePress(vbar, scene.paddingProbeOffset, pressY);
            try {
                tryCompare(vbar, "pressed", true);
                tryCompare(vbar.contentItem, "width", Theme.scrollBarHandleActiveThickness);
                verify(vbar.contentItem.width > Theme.scrollBarHandleThickness);
                compare(vbar.width, expectedGrabSize());
            } finally {
                mouseRelease(vbar, scene.paddingProbeOffset, pressY);
                mouseMove(flick, scene.neutralProbePos, scene.neutralProbePos);
            }
            tryCompare(vbar, "pressed", false);
        }
    }
}
