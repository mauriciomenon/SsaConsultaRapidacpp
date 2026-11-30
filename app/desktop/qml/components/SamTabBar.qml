// Browser-style tabs of the main window while SAM tabs are open (P126): "Consulta" (the search,
// never closes) and one tab per SAM page with its close mark inside. Contract: gui-behavior.md.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

TabBar {
    id: root
    objectName: "samTabBar"
    required property var area
    readonly property int maxTabWidth: 240
    spacing: 2
    implicitHeight: Theme.controlHeight

    // Tab 0 is the search; SAM tab N is tab N + 1. The SAM area owns the choice: the tabs take no
    // keyboard focus, so arrow keys cannot move the bar away from the page shown.
    function syncIndex() {
        root.currentIndex = root.area.currentIndex + 1;
    }

    Component.onCompleted: root.syncIndex()

    Connections {
        target: root.area
        function onCurrentIndexChanged() {
            root.syncIndex();
        }
    }

    // The line under the tabs; the active tab covers it so it joins the page.
    background: Item {
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 1
            color: Theme.border
        }
    }

    component TabFace: Rectangle {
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

    TabButton {
        id: searchTab
        objectName: "samSearchTabButton"
        text: "Consulta"
        focusPolicy: Qt.NoFocus
        width: Math.min(root.maxTabWidth, implicitWidth)
        onClicked: root.area.currentIndex = -1
        background: TabFace {
            active: searchTab.checked
            hot: searchTab.hovered
        }
    }

    Repeater {
        model: root.area.tabModel
        onItemAdded: Qt.callLater(root.syncIndex)
        onItemRemoved: Qt.callLater(root.syncIndex)

        TabButton {
            id: samTab
            required property int index
            required property string title
            objectName: "samTabButton_" + samTab.index
            focusPolicy: Qt.NoFocus
            width: Math.min(root.maxTabWidth, implicitWidth)
            Accessible.name: samTab.title
            onClicked: root.area.currentIndex = samTab.index

            contentItem: RowLayout {
                spacing: Theme.spacingSm

                Label {
                    Layout.fillWidth: true
                    text: samTab.title
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    color: Theme.text
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeBody
                }
                ToolButton {
                    objectName: "closeSamTabButton_" + samTab.index
                    text: String.fromCharCode(0xd7)
                    flat: true
                    focusPolicy: Qt.NoFocus
                    implicitWidth: 20
                    implicitHeight: 20
                    Accessible.name: "Fechar " + samTab.title
                    ToolTip.visible: hovered
                    ToolTip.text: "Fechar aba"
                    onClicked: root.area.closeTab(samTab.index)
                }
            }
            background: TabFace {
                active: samTab.checked
                hot: samTab.hovered
            }
        }
    }
}
