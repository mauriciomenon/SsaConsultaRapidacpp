// Menu that widens to fit its longest item, up to half the window width (owner 2026-12-17, item g).
// Items past the window limit elide instead of widening the menu off screen.
import QtQuick
import QtQuick.Controls

Menu {
    id: root

    // Owner 2026-12-17 (item g): hard upper limit, half the window width.
    readonly property real maxWindowWidthShare: 0.5
    readonly property real minBackgroundWidth: root.implicitBackgroundWidth + root.leftInset + root.rightInset
    readonly property real itemsWidth: {
        let widest = 0;
        for (let index = 0; index < root.count; ++index) {
            const item = root.itemAt(index);
            if (item !== null)
                widest = Math.max(widest, item.implicitWidth);
        }
        return Math.ceil(widest + root.leftPadding + root.rightPadding);
    }
    readonly property real desiredWidth: Math.max(root.minBackgroundWidth, root.itemsWidth)
    readonly property real hostWindowWidth: Overlay.overlay !== null && Overlay.overlay.width > 0 ? Overlay.overlay.width : 0
    readonly property real maxWidth: root.hostWindowWidth > 0 ? Math.floor(root.hostWindowWidth * root.maxWindowWidthShare) : root.desiredWidth

    implicitWidth: Math.min(root.desiredWidth, root.maxWidth)
}
