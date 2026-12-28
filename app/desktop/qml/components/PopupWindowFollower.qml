// Puts an open popup back in its place when the window changes its size: that moves its trigger and
// its bounds. The trigger gets its new place after the signal, so the popup moves after it too.
import QtQuick

Connections {
    id: root

    // A popup with a function updatePopupPosition().
    required property var popup

    target: root.popup.parent

    function follow() {
        if (root.popup.visible)
            Qt.callLater(root.popup.updatePopupPosition);
    }

    function onWidthChanged() {
        root.follow();
    }

    function onHeightChanged() {
        root.follow();
    }
}
