// Help window: the help text of the application in a scrollable view.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import SsaConsultaRapida

Window {
    id: root

    // Text of the resources/help/*.txt files, read by the C++ runtime.
    property string helpText: ""

    title: "Ajuda"
    modality: Qt.ApplicationModal
    flags: Qt.Window | Qt.WindowTitleHint | Qt.WindowSystemMenuHint | Qt.WindowCloseButtonHint
    color: Theme.window
    minimumWidth: Math.min(560, Screen.desktopAvailableWidth)
    minimumHeight: Math.min(420, Screen.desktopAvailableHeight)
    width: Math.min(760, Screen.desktopAvailableWidth)
    height: Math.min(620, Screen.desktopAvailableHeight)

    function open() {
        root.show();
        root.raise();
        root.requestActivate();
    }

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
            anchors.margins: Theme.dialogContentMargin
            spacing: Theme.cardGap

            Label {
                text: "Ajuda do SSA Consulta Rapida"
                color: Theme.text
                font.bold: true
                font.pixelSize: Theme.fontSizeTitle
            }

            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true

                TextArea {
                    objectName: "helpTextArea"
                    text: root.helpText
                    color: Theme.text
                    font.pixelSize: Theme.fontSizeBody
                    readOnly: true
                    selectByMouse: true
                    wrapMode: TextEdit.Wrap
                    background: Rectangle {
                        color: Theme.surface
                        border.color: Theme.borderSoft
                        radius: Theme.radiusSoft
                    }
                }
            }

            ActionButton {
                Layout.alignment: Qt.AlignRight
                text: "Fechar"
                secondary: true
                onClicked: root.close()
            }
        }
    }
}
