// Framed container with padding, base of the filter cards.
pragma ComponentBehavior: Bound

import QtQuick
import SsaConsultaRapida

Rectangle {
    id: root
    default property alias content: contentHost.data
    property int padding: 8
    property real contentHeight: Math.max(0, height - 2 * padding)
    // Width of the label in front of the line: the grid gives every card the same one so the
    // controls line up; -1, the layout default, lets a card on its own take its label's width.
    property real labelWidth: -1

    color: Theme.panelRaised
    border.color: Theme.border
    radius: Theme.radius

    Item {
        id: contentHost
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: root.padding
        height: root.contentHeight
    }
}
