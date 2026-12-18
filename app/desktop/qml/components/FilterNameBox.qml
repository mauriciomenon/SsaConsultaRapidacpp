// Combo box of an advanced filter card that names its field (owner 2026-12-04, no label column):
// the name sits inside the box in the muted placeholder color, whole when it fits unelided, else
// in its short form, elided only past that. Owner 2026-12-17 (P193): only the highlight border
// (Theme.accentStrong, Theme.appliedBorderWidth) marks an applied filter; fill and text stay the
// same as a free box, and the applied value goes to the tooltip under the whole name.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import SsaConsultaRapida

AppComboBox {
    id: root
    required property string fieldName
    // "" when the field has no short form.
    property string fieldShortName: ""
    required property bool applied
    property string appliedText: ""
    property bool loading: false
    // The name in its shortest form: the grid keeps room for it in every box.
    readonly property real nameImplicitWidth: Math.ceil(shortNameText.implicitWidth)
    readonly property int nameLeftPadding: 7
    // AppComboBox draws its 8 px arrow at width - 8 - 9 = width - 17; keep 17 px so text never touches it.
    readonly property int nameRightPadding: 17

    // The width the box had while its text repeated both paddings, from the short form and not
    // from the name shown: the name shown follows the width, so following it back looped.
    implicitWidth: shortNameText.implicitWidth + 2 * (root.leftPadding + root.rightPadding)
    leftPadding: root.nameLeftPadding
    rightPadding: root.nameRightPadding
    // The control keeps the text item inside its paddings and the text has none of its own
    // (AppComboBox, questionnaire item 7): the name fits when it fits the available width, as the
    // smoke fit probe measures it.
    displayText: root.fieldShortName.length === 0 || Math.ceil(fullNameText.implicitWidth) <= root.availableWidth ? root.fieldName : root.fieldShortName
    ToolTip.visible: root.hovered
    ToolTip.text: root.loading ? "Carregando valores" : root.applied ? root.fieldName + "\n" + root.appliedText : root.fieldName
    ToolTip.delay: Theme.toolTipDelayMs
    Accessible.name: root.fieldName

    // P155: hidden Text items lay the names out as the box draws them (same font and render type);
    // TextMetrics measured a pixel or more short of the drawn text and let the whole name be cut.
    Text {
        id: fullNameText
        visible: false
        textFormat: Text.PlainText
        font: root.font
        text: root.fieldName
    }

    Text {
        id: shortNameText
        visible: false
        textFormat: Text.PlainText
        font: root.font
        text: root.fieldShortName.length > 0 ? root.fieldShortName : root.fieldName
    }

    background: Rectangle {
        // Owner 2026-12-17 (P193): only the highlight border marks an applied filter; background
        // and text stay the same as a free box, and the 2 px width separates applied from focus.
        color: root.enabled ? Theme.panelRaised : Theme.rowAlt
        border.color: root.applied ? Theme.accentStrong : root.activeFocus ? Theme.accent : Theme.border
        border.width: root.applied ? Theme.appliedBorderWidth : Theme.borderWidth
        radius: Theme.radius
    }

    contentItem: Text {
        text: root.displayText
        textFormat: Text.PlainText
        color: Theme.mutedText
        font: root.font
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
}
