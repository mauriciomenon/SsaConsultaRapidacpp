// Browser-style tabs with fixed titles and no close mark, the face of the search and SAM tabs.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import SsaConsultaRapida

TabBar {
    id: root
    required property var titles
    // objectName of the tab at the same index; a missing entry leaves the tab without one.
    property var tabObjectNames: []
    spacing: Theme.tabSpacing
    implicitHeight: Theme.tabHeight

    // The line under the tabs, as in SamTabBar.
    background: Item {
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 1
            color: Theme.border
        }
    }

    Repeater {
        model: root.titles

        TabButton {
            id: tab
            required property int index
            required property var modelData
            objectName: tab.index < root.tabObjectNames.length ? root.tabObjectNames[tab.index] : ""
            text: tab.modelData
            width: implicitWidth
            implicitHeight: Theme.tabHeight
            focusPolicy: Qt.NoFocus
            leftPadding: Theme.cardPadding
            rightPadding: Theme.cardPadding

            contentItem: Label {
                text: tab.text
                textFormat: Text.PlainText
                color: Theme.text
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeBody
                verticalAlignment: Text.AlignVCenter
            }
            background: TabFace {
                active: tab.checked
                hot: tab.hovered
            }
        }
    }
}
