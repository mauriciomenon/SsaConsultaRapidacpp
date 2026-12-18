// Confirmation dialog for slow maintenance and full reimport workflows (owner 2026-12-17, items a,
// e). Width (500 px) follows forceShutdownDialog (Claude choice, not asked to the owner).
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

Dialog {
    id: confirmDialog
    required property string titleText
    required property string messageText
    required property string acceptText
    property string acceptObjectName: ""
    property string cancelObjectName: ""
    readonly property int preferredWidth: 500

    parent: Overlay.overlay
    anchors.centerIn: Overlay.overlay
    modal: true
    focus: true
    width: Overlay.overlay !== null ? Math.min(confirmDialog.preferredWidth, Overlay.overlay.width - Theme.popupMargin * 2) : confirmDialog.preferredWidth
    padding: Theme.cardPadding

    // Closing the host window answers "Cancelar" so no confirmation lingers on the next opening.
    Connections {
        target: confirmDialog.parent ? confirmDialog.parent.Window.window : null
        function onVisibleChanged() {
            if (confirmDialog.opened)
                confirmDialog.reject();
        }
    }

    background: Rectangle {
        color: Theme.panelRaised
        border.color: Theme.border
        border.width: Theme.borderWidth
        radius: Theme.radius
    }

    contentItem: ColumnLayout {
        spacing: Theme.cardGap

        Label {
            Layout.fillWidth: true
            text: confirmDialog.titleText
            textFormat: Text.PlainText
            color: Theme.text
            font.family: Theme.fontFamily
            font.bold: true
            font.pixelSize: Theme.fontSizeTitle
            wrapMode: Text.WordWrap
        }

        Label {
            Layout.fillWidth: true
            text: confirmDialog.messageText
            textFormat: Text.PlainText
            color: Theme.text
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeBody
            wrapMode: Text.WordWrap
        }

        RowLayout {
            id: confirmButtons
            readonly property int buttonWidth: Math.ceil(Math.max(cancelButton.implicitWidth, acceptButton.implicitWidth))

            Layout.alignment: Qt.AlignRight
            spacing: Theme.gap

            ActionButton {
                id: cancelButton
                objectName: confirmDialog.cancelObjectName
                Layout.preferredWidth: confirmButtons.buttonWidth
                Layout.minimumWidth: confirmButtons.buttonWidth
                text: "Cancelar"
                secondary: true
                onClicked: confirmDialog.reject()
            }

            ActionButton {
                id: acceptButton
                objectName: confirmDialog.acceptObjectName
                Layout.preferredWidth: confirmButtons.buttonWidth
                Layout.minimumWidth: confirmButtons.buttonWidth
                text: confirmDialog.acceptText
                onClicked: confirmDialog.accept()
            }
        }
    }
}
