// Themed spin box bound to a model value: what the model does not keep snaps back.
import QtQuick
import QtQuick.Controls
// IconImage: the item the Controls styles draw a tinted icon with, here for the two arrows.
import QtQuick.Controls.impl
import SsaConsultaRapida

SpinBox {
    id: root

    readonly property int horizontalTextPadding: 8
    readonly property int indicatorWidth: 27
    // Room for the widest value the box holds: "to" as shown, every digit as wide as an 8, and
    // never less than three digits. With three fixed digits a width of 1000 lost its first one.
    readonly property string reservedDigitProbe: {
        const widest = root.textFromValue(root.to, root.locale).replace(/[0-9]/g, "8");
        return widest.length > 3 ? widest : "888";
    }

    // The model owns the value. A typed value the model clamps or rounds (or leaves unchanged)
    // snaps back to what the model kept once the consumer's onValueModified has run.
    required property int modelValue

    function syncToModel() {
        if (root.value !== root.modelValue)
            root.value = Qt.binding(() => root.modelValue);
    }

    value: modelValue
    onValueModified: Qt.callLater(root.syncToModel)
    // A range bound to other values can arrive after the model value: the value the old range
    // clamped shows the model value again (2026-12-20: 320 stayed 200 while "to" was still 0).
    onFromChanged: root.syncToModel()
    onToChanged: root.syncToModel()

    implicitHeight: Math.max(Theme.controlHeight, implicitContentHeight + topPadding + bottomPadding)
    // The advance, as the text field lays its text out: the ink alone is narrower by the side
    // bearings, more than a pixel in some fonts.
    implicitWidth: Math.max(Theme.controlHeight * 2, Math.ceil(reservedDigitMetrics.advanceWidth) + root.indicatorWidth + (root.horizontalTextPadding * 2))
    leftPadding: root.horizontalTextPadding
    rightPadding: root.indicatorWidth + root.horizontalTextPadding
    editable: true
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontSizeBody
    font.bold: false

    TextMetrics {
        id: reservedDigitMetrics
        font: root.font
        text: root.reservedDigitProbe
    }

    contentItem: TextInput {
        z: 2
        text: root.displayText
        font: root.font
        color: root.enabled ? Theme.text : Theme.mutedText
        selectionColor: Theme.accentSoft
        selectedTextColor: Theme.readableText(Theme.accentSoft, Theme.accentText)
        horizontalAlignment: Qt.AlignRight
        verticalAlignment: Qt.AlignVCenter
        readOnly: !root.editable
        validator: root.validator
        inputMethodHints: Qt.ImhFormattedNumbersOnly
        clip: true
    }

    up.indicator: Rectangle {
        x: root.width - width - 1
        y: 1
        width: root.indicatorWidth
        height: Math.floor((root.height - 2) / 2)
        color: root.up.pressed ? Theme.accentSoft : root.up.hovered ? Theme.surface : Theme.panelRaised
        border.color: Theme.border

        IconImage {
            objectName: "spinUpArrow"
            anchors.centerIn: parent
            source: Qt.resolvedUrl("../icons/chevron-up.svg")
            sourceSize: Qt.size(Theme.iconSize, Theme.iconSize)
            color: Theme.mutedText
        }
    }

    down.indicator: Rectangle {
        x: root.width - width - 1
        y: Math.floor(root.height / 2)
        width: root.indicatorWidth
        height: root.height - y - 1
        color: root.down.pressed ? Theme.accentSoft : root.down.hovered ? Theme.surface : Theme.panelRaised
        border.color: Theme.border

        IconImage {
            objectName: "spinDownArrow"
            anchors.centerIn: parent
            source: Qt.resolvedUrl("../icons/chevron-down.svg")
            sourceSize: Qt.size(Theme.iconSize, Theme.iconSize)
            color: Theme.mutedText
        }
    }

    background: Rectangle {
        color: root.enabled ? Theme.panelRaised : Theme.rowAlt
        border.color: root.activeFocus ? Theme.accent : Theme.border
        radius: Theme.radius
    }
}
