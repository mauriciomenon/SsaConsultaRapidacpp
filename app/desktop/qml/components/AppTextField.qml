// Themed single-line text field of the application.
import QtQuick
import QtQuick.Controls
import SsaConsultaRapida

TextField {
    id: root

    readonly property real smokeAvailableWidth: width - leftPadding - rightPadding
    readonly property real smokeAvailableHeight: height - topPadding - bottomPadding
    readonly property real smokeContentWidth: smokeTextMetrics.width
    readonly property real smokeContentHeight: smokeTextMetrics.height

    implicitHeight: Theme.controlHeight
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontSizeBody
    leftPadding: Theme.controlTextPadding
    rightPadding: Theme.controlTextPadding
    color: Theme.text
    placeholderTextColor: Theme.mutedText
    selectionColor: Theme.accentSoft
    selectedTextColor: Theme.readableText(Theme.accentSoft, Theme.accentText)
    // A hint wider than the field shows whole under the mouse (rule 39).
    ToolTip.visible: hovered && text.length === 0 && smokeContentWidth > smokeAvailableWidth
    ToolTip.text: placeholderText
    ToolTip.delay: Theme.toolTipDelayMs
    TextMetrics {
        id: smokeTextMetrics
        font: root.font
        text: root.text.length > 0 ? root.text : root.placeholderText
    }
    background: Rectangle {
        color: Theme.panelRaised
        border.color: root.activeFocus ? Theme.accent : Theme.border
        border.width: 1
        radius: Theme.radius
    }
}
