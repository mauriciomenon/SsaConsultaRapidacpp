// Icon button of the application: one drawing in a square box, flat until the mouse is over it.
// The drawing says what the button does; the hint only names it, in one or two words.
import QtQuick
import QtQuick.Controls
import SsaConsultaRapida

ToolButton {
    id: control
    required property string hint
    // Name of the drawing in ../icons; a button with text and no symbol shows the text.
    property string symbol: ""
    property bool small: false
    property bool danger: false
    property string density: "normal"
    readonly property int box: small ? Theme.iconBoxSmall : Theme.densityValue(density, Theme.iconBox - 4, Theme.iconBox, Theme.iconBox + 4)
    readonly property color fill: down ? (danger ? Theme.dangerSoft : Theme.accentSoft) : hovered ? Theme.rowAlt : "transparent"
    readonly property color preferredForeground: danger && (hovered || down) ? Theme.dangerStrong : Theme.text
    readonly property color foreground: !enabled ? Theme.mutedText : hovered || down ? Theme.readableText(fill, preferredForeground) : preferredForeground

    implicitWidth: box
    implicitHeight: box
    padding: 0
    opacity: enabled ? 1.0 : 0.5
    // A drawing alone in the square box: a text given with it would not fit beside it.
    display: symbol.length > 0 ? AbstractButton.IconOnly : AbstractButton.TextOnly
    icon.source: symbol.length > 0 ? Qt.resolvedUrl("../icons/" + symbol + ".svg") : ""
    icon.width: Theme.iconSize
    icon.height: Theme.iconSize
    icon.color: foreground
    palette.buttonText: foreground
    font.family: Theme.fontFamily
    font.pixelSize: small ? Theme.fontSizeBody : Theme.fontSizeTitle
    Accessible.name: hint
    ToolTip.visible: hovered && hint.length > 0
    ToolTip.text: hint
    ToolTip.delay: Theme.toolTipDelayMs

    background: Rectangle {
        color: control.fill
        border.color: Theme.accent
        border.width: control.visualFocus ? 1 : 0
        radius: Theme.radius
    }
}
