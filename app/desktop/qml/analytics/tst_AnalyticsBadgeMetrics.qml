// Qt Quick Test of the chart badge metrics: badge width and label fit follow canvas metrics.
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
