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
    // The margin before the text, the text, the gap, the remove mark and its margin.
    readonly property int naturalWidth: Math.ceil(Theme.chipLabelMargin + tagLabel.implicitWidth + Theme.spacingSm + removeButton.implicitWidth + Theme.spacingSm)
    signal removeRequested

    Layout.minimumWidth: naturalWidth
    Layout.preferredWidth: preferredTagWidth
    implicitWidth: preferredTagWidth
    implicitHeight: root.compact ? Theme.chipHeightCompact : Theme.chipHeight
    padding: 0
    hoverEnabled: true

    ToolTip.visible: hovered && tooltipText.length > 0
    ToolTip.text: tooltipText
    ToolTip.delay: Theme.toolTipDelayMs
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
            text: Theme.oneLine(root.text)
            textFormat: Text.PlainText
            color: Theme.text
            font.pixelSize: root.tagTextSize
            font.bold: false
            elide: Text.ElideRight
            verticalAlignment: Text.AlignVCenter
        }

        // Owner 2026-12-04: the close drawing of the icon buttons, right after the text.
        IconButton {
            id: removeButton
            objectName: "summaryTagRemoveButton"
            Layout.alignment: Qt.AlignVCenter
            Layout.rightMargin: Theme.spacingSm
            symbol: "close"
            hint: "Remover filtro"
            small: true
            Accessible.name: "Remover filtro " + root.text
            onClicked: root.removeRequested()
        }
    }
}
