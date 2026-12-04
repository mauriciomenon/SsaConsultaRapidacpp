// Handle of the split views: a bar a shade darker than the window with a lighter line along its
// middle, so it keeps a glossy look close to the background (owner 2026-12-04); the accent colors
// while hovered or dragged.
import QtQuick
import QtQuick.Controls
import SsaConsultaRapida

Rectangle {
    id: root
    // Between panes side by side the bar is upright and its sheen runs from top to bottom.
    readonly property bool upright: height >= width
    readonly property color edgeColor: SplitHandle.pressed ? Theme.accent : SplitHandle.hovered ? Theme.accentSoft : Theme.splitHandle
    readonly property color middleColor: SplitHandle.pressed ? Theme.accentStrong : SplitHandle.hovered ? Theme.accent : Theme.splitHandleSheen

    implicitWidth: 7
    implicitHeight: 7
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
