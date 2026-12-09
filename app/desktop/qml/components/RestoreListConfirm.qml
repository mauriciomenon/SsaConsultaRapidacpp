// Question shown before "Restaurar padrao" puts the default of a list back (owner 2026-12-08,
// item 21): "Restaurar" accepts, "Cancelar" changes nothing. Centered in the window that asks.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

Dialog {
    id: root

    parent: Overlay.overlay
    anchors.centerIn: Overlay.overlay
    modal: true
    // Holds the keyboard while open, as the setup wizard does.
    focus: true
    padding: Theme.cardPadding

    // Closing the window answers "Cancelar": the question never waits for its next opening (review
    // R3 2026-12-09, A11). Any change of the window's visibility leaves no question open.
    Connections {
        target: root.parent ? root.parent.Window.window : null
        function onVisibleChanged() {
            root.close();
        }
    }

    background: Rectangle {
        color: Theme.panelRaised
        border.color: Theme.border
        radius: Theme.radius
    }

    contentItem: ColumnLayout {
        spacing: Theme.cardGap

        Label {
            text: "Restaurar o padrao desta lista?"
            color: Theme.text
            font.pixelSize: Theme.fontSizeLabel
        }

        RowLayout {
            Layout.alignment: Qt.AlignRight
            spacing: Theme.gap

            // The order of the Preferencias footer: the way out first, the action in the corner.
            ActionButton {
                objectName: "restoreListCancel"
                text: "Cancelar"
                secondary: true
                onClicked: root.reject()
            }
            ActionButton {
                objectName: "restoreListAccept"
                text: "Restaurar"
                onClicked: root.accept()
            }
        }
    }
}
