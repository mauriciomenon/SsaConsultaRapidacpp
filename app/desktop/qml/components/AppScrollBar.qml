// Discreet Fusion-like scroll bar with a wider transparent grab area and a handle that thickens
// while hovered or pressed (owner 2026-12-17, P187 "ambos").
import QtQuick
import QtQuick.Controls
import SsaConsultaRapida

ScrollBar {
    id: root

    readonly property int endPadding: 2
    readonly property int nonInteractiveThickness: 2
    readonly property real activeOpacity: 0.75
    readonly property int fadePauseMs: 450
    readonly property int fadeDurationMs: 200
    readonly property int grabThickness: Theme.scrollBarHandleThickness + 2 * Theme.scrollBarGrabPadding
    readonly property int handleThickness: !root.interactive ? root.nonInteractiveThickness : (root.hovered || root.pressed ? Theme.scrollBarHandleActiveThickness : Theme.scrollBarHandleThickness)
    readonly property real crossAxisPadding: Math.max(0, (root.grabThickness - root.handleThickness) / 2)

    implicitWidth: root.orientation === Qt.Vertical ? root.grabThickness : Math.max(root.implicitBackgroundWidth + root.leftInset + root.rightInset, root.implicitContentWidth + root.leftPadding + root.rightPadding)
    implicitHeight: root.orientation === Qt.Horizontal ? root.grabThickness : Math.max(root.implicitBackgroundHeight + root.topInset + root.bottomInset, root.implicitContentHeight + root.topPadding + root.bottomPadding)

    hoverEnabled: true
    leftPadding: root.orientation === Qt.Vertical ? root.crossAxisPadding : root.endPadding
    rightPadding: root.orientation === Qt.Vertical ? root.crossAxisPadding : root.endPadding
    topPadding: root.orientation === Qt.Horizontal ? root.crossAxisPadding : root.endPadding
    bottomPadding: root.orientation === Qt.Horizontal ? root.crossAxisPadding : root.endPadding
    visible: root.policy !== ScrollBar.AlwaysOff
    minimumSize: root.orientation === Qt.Horizontal ? (root.width > 0 ? root.height / root.width : 0) : (root.height > 0 ? root.width / root.height : 0)

    contentItem: Rectangle {
        id: handle

        implicitWidth: root.handleThickness
        implicitHeight: root.handleThickness
        radius: Math.min(handle.width, handle.height) / 2
        opacity: 0.0
        color: root.pressed ? root.palette.dark : root.palette.mid

        states: State {
            name: "active"
            when: root.policy === ScrollBar.AlwaysOn || ((root.active || root.hovered || root.pressed) && root.size < 1.0)
            PropertyChanges {
                handle.opacity: root.activeOpacity
            }
        }

        transitions: Transition {
            from: "active"
            SequentialAnimation {
                PauseAnimation {
                    duration: root.fadePauseMs
                }
                NumberAnimation {
                    target: handle
                    duration: root.fadeDurationMs
                    property: "opacity"
                    to: 0.0
                }
            }
        }
    }
}
