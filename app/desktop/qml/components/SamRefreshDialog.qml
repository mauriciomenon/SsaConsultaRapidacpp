// SAM refresh window: the refresh settings and the buttons to refresh now or close.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import SsaConsultaRapida

Window {
    id: root

    required property var workflowViewModel
    readonly property int availableWidth: Screen.desktopAvailableWidth > 0 ? Screen.desktopAvailableWidth : 900
    readonly property int availableHeight: Screen.desktopAvailableHeight > 0 ? Screen.desktopAvailableHeight : 700
    // Footer commands share the widest implicitWidth of the group (no loose pixel widths).
    readonly property int footerButtonWidth: Math.ceil(Math.max(refreshNowButton.implicitWidth, closeButton.implicitWidth))

    title: "Atualização SAM"
    modality: Qt.ApplicationModal
    flags: Qt.Dialog | Qt.WindowTitleHint | Qt.WindowCloseButtonHint
    color: Theme.window
    minimumWidth: Math.min(620, availableWidth)
    minimumHeight: Math.min(560, availableHeight)
    width: Math.min(760, availableWidth)
    height: Math.min(640, availableHeight)

    // Owner 2026-12-09 (rule 87): Esc leaves any box without choosing anything.
    Shortcut {
        sequence: "Esc"
        onActivated: root.close()
    }

    Rectangle {
        anchors.fill: parent
        anchors.margins: Theme.dialogFrameMargin
        color: Theme.panel
        border.color: Theme.border
        border.width: 1
        radius: Theme.radius

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: Theme.spacingLg
            spacing: Theme.gap

            // P145 (5): scroll the settings when the dialog is short so the footer buttons
            // ("Atualizar agora" and "Fechar") never overlap the options (as PreferencesSamTab.qml).
            Flickable {
                id: settingsScroll
                objectName: "samRefreshDialogScroll"
                Layout.fillWidth: true
                Layout.fillHeight: true
                contentWidth: width
                contentHeight: refreshSettings.implicitHeight
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {
                    id: settingsScrollBar
                }

                SamRefreshSettings {
                    id: refreshSettings
                    objectName: "samRefreshDialogSettings"
                    width: settingsScroll.width - (settingsScrollBar.visible ? settingsScrollBar.width : 0)
                    workflowViewModel: root.workflowViewModel
                }
            }

            RowLayout {
                objectName: "samRefreshDialogFooter"
                Layout.fillWidth: true
                spacing: Theme.gap

                Item {
                    Layout.fillWidth: true
                }
                ActionButton {
                    id: refreshNowButton
                    objectName: "samRefreshDialogNowButton"
                    text: "Atualizar agora"
                    enabled: root.workflowViewModel.samRefreshEnabled && !root.workflowViewModel.running
                    Layout.preferredWidth: root.footerButtonWidth
                    onClicked: root.workflowViewModel.refreshSamNow()
                }
                ActionButton {
                    id: closeButton
                    objectName: "samRefreshDialogCloseButton"
                    text: "Fechar"
                    Layout.preferredWidth: root.footerButtonWidth
                    onClicked: root.close()
                }
            }
        }
    }
}
