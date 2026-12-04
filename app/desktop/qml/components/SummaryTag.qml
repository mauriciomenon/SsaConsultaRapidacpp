// One tag of the filter summary bar: text, tooltip and a remove button.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

Control {
    id: root
    required property string text
    property string tooltipText: text
    property bool compact: false
    // Owner 2026-12-03: the chip font of the theme, with one chip or many.
    property int tagTextSize: Theme.chipFontSize
    property real preferredTagWidth: naturalWidth
    property color tagAccent: Theme.accent
    readonly property int naturalWidth: tagLabel.implicitWidth + removeButton.implicitWidth + Theme.chipChromePadding
    signal removeRequested

    Layout.minimumWidth: naturalWidth
    Layout.preferredWidth: preferredTagWidth
    implicitWidth: preferredTagWidth
    implicitHeight: root.compact ? Theme.chipHeightCompact : Theme.chipHeight
    padding: 0
    hoverEnabled: true

    ToolTip.visible: hovered && tooltipText.length > 0
    ToolTip.text: tooltipText
    ToolTip.delay: 0
    ToolTip.timeout: Theme.chipRemoveTooltipTimeoutMs

    background: Rectangle {
        color: Theme.surface
        border.color: root.tagAccent
        border.width: 1
        radius: Theme.radius
    }

    contentItem: RowLayout {
        spacing: Theme.spacingSm

        Label {
            id: tagLabel
            objectName: "summaryTagLabel"
            Layout.fillWidth: true
            Layout.leftMargin: Theme.chipLabelMargin
            text: root.text
            textFormat: Text.PlainText
            color: Theme.text
            font.pixelSize: root.tagTextSize
            font.bold: false
            elide: Text.ElideRight
            verticalAlignment: Text.AlignVCenter
        }

        ToolButton {
            id: removeButton
            objectName: "summaryTagRemoveButton"
            readonly property color effectiveBackground: removeButton.hovered ? Theme.accentSoft : Theme.surface
            readonly property color effectiveForeground: Theme.readableText(effectiveBackground, Theme.accentStrong)
            Layout.alignment: Qt.AlignVCenter
            Layout.preferredWidth: root.compact ? Theme.chipRemoveButtonSizeCompact : Theme.chipRemoveButtonSize
            Layout.preferredHeight: root.compact ? Theme.chipRemoveButtonSizeCompact : Theme.chipRemoveButtonSize
            text: "x"
            padding: 0
            font.pixelSize: root.tagTextSize
            font.bold: false
            palette.buttonText: effectiveForeground
            ToolTip.visible: hovered
            ToolTip.text: "Remover filtro"
            Accessible.name: "Remover filtro " + root.text
            onClicked: root.removeRequested()

            background: Rectangle {
                color: removeButton.hovered ? Theme.accentSoft : "transparent"
                radius: Theme.radius
            }
        }
    }
}
