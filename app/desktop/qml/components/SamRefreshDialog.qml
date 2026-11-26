// SAM refresh window: the refresh settings and the buttons to refresh now or close.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Window
import SsaConsultaRapida

Window {
    id: root

    required property var workflowViewModel
    readonly property int availableWidth: Screen.desktopAvailableWidth > 0 ? Screen.desktopAvailableWidth : 900
    readonly property int availableHeight: Screen.desktopAvailableHeight > 0 ? Screen.desktopAvailableHeight : 700

    title: "Atualizacao SAM"
    modality: Qt.ApplicationModal
    flags: Qt.Dialog | Qt.WindowTitleHint | Qt.WindowCloseButtonHint
    color: Theme.window
    minimumWidth: Math.min(620, availableWidth)
    minimumHeight: Math.min(560, availableHeight)
    width: Math.min(760, availableWidth)
    height: Math.min(640, availableHeight)

    Rectangle {
        anchors.fill: parent
        anchors.margins: 10
        color: Theme.panel
        border.color: Theme.border
        border.width: 1
        radius: Theme.radius

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 16
            spacing: Theme.gap

            SamRefreshSettings {
                Layout.fillWidth: true
                workflowViewModel: root.workflowViewModel
            }

            Item {
                Layout.fillHeight: true
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.gap

                Item {
                    Layout.fillWidth: true
                }
                ActionButton {
                    text: "Atualizar agora"
                    enabled: root.workflowViewModel.samRefreshEnabled && !root.workflowViewModel.running
                    implicitWidth: 140
                    onClicked: root.workflowViewModel.refreshSamNow()
                }
                ActionButton {
                    text: "Fechar"
                    implicitWidth: 100
                    onClicked: root.close()
                }
            }
        }
    }
}
