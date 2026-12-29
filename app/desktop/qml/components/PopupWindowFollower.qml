// Puts an open popup back in its place when the window changes its size: that moves its trigger and
// its bounds. The trigger gets its new place after the signal, so the popup moves after it too.
import QtQuick

QtObject {
    id: root

    // A popup with a function updatePopupPosition().
    required property var popup
    // A Connections calls only its own handlers, so follow() stays outside it.
    readonly property Connections bounds: Connections {
        target: root.popup.parent

        function onWidthChanged() {
            root.follow();
        }

        function onHeightChanged() {
            root.follow();
        }
    }

    function follow() {
        if (root.popup.visible)
            Qt.callLater(root.popup.updatePopupPosition);
    }
}
