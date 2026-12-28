// Browser-style tabs of the searches: the current search, which never closes, and the frozen
// ones, each with its close mark inside. Contract: docs/contracts/frozen-search.md.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

TabBar {
    id: root
    objectName: "frozenSearchTabBar"
    required property var tabs
    signal switching
    spacing: Theme.tabSpacing
    implicitHeight: Theme.tabHeight
    // The view model owns the choice: a click asks it through select().
    currentIndex: root.tabs.activeIndex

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
        model: root.tabs.entries

        TabButton {
            id: searchTab
            required property int index
            required property var modelData
            objectName: "frozenTabButton_" + searchTab.index
            text: searchTab.modelData.title
            width: implicitWidth
            implicitHeight: Theme.tabHeight
            focusPolicy: Qt.NoFocus
            leftPadding: Theme.cardPadding
            rightPadding: searchTab.index > 0 ? Theme.spacingSm : Theme.cardPadding
            ToolTip.visible: searchTab.hovered && !closeButton.hovered
            ToolTip.text: searchTab.modelData.tooltip
            ToolTip.delay: Theme.toolTipDelayMs
            onClicked: {
                // The tab already in front changes nothing: the columns window stays open.
                if (searchTab.index === root.tabs.activeIndex)
                    return;
                root.switching();
                root.tabs.select(searchTab.index);
            }

            contentItem: RowLayout {
                spacing: Theme.spacingSm

                Label {
                    text: searchTab.text
                    textFormat: Text.PlainText
                    color: Theme.text
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeBody
                }
                IconButton {
                    id: closeButton
                    objectName: "closeFrozenTabButton_" + searchTab.index
                    visible: searchTab.index > 0
                    symbol: "close"
                    hint: "Fechar aba" // as on the SAM tabs
                    small: true
                    danger: true
                    focusPolicy: Qt.NoFocus
                    Accessible.name: "Fechar " + searchTab.text
                    onClicked: {
                        root.switching();
                        root.tabs.close(searchTab.index);
                    }
                }
            }
            background: TabFace {
                active: searchTab.checked
                hot: searchTab.hovered
            }
        }
    }
}
