// Qt Quick Test of the chart badge metrics: badge width and label fit follow canvas metrics.
// Also the series colors past the palette (P151, item 10).
import QtQuick
import QtTest
import SsaConsultaRapida

TestCase {
    id: testCase
    name: "AnalyticsBadgeMetrics"
    when: windowShown
    width: 640
    height: 360

    AnalyticsChartCanvas {
        id: chart
        width: 640
        height: 360
        chartType: "bar"
        categories: ["A"]
        series: [
            {
                "name": "A",
                "values": [1]
            }
        ]
    }

    Canvas {
        id: probe
        width: 1
        height: 1
        contextType: "2d"
    }

    Component {
        id: manySeriesChart

        AnalyticsChartCanvas {
            width: 320
            height: 200
            chartType: "bar"
            categories: ["A"]
            series: []
        }
    }

    function test_series_past_the_palette_get_a_color_of_their_own() {
        const count = Theme.chartSeriesColors.length * 3 + 2;
        const entries = [];
        for (let index = 0; index < count; ++index)
            entries.push({
                "name": "S" + index,
                "values": [1]
            });
        const canvas = createTemporaryObject(manySeriesChart, testCase, {
            "series": entries
        });
        verify(canvas !== null);
        compare(String(canvas.seriesColor(0)).toLowerCase(), Theme.chartSeriesColors[0]);
        const seen = {};
        for (let index = 0; index < count; ++index) {
            const color = String(canvas.seriesColor(index)).toLowerCase();
            verify(seen[color] === undefined, "series " + index + " repeats the color " + color + " of series " + seen[color]);
            seen[color] = index;
        }
    }

    function test_canvas_metric_and_fit_boundary_data() {
        return [
            {
                "tag": "value",
                "text": "41",
                "isTag": false
            },
            {
                "tag": "value-spaces",
                "text": "41  ",
                "isTag": false
            },
            {
                "tag": "series",
                "text": "fy",
                "isTag": true
            }
        ];
    }

    function test_canvas_metric_and_fit_boundary(data) {
        tryCompare(probe, "available", true);
        const size = data.isTag ? Theme.fontSizeCaption - 1 : Theme.fontSizeCaption + 1;
        const weight = data.isTag ? Font.Normal : Font.DemiBold;
        const padding = data.isTag ? 3 : 4;
        const context = probe.getContext("2d");
        context.font = chart.canvasFont(data.isTag ? "" : "600", size);
        const measured = context.measureText(data.text).width;
        verify(measured > 1, "Font metrics must be available");
        const width = measured + padding * 2;
        fuzzyCompare(chart.badgeBoxWidth(data.text, size, weight, padding), width, 0.01);
        const fits = chart.barLabelFit(width, data.isTag ? "" : data.text, data.isTag ? data.text : "");
        const tooNarrow = chart.barLabelFit(width - 0.05, data.isTag ? "" : data.text, data.isTag ? data.text : "");
        verify(data.isTag ? fits.tag : fits.value);
        verify(!(data.isTag ? tooNarrow.tag : tooNarrow.value));
    }
}
