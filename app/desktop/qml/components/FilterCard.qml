// Framed container with padding, base of the filter cards.
pragma ComponentBehavior: Bound

import QtQuick
import SsaConsultaRapida

Rectangle {
    id: root
    default property alias content: contentHost.data
    property int padding: 8
    property real contentHeight: Math.max(0, height - 2 * padding)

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
