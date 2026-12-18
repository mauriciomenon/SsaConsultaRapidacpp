// Themed check box of the application.
import QtQuick
import QtQuick.Controls
import SsaConsultaRapida

CheckBox {
    id: root
    spacing: Theme.gap
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontSizeBody
    font.weight: Font.Normal

    contentItem: Text {
        leftPadding: root.indicator.width + root.spacing
        text: root.text
        textFormat: Text.PlainText
        color: root.enabled ? Theme.text : Theme.mutedText
        font: root.font
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }

    indicator: Rectangle {
        x: 0
        // On a whole pixel: half a pixel, with an odd height, blurred the top and bottom lines.
        y: Math.round((root.height - height) / 2)
        width: Theme.checkBoxSize
        height: Theme.checkBoxSize
        radius: Theme.radius
        border.color: Theme.border
        border.width: 1
        color: root.checked ? Theme.accent : Theme.panel

        Rectangle {
            visible: root.checked
            anchors.centerIn: parent
            width: Theme.checkBoxMarkSize
            height: Theme.checkBoxMarkSize
            radius: 2
            color: Theme.accentText
        }
    }
}
