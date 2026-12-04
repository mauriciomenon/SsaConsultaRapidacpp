// Face of a browser-style tab: the search, SAM, search tabs and details tabs share it. Moved out
// of SamTabBar (2026-12-04): "SamTabBar.TabFace" from another file drew no face at all.
import QtQuick
import SsaConsultaRapida

Rectangle {
    required property bool active
    required property bool hot
    color: active ? Theme.window : hot ? Theme.panel : Theme.panelRaised
    border.color: Theme.border
    radius: Theme.radius

    Rectangle {
        visible: parent.active
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: 1
        anchors.rightMargin: 1
        height: Theme.radius + 1
        color: Theme.window
    }
    // The active tab is marked on top, as browsers do; the colors alone are too close in the
    // dark themes.
    Rectangle {
        visible: parent.active
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: 2
        radius: 1
        color: Theme.accent
    }
}
