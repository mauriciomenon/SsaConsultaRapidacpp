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
    readonly property int footerHeight: 48
    // Owner rule 38: a fixed width never cuts the text.
    readonly property int cancelButtonWidth: 110
    readonly property int okButtonWidth: 90

    title: "Personalizar tema"
    modality: Qt.ApplicationModal
    flags: Qt.Window | Qt.WindowTitleHint | Qt.WindowSystemMenuHint | Qt.WindowCloseButtonHint
    color: Theme.window
    minimumWidth: Theme.themeDialogMinWidth
    minimumHeight: Theme.themeDialogMinHeight

    function open() {
        root.originalTheme = root.viewModel.ui.theme;
        root.pendingTheme = root.originalTheme;
        // Owner 2026-12-10: the window opens at the size its content needs ("menor do que o
        // necessario"), never smaller than before, inside the screen. Set here and not bound: a
        // message or a typed name never resizes the open window (UI rule 4). Measured again at
        // each opening: the window is hidden until then and does not lay out.
        dialogContent.ensurePolished();
        const needed = colorsEditor.neededSize();
        const frame = 2 * (dialogPanel.anchors.margins + dialogContent.anchors.margins);
        root.width = Theme.clampedWindowDimension(Screen.desktopAvailableWidth, Math.max(Theme.themeDialogPreferredWidth, Math.ceil(Math.max(dialogContent.implicitWidth, needed.width) + frame)), Theme.themeDialogMinWidth);
        // The column with the editor at its needed height in place of its implicit one.
        root.height = Theme.clampedWindowDimension(Screen.desktopAvailableHeight, Math.max(Theme.themeDialogPreferredHeight, Math.ceil(dialogContent.implicitHeight - colorsEditor.implicitHeight + needed.height + frame)), Theme.themeDialogMinHeight);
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

    // Owner 2026-12-09 (rule 87): Esc leaves any box without choosing anything.
    Shortcut {
        sequence: "Esc"
        onActivated: root.close()
    }

    Rectangle {
        id: dialogPanel
        anchors.fill: parent
        anchors.margins: Theme.dialogFrameMargin
        color: Theme.panel
        border.color: Theme.border
        border.width: 1
        radius: Theme.radius

        ColumnLayout {
            id: dialogContent
            anchors.fill: parent
            anchors.margins: Theme.dialogContentMargin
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
                Layout.preferredHeight: root.footerHeight
                color: "transparent"

                RowLayout {
                    anchors.fill: parent
                    spacing: Theme.gap

                    Item {
                        Layout.fillWidth: true
                    }

                    ActionButton {
                        text: "Cancelar"
                        implicitWidth: Math.max(root.cancelButtonWidth, Math.ceil(implicitContentWidth + leftPadding + rightPadding))
                        onClicked: root.reject()
                    }
                    ActionButton {
                        text: "OK"
                        implicitWidth: Math.max(root.okButtonWidth, Math.ceil(implicitContentWidth + leftPadding + rightPadding))
                        onClicked: root.accept()
                    }
                }
            }
        }
    }
}
