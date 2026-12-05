// Default buttons at the bottom of a Preferencias tab (owner 2026-12-03, A27): keep the options of
// the section as the user's default, go back to it, or go back to the default of the program.
// The message of the last of these actions shows under them.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

ColumnLayout {
    id: root
    required property var preferenceFlow
    // appearance, details, table, advanced_filters or import.
    required property string section
    // A call, not a property: read again each time a user default is saved or dropped.
    property bool userDefaultSaved: root.preferenceFlow.hasUserDefault(root.section)

    spacing: Theme.spacingSm

    // Discreet: as wide as its text, in the quiet colors.
    component DefaultsButton: ActionButton {
        secondary: true
        padding: Theme.gap
        implicitWidth: implicitContentWidth + leftPadding + rightPadding
    }

    Connections {
        target: root.preferenceFlow
        function onUserDefaultsChanged() {
            root.userDefaultSaved = root.preferenceFlow.hasUserDefault(root.section);
        }
    }

    RowLayout {
        Layout.alignment: Qt.AlignRight
        spacing: Theme.gap

        // Owner 2026-12-04 (P148 o8): "Salvar meu padrao", "Usar meu padrao" and "Usar padrao do
        // programa" before.
        DefaultsButton {
            objectName: root.section + "DefaultsSave"
            text: "Salvar como padrao do usuario"
            onClicked: root.preferenceFlow.saveSectionAsUserDefault(root.section)
        }
        DefaultsButton {
            objectName: root.section + "DefaultsUser"
            text: "Aplicar padrao do usuario"
            enabled: root.userDefaultSaved
            onClicked: root.preferenceFlow.restoreSectionUserDefault(root.section)
        }
        DefaultsButton {
            objectName: root.section + "DefaultsFactory"
            text: "Aplicar padrao do programa"
            onClicked: root.preferenceFlow.restoreSectionFactoryDefault(root.section)
        }
    }

    Label {
        Layout.fillWidth: true
        visible: text.length > 0
        text: root.preferenceFlow.defaultsMessage
        color: Theme.mutedText
        font.pixelSize: Theme.fontSizeBody
        horizontalAlignment: Text.AlignRight
        wrapMode: Text.WordWrap
    }
}
