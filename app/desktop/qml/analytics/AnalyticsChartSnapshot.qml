import QtQuick
import QtQuick.Layouts
import SsaConsultaRapida

// What a chart export shows: titles, the plot and the legend, over the panel color. The chart
// shows one on screen and, for a PNG/SVG export, builds a second one out of sight with the chosen
// palette and twice the canvas pixels, so the screen never changes.
Rectangle {
    id: snapshot

    required property var chart
    property var colors: Theme.palette
    property real renderScale: 1
    // On screen the card gives the margin; the image of an export has only its own.
    readonly property int contentMargin: snapshot.renderScale === 1 ? 0 : Theme.cardGap
    // The titles, the smallest plot and the legend, with the margin.
    readonly property real neededHeight: content.implicitHeight + 2 * snapshot.contentMargin
    readonly property alias canvas: chartCanvas
    readonly property alias legend: chartLegend
    // The plot is drawn: a grab before this has an empty plot area.
    signal ready

    color: snapshot.colors.panel

    ColumnLayout {
        id: content

        anchors.fill: parent
        anchors.margins: snapshot.contentMargin
        spacing: Theme.gap

        ColumnLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingSm
            visible: snapshot.chart.title.length > 0 || snapshot.chart.subtitle.length > 0 || snapshot.chart.qualityText.length > 0

            // Owner 2026-12-04 (P148 o9): title and subtitle centered over the plot (they sat at
            // the left edge); a compact chart has no plot, so they center on the whole width.
            Text {
                objectName: "analyticsChartTitle"
                Layout.fillWidth: true
                Layout.leftMargin: snapshot.chart.compact ? 0 : chartCanvas.leftMargin
                Layout.rightMargin: snapshot.chart.compact ? 0 : chartCanvas.rightMargin
                visible: snapshot.chart.title.length > 0
                text: snapshot.chart.title
                textFormat: Text.PlainText
                color: snapshot.colors.text
                font.family: Theme.fontFamily
                // Keeps the theme step from caption to title when the chart text grows.
                font.pixelSize: snapshot.chart.fontSize + Theme.fontSizeTitle - Theme.fontSizeCaption
                font.bold: true
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
            }

            Text {
                Layout.fillWidth: true
                Layout.leftMargin: snapshot.chart.compact ? 0 : chartCanvas.leftMargin
                Layout.rightMargin: snapshot.chart.compact ? 0 : chartCanvas.rightMargin
                visible: snapshot.chart.subtitle.length > 0
                text: snapshot.chart.subtitle
                textFormat: Text.PlainText
                color: snapshot.colors.mutedText
                font.family: Theme.fontFamily
                font.pixelSize: snapshot.chart.fontSize
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
            }

            Text {
                Layout.fillWidth: true
                // A chart with no data says the reason once, in the middle of the card.
                visible: snapshot.chart.qualityText.length > 0 && !(snapshot.chart.compact && snapshot.chart.emptyMessage.includes(snapshot.chart.qualityText))
                text: snapshot.chart.qualityText
                textFormat: Text.PlainText
                color: Theme.readableText(snapshot.colors.panel, snapshot.colors.dangerStrong, snapshot.colors)
                font.family: Theme.fontFamily
                font.pixelSize: snapshot.chart.fontSize
                wrapMode: Text.Wrap
                Accessible.name: qsTr("Qualidade dos dados: ") + text
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: snapshot.chart.compact ? 42 : 220

            AnalyticsChartCanvas {
                id: chartCanvas

                objectName: snapshot.renderScale === 1 ? "analyticsChartCanvas" : "analyticsChartExportCanvas"
                anchors.fill: parent
                visible: !snapshot.chart.compact
                colors: snapshot.colors
                renderScale: snapshot.renderScale
                fontSize: snapshot.chart.fontSize
                chartType: snapshot.chart.chartType
                categories: snapshot.chart.categories
                series: snapshot.chart.series
                trendValues: snapshot.chart.trendValues
                xAxisTitle: snapshot.chart.xAxisTitle
                yAxisTitle: snapshot.chart.yAxisTitle
                valueSuffix: snapshot.chart.valueSuffix
                showValueLabels: snapshot.chart.showValueLabels
                showSeriesTags: snapshot.chart.showSeriesTags
                tickCount: snapshot.chart.axisTickCount

                onPainted: snapshot.ready()

                onHovered: (categoryIndex, seriesIndex, pointerX, pointerY) => {
                    snapshot.chart.tooltipText = chartCanvas.tooltipText(categoryIndex, seriesIndex, snapshot.chart.emptyCategoryText, snapshot.chart.missingValueText);
                    snapshot.chart.tooltipX = pointerX;
                    snapshot.chart.tooltipY = pointerY;
                }
            }

            Text {
                anchors.centerIn: parent
                width: Math.max(0, parent.width - Theme.cardGap * 2)
                visible: snapshot.chart.compact || !chartCanvas.hasData
                text: snapshot.chart.emptyMessage
                textFormat: Text.PlainText
                color: snapshot.colors.mutedText
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeBody
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                Accessible.name: text
            }

            // Only on screen: an export never carries the pointer tooltip (empty text hides it).
            AnalyticsChartTooltip {
                fontSize: snapshot.chart.fontSize
                text: snapshot.renderScale === 1 ? snapshot.chart.tooltipText : ""
                pointerX: snapshot.chart.tooltipX
                pointerY: snapshot.chart.tooltipY
            }
        }

        AnalyticsChartLegend {
            id: chartLegend

            objectName: "analyticsChartLegend"
            Layout.fillWidth: true
            Layout.preferredHeight: implicitHeight
            // An export always carries its legend: the separate one on screen is not in the image
            // (audit 2026-12-01 night, N1).
            visible: !snapshot.chart.compact && (snapshot.chart.showLegend || snapshot.renderScale !== 1)
            colors: snapshot.colors
            fontSize: snapshot.chart.fontSize
            aligned: snapshot.chart.alignedLegend
            // From this canvas: a lone series takes the accent of this palette.
            entries: chartCanvas.modelRevision >= 0 ? chartCanvas.legendEntries() : []
        }
    }
}
