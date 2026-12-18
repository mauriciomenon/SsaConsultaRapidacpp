// Caps the shared attached ToolTip width to Theme.toolTipMaxWidth so long text wraps between
// words instead of spanning the window (owner 2026-12-18, P192).
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import SsaConsultaRapida

Item {
    id: root
    visible: false
    width: 0
    height: 0

    Binding {
        target: root.ToolTip.toolTip
        property: "width"
        when: root.ToolTip.toolTip !== null
        value: root.ToolTip.toolTip !== null ? Math.min(root.ToolTip.toolTip.implicitWidth, Theme.toolTipMaxWidth) : 0
    }
}
