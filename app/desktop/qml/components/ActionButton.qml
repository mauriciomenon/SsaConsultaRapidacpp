// Themed push button of the application, with secondary and danger variants.
import QtQuick
import QtQuick.Controls
import SsaConsultaRapida

Button {
    id: control
    property bool danger: false
    property bool secondary: false
    readonly property int colorChangeMs: 90
    implicitHeight: Math.max(Theme.controlHeight, implicitContentHeight + topPadding + bottomPadding)
    padding: Theme.controlTextPadding
    leftPadding: padding
    rightPadding: padding
    topPadding: 0
    bottomPadding: 0

    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontSizeBody
    font.bold: false
    implicitWidth: Math.max(100, Math.ceil(implicitContentWidth + leftPadding + rightPadding))
    opacity: enabled ? 1.0 : 0.8
    readonly property bool quietAccent: Theme.gruvbox || Theme.baseThemeName === "ssa-dark"
    readonly property color normalBackground: control.secondary ? Theme.panelRaised : (control.quietAccent ? Theme.panelRaised : Theme.accent)
    readonly property color hoverBackground: control.secondary ? Theme.rowAlt : Theme.accentSoft
    readonly property color downBackground: control.secondary ? Theme.panel : (control.quietAccent ? Theme.accent : Theme.accentStrong)
    readonly property color dangerBackground: control.down ? Theme.dangerStrong : control.hovered ? Theme.danger : Theme.dangerSoft
    readonly property color dangerBorder: control.down ? Theme.dangerStrong : control.hovered ? Theme.dangerStrong : Theme.border
    readonly property color normalBorder: control.secondary ? Theme.border : (control.quietAccent ? Theme.border : (control.hovered ? Theme.accentStrong : Theme.accent))
    readonly property color effectiveBackground: !control.enabled ? Theme.rowAlt : control.danger ? control.dangerBackground : control.down ? control.downBackground : control.hovered ? control.hoverBackground : control.normalBackground
    readonly property color preferredForeground: control.danger ? Theme.dangerStrong : control.secondary ? Theme.text : (control.quietAccent && !control.down ? Theme.accentStrong : Theme.accentText)
    readonly property color effectiveForeground: control.enabled ? Theme.readableText(control.effectiveBackground, control.preferredForeground) : Theme.readableText(Theme.rowAlt, Theme.mutedText)

    background: Rectangle {
        color: control.effectiveBackground
        border.color: !control.enabled ? Theme.border : control.danger ? control.dangerBorder : control.normalBorder
        border.width: 1
        radius: Theme.radius
        Behavior on color {
            ColorAnimation {
                duration: control.colorChangeMs
            }
        }
    }

    contentItem: Text {
        text: control.text
        color: control.effectiveForeground
        font: control.font
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
}
