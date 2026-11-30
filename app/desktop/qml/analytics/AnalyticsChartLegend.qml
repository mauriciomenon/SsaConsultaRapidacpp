// Chart legend: a color swatch, optional tag and name per series, wrapping to more rows.
pragma ComponentBehavior: Bound

import QtQuick
import SsaConsultaRapida

Item {
    id: root

    property var entries: []
    // Palette of the chart (another one in a PNG export).
    property var colors: Theme.palette

    readonly property real swatchSize: 12
    readonly property real entryHeight: Math.max(swatchSize, Math.ceil(entryFont.height))
    readonly property real maximumTextWidth: Math.max(0, Math.min(Theme.chartLegendTextMaxWidth, width - swatchSize - Theme.spacingSm))
    // Height the legend needs beyond its first row, so the card can grow by exactly that much.
    readonly property real overflowHeight: Math.max(0, implicitHeight - Math.max(18, entryHeight))

    implicitHeight: entries.length > 0 ? Math.max(18, legendFlow.childrenRect.height) : 0
    visible: entries.length > 0
    Accessible.role: Accessible.Pane
    Accessible.name: qsTr("Legenda do grafico")

    FontMetrics {
        id: entryFont

        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeCaption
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

                height: root.entryHeight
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
                    width: Math.min(implicitWidth, root.maximumTextWidth)
                    text: legendEntry.modelData.hasTrend ? legendEntry.modelData.name + qsTr(" (linha pontilhada: tendencia)") : legendEntry.modelData.name
                    textFormat: Text.PlainText
                    color: root.colors.text
                    font: entryFont.font
                    elide: Text.ElideRight
                }
            }
        }
    }
}
