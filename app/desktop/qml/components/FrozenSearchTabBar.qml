// Tab bar of the searches: the current search and the frozen ones, which the user selects and
// closes. Contract: docs/contracts/frozen-search.md.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

RowLayout {
    id: root
    objectName: "frozenSearchTabBar"
    required property var tabs
    signal switching
    spacing: Theme.gap

    ScrollView {
        Layout.fillWidth: true
        Layout.preferredHeight: Theme.controlHeight
        contentHeight: availableHeight
        clip: true
        ScrollBar.vertical.policy: ScrollBar.AlwaysOff
        Row {
            spacing: Theme.gap
            Repeater {
                model: root.tabs.entries
                Row {
                    id: tabEntry
                    required property int index
                    required property var modelData
                    FilterTabButton {
                        objectName: "frozenTabButton_" + tabEntry.index
                        text: tabEntry.modelData.title
                        // Selection follows the view model; a click must not toggle it locally.
                        checkable: false
                        checked: root.tabs.activeIndex === tabEntry.index
                        implicitHeight: Theme.controlHeight
                        leftPadding: 12
                        rightPadding: 12
                        ToolTip.visible: hovered
                        ToolTip.text: tabEntry.modelData.tooltip
                        onClicked: {
                            root.switching();
                            root.tabs.select(tabEntry.index);
                        }
                    }
                    ActionButton {
                        objectName: "closeFrozenTabButton_" + tabEntry.index
                        visible: tabEntry.index > 0
                        text: "X"
                        implicitWidth: Theme.controlHeight
                        Accessible.name: "Fechar " + tabEntry.modelData.title
                        onClicked: {
                            root.switching();
                            root.tabs.close(tabEntry.index);
                        }
                    }
                }
            }
        }
    }
    ActionButton {
        objectName: "unfreezeSearchButton"
        visible: root.tabs.frozenActive
        text: "Fechar aba (voltar a pesquisa atual)"
        onClicked: {
            root.switching();
            root.tabs.close(root.tabs.activeIndex);
        }
    }
}
