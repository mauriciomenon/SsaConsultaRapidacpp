// About window: product name, version and the build information text.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import SsaConsultaRapida

Window {
    id: root

    readonly property string productName: "SSA Consulta Rapida"
    readonly property string productVersion: Qt.application.version.length > 0 ? Qt.application.version : "0.0.0"
    readonly property int contentMargin: 18
    property string compilerText: "Compilador desconhecido"
    property string buildInformation: ""

    title: "Sobre"
    modality: Qt.ApplicationModal
    flags: Qt.Window | Qt.WindowTitleHint | Qt.WindowSystemMenuHint | Qt.WindowCloseButtonHint
    color: Theme.window
    minimumWidth: Math.min(380, Screen.desktopAvailableWidth)
    minimumHeight: Math.min(220, Screen.desktopAvailableHeight)
    width: Math.min(420, Screen.desktopAvailableWidth)
    height: Math.min(root.buildInformation.length > 0 ? aboutContent.implicitHeight + 2 * (aboutPanel.anchors.margins + aboutContent.anchors.margins) : 240, Screen.desktopAvailableHeight)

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
        id: aboutPanel

        anchors.fill: parent
        anchors.margins: Theme.dialogFrameMargin
        color: Theme.panel
        border.color: Theme.border
        border.width: 1
        radius: Theme.radius

        ColumnLayout {
            id: aboutContent

            anchors.fill: parent
            anchors.margins: root.contentMargin
            spacing: Theme.cardGap

            Label {
                Layout.alignment: Qt.AlignHCenter
                text: root.productName
                color: Theme.text
                font.bold: true
                font.pixelSize: Theme.fontSizeTitle
            }
            Label {
                Layout.alignment: Qt.AlignHCenter
                visible: root.buildInformation.length === 0
                text: "Versão " + root.productVersion
                color: Theme.readableText(Theme.panel, Theme.accent)
                font.pixelSize: Theme.fontSizeBody
            }
            Label {
                objectName: "aboutCompilerText"
                Layout.alignment: Qt.AlignHCenter
                visible: root.buildInformation.length === 0
                text: root.compilerText
                color: Theme.text
                font.pixelSize: Theme.fontSizeBody
            }
            ScrollView {
                id: buildInformationScroll

                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: root.buildInformation.length > 0
                implicitHeight: buildInformationLabel.implicitHeight
                contentWidth: availableWidth
                clip: true
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                Label {
                    id: buildInformationLabel

                    objectName: "aboutBuildInformation"
                    width: buildInformationScroll.availableWidth
                    text: root.buildInformation
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    color: Theme.text
                    font.pixelSize: Theme.fontSizeBody
                }
            }
            Item {
                Layout.fillHeight: true
                visible: root.buildInformation.length === 0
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
