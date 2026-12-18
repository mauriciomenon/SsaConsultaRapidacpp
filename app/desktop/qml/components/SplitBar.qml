// Handle of the split views: a bar a shade darker than the window with a lighter line along its
// middle, so it keeps a glossy look close to the background (owner 2026-12-04); the accent colors
// while hovered or dragged.
// Owner 2026-12-17: hovered or dragged, the discreet tone of the scroll bar handle (palette.mid
// at 0.75), not the accent colors.
import QtQuick
import QtQuick.Controls
import SsaConsultaRapida

Rectangle {
    id: root
    // Between panes side by side the bar is upright and its sheen runs from top to bottom.
    readonly property bool upright: height >= width
    readonly property real hoverOpacity: 0.75
    readonly property bool hoveredOrPressed: SplitHandle.pressed || SplitHandle.hovered
    readonly property color hoverColor: Qt.alpha(root.palette.mid, root.hoverOpacity)
    readonly property color edgeColor: root.hoveredOrPressed ? root.hoverColor : Theme.splitHandle
    readonly property color middleColor: root.hoveredOrPressed ? root.hoverColor : Theme.splitHandleSheen

    implicitWidth: Theme.splitHandleThickness
    implicitHeight: Theme.splitHandleThickness
    gradient: Gradient {
        orientation: root.upright ? Gradient.Horizontal : Gradient.Vertical

        GradientStop {
            position: 0
            color: root.edgeColor
        }
        GradientStop {
            position: 0.5
            color: root.middleColor
        }
        GradientStop {
            position: 1
            color: root.edgeColor
        }
    }
}
