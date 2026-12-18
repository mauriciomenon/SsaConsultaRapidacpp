// Qt Quick Test of SplitBar: resting colors, discreet hover tone and unchanged width
// (owner 2026-12-17).
import QtQuick
import QtQuick.Controls
import QtTest
import SsaConsultaRapida

Item {
    id: scene
    width: 320
    height: 200

    Component {
        id: splitViewComponent

        SplitView {
            width: 300
            height: 160
            orientation: Qt.Horizontal
            handle: SplitBar {
                objectName: "splitBarHandle"
            }

            Rectangle {
                SplitView.preferredWidth: 140
                SplitView.fillHeight: true
                color: Theme.panel
            }
            Rectangle {
                SplitView.fillWidth: true
                SplitView.fillHeight: true
                color: Theme.surface
            }
        }
    }

    TestCase {
        id: testCase
        name: "SplitBar"
        when: windowShown

        function test_handle_resting_and_hovered_colors_and_width() {
            const expectedHandleWidth = 7;
            const expectedHoverOpacity = 0.75;
            const splitView = createTemporaryObject(splitViewComponent, scene);
            verify(splitView !== null);
            waitForRendering(splitView);

            const handle = findChild(splitView, "splitBarHandle");
            verify(handle !== null);

            compare(handle.edgeColor, Theme.splitHandle);
            compare(handle.middleColor, Theme.splitHandleSheen);
            compare(handle.width, expectedHandleWidth);

            // Pressed (dragging) takes the same tone as hovered; offscreen mouseMove never made
            // SplitHandle.hovered true (run of 2026-12-17), a press does.
            mousePress(handle, handle.width / 2, handle.height / 2);
            const expectedHoverColor = Qt.alpha(handle.palette.mid, expectedHoverOpacity);
            tryCompare(handle, "edgeColor", expectedHoverColor);
            tryCompare(handle, "middleColor", expectedHoverColor);
            compare(handle.width, expectedHandleWidth);
            mouseRelease(handle, handle.width / 2, handle.height / 2);
            tryCompare(handle, "edgeColor", Theme.splitHandle);
        }
    }
}
