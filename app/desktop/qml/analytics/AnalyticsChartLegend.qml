// Chart legend: a color swatch, optional tag and name per series, wrapping to more rows.
pragma ComponentBehavior: Bound

import QtQuick
import SsaConsultaRapida

Item {
    id: root

    property var entries: []
    // Palette of the chart (another one in a PNG export).
    property var colors: Theme.palette
    property int fontSize: Theme.fontSizeCaption
    // Every entry as wide as the widest one, so the names line up in columns.
    property bool aligned: false

    // Minimum height of a non-empty legend row so single-line legends keep uniform vertical room.
    readonly property real minimumLegendHeight: 18
    readonly property real swatchSize: fontSize + 2
    readonly property real alignedEntryWidth: aligned ? widestEntryWidth() : 0

    function entryText(entry) {
        return String(entry.name) + (entry.hasTrend ? qsTr(" (linha pontilhada: tendência)") : "");
    }

    function widestEntryWidth() {
        let widest = 0;
        for (let index = 0; index < root.entries.length; ++index) {
            const entry = root.entries[index];
            const tag = entry.tag === undefined ? "" : String(entry.tag);
            const tagWidth = tag.length > 0 ? tagFont.advanceWidth(tag) + Theme.spacingSm : 0;
            const nameWidth = Math.min(entryFont.advanceWidth(root.entryText(entry)), root.maximumTextWidth);
            widest = Math.max(widest, root.swatchSize + Theme.spacingSm + tagWidth + nameWidth);
        }
        return Math.min(Math.ceil(widest), root.width);
    }
    readonly property real entryHeight: Math.max(swatchSize, Math.ceil(entryFont.height))
    // The name cap was measured at fontSizeMicro (Theme.qml:1021-1025); it grows with a larger text
    // and never shrinks, so the dashboard legends keep their cap (audit 2026-12-01 night, N3).
    readonly property real maximumTextWidth: Math.max(0, Math.min(Theme.chartLegendTextMaxWidth * Math.max(1, fontSize / Theme.fontSizeMicro), width - swatchSize - Theme.spacingSm))
    // Height the legend needs beyond its first row, so the card can grow by exactly that much.
    readonly property real overflowHeight: Math.max(0, implicitHeight - Math.max(root.minimumLegendHeight, entryHeight))

    implicitHeight: entries.length > 0 ? Math.max(root.minimumLegendHeight, legendFlow.childrenRect.height) : 0
    visible: entries.length > 0
    Accessible.role: Accessible.Pane
    Accessible.name: qsTr("Legenda do gráfico")

    FontMetrics {
        id: entryFont

        font.family: Theme.fontFamily
        font.pixelSize: root.fontSize
    }

    FontMetrics {
        id: tagFont

        font.family: Theme.fontFamily
        font.pixelSize: root.fontSize
        font.bold: true
    }

    Flow {
        id: legendFlow

        width: parent.width
        spacing: Theme.gap

        Repeater {
            model: root.entries

            Row {
                id: legendEntry

                required property var modelData

                readonly property string tag: modelData.tag === undefined ? "" : String(modelData.tag)

                width: root.aligned ? root.alignedEntryWidth : implicitWidth
                height: root.entryHeight
                // FontMetrics and the drawn text can differ by a pixel: a column never paints on the next.
                clip: root.aligned
                spacing: Theme.spacingSm
                Accessible.role: Accessible.StaticText
                Accessible.name: tag.length > 0 ? tag + " " + modelData.name : modelData.name

                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: root.swatchSize
                    height: root.swatchSize
                    radius: 2
                    color: legendEntry.modelData.color
                    border.color: root.colors.border
                }

                Text {
                    id: tagText

                    objectName: "analyticsChartLegendTag"
                    anchors.verticalCenter: parent.verticalCenter
                    visible: legendEntry.tag.length > 0
                    text: legendEntry.tag
                    textFormat: Text.PlainText
                    color: Theme.readableText(root.colors.panel, legendEntry.modelData.color, root.colors)
                    font.family: entryFont.font.family
                    font.pixelSize: entryFont.font.pixelSize
                    font.bold: true
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    // In a narrow legend or an aligned column the tag takes its room first: the name
                    // is cut, not the row.
                    width: Math.max(0, Math.min(implicitWidth, root.maximumTextWidth, (root.aligned ? root.alignedEntryWidth : root.width) - root.swatchSize - legendEntry.spacing - (tagText.visible ? tagText.implicitWidth + legendEntry.spacing : 0)))
                    text: root.entryText(legendEntry.modelData)
                    textFormat: Text.PlainText
                    color: root.colors.text
                    font: entryFont.font
                    elide: Text.ElideRight
                }
            }
        }
    }
}
