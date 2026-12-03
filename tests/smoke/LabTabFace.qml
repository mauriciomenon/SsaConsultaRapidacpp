// Face of a browser-style tab in the gallery pages, as SamTabBar draws it: the chosen tab joins
// the page under it.
import QtQuick
import SsaConsultaRapida

Rectangle {
    id: face

    required property bool active
    required property bool hot

    color: active ? Theme.window : hot ? Theme.panel : Theme.panelRaised
    border.color: Theme.border
    radius: Theme.radius

    Rectangle {
        visible: face.active
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: 1
        anchors.rightMargin: 1
        height: Theme.radius + 1
        color: Theme.window
    }
    Rectangle {
        visible: face.active
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: 2
        radius: 1
        color: Theme.accent
    }
}
