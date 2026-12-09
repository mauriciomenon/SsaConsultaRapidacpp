// Theme window: the list of themes, applied as the user picks one; OK keeps the choice, cancel
// or close restores the previous theme.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import SsaConsultaRapida

Window {
    id: root
    objectName: DesktopSmokeObjectNames.themeDialog

    required property var viewModel
    property string originalTheme: ""
    property string pendingTheme: viewModel ? viewModel.ui.theme : ""

    title: "Personalizar tema"
    modality: Qt.ApplicationModal
    flags: Qt.Window | Qt.WindowTitleHint | Qt.WindowSystemMenuHint | Qt.WindowCloseButtonHint
    color: Theme.window
    minimumWidth: Theme.themeDialogMinWidth
    minimumHeight: Theme.themeDialogMinHeight
    width: Theme.clampedWindowDimension(Screen.desktopAvailableWidth, Theme.themeDialogPreferredWidth, Theme.themeDialogMinWidth)
    height: Theme.clampedWindowDimension(Screen.desktopAvailableHeight, Theme.themeDialogPreferredHeight, Theme.themeDialogMinHeight)

    function open() {
        root.originalTheme = root.viewModel.ui.theme;
        root.pendingTheme = root.originalTheme;
        root.show();
        root.raise();
        root.requestActivate();
    }

    function accept() {
        root.viewModel.ui.theme = root.pendingTheme;
        root.originalTheme = root.pendingTheme;
        root.close();
    }

    function reject() {
        root.viewModel.ui.theme = root.originalTheme;
        root.close();
    }

    onClosing: function (close) {
        // Owner 2026-12-09: colors on test and not saved go with the window.
        colorsEditor.dropDraft();
        if (root.viewModel.ui.theme !== root.originalTheme) {
            root.viewModel.ui.theme = root.originalTheme;
        }
        close.accepted = true;
    }

    Rectangle {
        anchors.fill: parent
        anchors.margins: 10
        color: Theme.panel
        border.color: Theme.border
        border.width: 1
        radius: Theme.radius

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 14
            spacing: Theme.cardGap

            Label {
                text: "Selecione um tema"
                color: Theme.text
                font.bold: true
                font.pixelSize: Theme.fontSizeTitle
            }

            ThemeColorsEditor {
                id: colorsEditor
                Layout.fillWidth: true
                Layout.fillHeight: true
                viewModel: root.viewModel
                selectedTheme: root.pendingTheme
                onThemePicked: function (theme) {
                    root.pendingTheme = theme;
                    root.viewModel.ui.theme = theme;
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 48
                color: "transparent"

                RowLayout {
                    anchors.fill: parent
                    spacing: Theme.gap

                    Item {
                        Layout.fillWidth: true
                    }

                    ActionButton {
                        text: "Cancelar"
                        implicitWidth: 110
                        onClicked: root.reject()
                    }
                    ActionButton {
                        text: "OK"
                        implicitWidth: 90
                        onClicked: root.accept()
                    }
                }
            }
        }
    }
}
