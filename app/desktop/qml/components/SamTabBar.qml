// Browser-style tabs of the main window while SAM tabs are open (P126): "Consulta" (the search,
// never closes), one tab per SAM page with its close mark inside, and a globe that opens one more.
// Contract: gui-behavior.md.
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
    spacing: Theme.tabSpacing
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

    TabButton {
        id: searchTab
        objectName: "samSearchTabButton"
        text: "Consulta"
        focusPolicy: Qt.NoFocus
        width: Math.min(root.maxTabWidth, implicitWidth)
        onClicked: root.area.currentIndex = -1

        // The title in the color and the font of the theme, as on every other tab: left to the
        // style, it took the button text color of the system (black on a dark tab).
        contentItem: Label {
            text: searchTab.text
            textFormat: Text.PlainText
            color: Theme.text
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeBody
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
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
                IconButton {
                    objectName: "closeSamTabButton_" + samTab.index
                    symbol: "close"
                    hint: "Fechar aba" // as on the search tabs
                    small: true
                    danger: true
                    focusPolicy: Qt.NoFocus
                    Accessible.name: "Fechar " + samTab.title
                    onClicked: root.area.closeTab(samTab.index)
                }
            }
            background: TabFace {
                active: samTab.checked
                hot: samTab.hovered
            }
        }
    }

    // Owner 2026-12-07 (P153): the SAM home in a new tab, after the last tab. A globe, because a
    // "+" reads as the new search tab. A TabBar lays out only TabButtons, so the globe sits in one
    // that is never checked (the SAM area owns the current tab) and keeps its own width.
    TabButton {
        objectName: "newSamTabSlot"
        checkable: false
        focusPolicy: Qt.NoFocus
        width: implicitWidth
        padding: 0
        leftPadding: Theme.spacingSm
        background: Item {}

        contentItem: Item {
            implicitWidth: newSamTabButton.implicitWidth
            implicitHeight: newSamTabButton.implicitHeight

            IconButton {
                id: newSamTabButton
                objectName: "newSamTabButton"
                anchors.centerIn: parent
                symbol: "globe"
                small: true
                hint: "Nova aba do SAM"
                focusPolicy: Qt.NoFocus
                onClicked: root.area.openTab(root.area.viewModel.homeUrl, null)
            }
        }
    }
}
