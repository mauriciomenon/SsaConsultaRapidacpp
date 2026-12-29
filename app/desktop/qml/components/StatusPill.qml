// Status bar: busy indicator, selectable status or error message, date and time, and the cancel
// button of the running activity.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

Rectangle {
    id: root
    required property var status
    property var weekModel: null
    property var activityController: null

    // Owner 2026-12-07 (general rule): a quick load (a page turn) does not flash the busy
    // indicator and its message; they show only when the work takes more than about 1 s.
    readonly property bool slowLoading: root.status.loading && slowTimer.elapsed
    // The last message of a finished state, shown while a quick load runs.
    property string settledMessage: ""
    readonly property int barHeight: 32
    readonly property int busyIndicatorSize: 20

    // A load already running at creation waits its 1 s too.
    Component.onCompleted: settledMessage = root.status.loading ? "" : root.status.message
    // Another search tab in front: its own message, never the one of the tab before; a load it
    // runs counts its 1 s from now, as a new one, and shows no message before that.
    onStatusChanged: {
        slowTimer.elapsed = false;
        if (root.status.loading)
            slowTimer.restart();
        settledMessage = root.status.loading ? "" : root.status.message;
    }
    Layout.preferredHeight: root.barHeight
    color: Theme.panel
    border.color: root.status.error.length > 0 ? Theme.danger : Theme.border
    border.width: root.status.error.length > 0 ? 2 : 1
    radius: Theme.radius

    SlowLoadingTimer {
        id: slowTimer

        running: root.status.loading
    }
    Connections {
        function onChanged() {
            if (!root.status.loading) {
                slowTimer.elapsed = false;
                root.settledMessage = root.status.message;
            }
        }

        target: root.status
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: Theme.gap
        anchors.rightMargin: Theme.gap
        anchors.topMargin: Theme.spacingSm
        anchors.bottomMargin: Theme.spacingSm
        spacing: Theme.gap

        BusyIndicator {
            running: root.slowLoading
            visible: root.slowLoading
            implicitWidth: root.busyIndicatorSize
            implicitHeight: root.busyIndicatorSize
        }
        TextInput {
            id: messageText
            objectName: "statusMessageText"
            Layout.fillWidth: true
            text: root.status.error.length > 0 ? root.status.error : root.status.loading && !root.slowLoading ? root.settledMessage : root.status.message
            color: root.status.error.length > 0 ? Theme.danger : Theme.text
            font.pixelSize: Theme.fontSizeBody
            font.bold: false
            readOnly: true
            selectByMouse: true
            clip: true
            // A message wider than the bar shows its start, and whole under the mouse (rule 31).
            onTextChanged: cursorPosition = 0
            ToolTip.visible: messageHover.hovered && messageText.contentWidth > messageText.width
            ToolTip.text: messageText.text
            ToolTip.delay: Theme.toolTipDelayMs

            HoverHandler {
                id: messageHover
            }
        }

        Label {
            visible: root.weekModel !== null
            text: root.weekModel !== null ? root.weekModel.dateTimeLabel : ""
            color: Theme.mutedText
            font.pixelSize: Theme.fontSizeMicro
        }

        ActionButton {
            objectName: "statusCancelButton"
            // The height of the row: a taller button moved the message and the clock (P200).
            Layout.preferredHeight: root.barHeight - 2 * Theme.spacingSm
            visible: root.activityController !== null && (root.activityController.canCancelActivity || root.activityController.cancelingActivity)
            enabled: root.activityController !== null && root.activityController.canCancelActivity
            text: root.activityController !== null && root.activityController.cancelingActivity ? "Cancelando..." : "Cancelar"
            secondary: true
            onClicked: root.activityController.requestCancelAll()
        }
    }
}
