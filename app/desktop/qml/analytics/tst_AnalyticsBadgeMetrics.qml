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

    function chartOfSeries(count) {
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
        return canvas;
    }

    // Owner 2026-12-08 (item 20): past the 12th series each round turns the hue a little and
    // alternates a darker and a lighter shade.
    function test_series_past_the_palette_turn_the_hue_and_alternate_darker_and_lighter() {
        const size = Theme.chartSeriesColors.length;
        const canvas = chartOfSeries(size * 3);
        const base = Qt.color(Theme.chartSeriesColors[0]);
        const firstRound = Qt.color(canvas.seriesColor(size));
        const secondRound = Qt.color(canvas.seriesColor(size * 2));
        verify(firstRound.hslLightness < base.hslLightness, "first round " + firstRound);
        verify(secondRound.hslLightness > base.hslLightness, "second round " + secondRound);
        // 14 degrees a round, within what a color of 8 bits a channel can tell.
        fuzzyCompare(((firstRound.hslHue - base.hslHue + 1) % 1) * 360, 14, 2);
        fuzzyCompare(((secondRound.hslHue - base.hslHue + 1) % 1) * 360, 28, 2);
    }

    // Owner 2026-12-08 (item 20): always at a medium luminance (the WCAG band of the canvas is an
    // assumed reading of "luminancia media", not asked to the owner). The shades of before sank into
    // the panel (series 23 was #223659 on the catppuccin panel #333241, and white on classico).
    function test_series_past_the_palette_stand_out_on_every_panel() {
        const size = Theme.chartSeriesColors.length;
        const canvas = chartOfSeries(size * 5);
        const themes = ["catppuccin", "ssa-dark", "classico"];
        const seen = {};
        for (let index = 0; index < size * 5; ++index) {
            const color = String(canvas.seriesColor(index)).toLowerCase();
            verify(seen[color] === undefined, "series " + index + " repeats the color " + color + " of series " + seen[color]);
            seen[color] = index;
            if (index < size) {
                compare(color, Theme.chartSeriesColors[index]);
                continue;
            }
            const luminance = Theme.wcagLuminance(color);
            // A color of 8 bits a channel lands a little off the band the shade was made for.
            verify(luminance > canvas.seriesLuminanceMin - 0.005 && luminance < canvas.seriesLuminanceMax + 0.005, "series " + index + " " + color + " luminance " + luminance);
            for (const theme of themes) {
                const contrast = Theme.contrastRatio(color, Theme.palettes[theme].panel);
                verify(contrast >= 1.5, "series " + index + " " + color + " on " + theme + ": " + contrast);
            }
        }
    }

    Component {
        id: labelChart

        AnalyticsChartCanvas {
            width: 800
            height: 360
            chartType: "bar"
            categories: ["A"]
            series: []
        }
    }

    function taggedSeries(values) {
        return values.map((value, index) => ({
                    "name": "S" + index,
                    "tag": "WWWW",
                    "values": [value]
                }));
    }

    // A canvas of one category whose count grouped bars are drawn barWidth wide, painted.
    function narrowBarChart(properties, count, barWidth) {
        const canvas = createTemporaryObject(labelChart, testCase, properties);
        verify(canvas !== null);
        canvas.width = (barWidth + 2) * count / 0.72 + canvas.leftMargin + canvas.rightMargin;
        tryVerify(() => canvas.hitRegions.length === count && Math.abs(canvas.hitRegions[0].labelWidth - barWidth) < 0.01);
        return canvas;
    }

    // The texts of two badges that share a pixel; empty when no badge sits on another.
    function badgesOnEachOther(canvas) {
        const boxes = [];
        for (const bar of canvas.hitRegions) {
            if (bar.valueBox)
                boxes.push(bar.valueBox);
            if (bar.tagBox)
                boxes.push(bar.tagBox);
        }
        for (let first = 0; first < boxes.length; ++first) {
            for (let second = first + 1; second < boxes.length; ++second) {
                const one = boxes[first];
                const other = boxes[second];
                if (one.x < other.x + other.width && other.x < one.x + one.width && one.y < other.y + other.height && other.y < one.y + one.height)
                    return one.text + " on " + other.text;
            }
        }
        return "";
    }

    // Owner 2026-12-08 (item 20): "em alguns somem os labels e em outros nao". A badge wider than
    // its bar was not drawn. It is now, at the chart text size, above the top of its bar.
    function test_a_badge_wider_than_its_bar_is_drawn_above_the_bar() {
        const series = taggedSeries([100, 200, 300, 400]);
        series.push({
            "name": "tall",
            "tag": "",
            "values": [1000]
        });
        // No number of three digits and no tag fits a 6 px bar.
        const canvas = narrowBarChart({
            "fontSize": Theme.fontSizeTitle,
            "series": series
        }, 5, 6);
        for (const bar of canvas.hitRegions) {
            const value = canvas.formattedValue(bar.value);
            verify(bar.valueBox !== null, "value " + value);
            fuzzyCompare(bar.valueBox.width, canvas.badgeBoxWidth(value, Theme.fontSizeTitle + 1, Font.DemiBold, 4), 0.01);
            verify(bar.valueBox.width > bar.labelWidth);
            verify(bar.valueBox.y + bar.valueBox.height <= bar.y, "value " + value + " at " + bar.valueBox.y + ", bar top " + bar.y);
            if (canvas.seriesTag(bar.seriesIndex).length === 0)
                continue;
            verify(bar.tagBox !== null, "tag of " + value);
            fuzzyCompare(bar.tagBox.width, canvas.badgeBoxWidth("WWWW", Theme.fontSizeTitle - 1, Font.Normal, 3), 0.01);
            verify(bar.tagBox.y + bar.tagBox.height <= bar.y, "tag of " + value + " at " + bar.tagBox.y + ", bar top " + bar.y);
        }
        compare(badgesOnEachOther(canvas), "");
    }

    // Bars that reach the top of the plot leave room above for one badge: the others come down
    // into their own bar, and still no badge sits on another.
    function test_badges_without_room_above_come_down_into_their_own_bar() {
        const canvas = narrowBarChart({
            "series": taggedSeries([888, 888, 888, 888])
        }, 4, 6);
        let above = 0;
        for (const bar of canvas.hitRegions) {
            for (const box of [bar.valueBox, bar.tagBox]) {
                verify(box !== null, "a badge of series " + bar.seriesIndex);
                if (box.y + box.height <= bar.y)
                    ++above;
                else
                    verify(box.y >= bar.y && box.y + box.height <= bar.bottom, box.text + " at " + box.y + ", bar " + bar.y + " to " + bar.bottom);
            }
        }
        verify(above > 0 && above < 8, above + " badges above their bar");
        compare(badgesOnEachOther(canvas), "");
    }

    // Owner 2026-12-08 (C-Q1): never hidden, and none on top of another. Assumed reading of
    // 'so nao da para nao ver', not asked to the owner: the last resort draws even if it overlaps.
    // A short canvas of many narrow bars has no free place for every badge: each one is still
    // drawn, above its bar or in it.
    function test_badges_without_a_free_place_are_drawn_anyway() {
        const values = [];
        for (let index = 0; index < 12; ++index)
            values.push(888);
        const canvas = narrowBarChart({
            "height": 120,
            "series": taggedSeries(values)
        }, 12, 6);
        for (const bar of canvas.hitRegions) {
            for (const box of [bar.valueBox, bar.tagBox]) {
                verify(box !== null, "a badge of series " + bar.seriesIndex);
                verify(box.y + box.height <= bar.y || (box.y >= bar.y && box.y + box.height <= bar.bottom), box.text + " at " + box.y + ", bar " + bar.y + " to " + bar.bottom);
            }
        }
        verify(badgesOnEachOther(canvas) !== "", "every badge found a free place: the case does not reach the last resort");
    }

    // A "0" badge of an empty segment sat on the numbers of the others, and the number of a short
    // segment was painted where the next segment covers it.
    function test_stacked_bars_number_every_segment_with_ssas_and_none_on_another_segment() {
        const canvas = createTemporaryObject(labelChart, testCase, {
            "chartType": "stackedBar",
            "categories": ["A", "B"],
            "series": [
                {
                    "name": "tall",
                    "values": [60, 200]
                },
                {
                    "name": "short in the middle",
                    "values": [1, 0]
                },
                {
                    "name": "empty",
                    "values": [0, 0]
                },
                {
                    "name": "short on top",
                    "values": [2, 0]
                }
            ]
        });
        verify(canvas !== null);
        tryVerify(() => canvas.hitRegions.length === 8 && canvas.hitRegions[0].valueBox !== undefined);
        const column = canvas.hitRegions.filter(bar => bar.categoryIndex === 0);
        const tall = column[0];
        const middle = column[1].valueBox;
        const top = column[3].valueBox;
        verify(tall.valueBox.y >= tall.y && tall.valueBox.y + tall.valueBox.height <= tall.bottom, "60 at " + tall.valueBox.y);
        compare(column[2].valueBox, null);
        // Above the whole column, in the order of the segments.
        verify(middle.y + middle.height <= column[3].y, "1 at " + middle.y + ", column top " + column[3].y);
        verify(top.y + top.height <= middle.y, "2 at " + top.y + ", 1 at " + middle.y);
        compare(canvas.hitRegions.filter(bar => bar.categoryIndex === 1).map(bar => bar.valueBox === null), [false, true, true, true]);
        compare(badgesOnEachOther(canvas), "");
    }

    // A badge that fits its bar stays where it was: in the bar, or right above a short one.
    function test_grouped_bars_keep_the_number_above_a_short_bar() {
        const canvas = createTemporaryObject(labelChart, testCase, {
            "series": [
                {
                    "name": "tall",
                    "values": [60]
                },
                {
                    "name": "short",
                    "values": [1]
                },
                {
                    "name": "zero",
                    "values": [0]
                }
            ]
        });
        verify(canvas !== null);
        tryVerify(() => canvas.hitRegions.length === 3 && canvas.hitRegions[0].valueBox !== undefined);
        const bars = canvas.hitRegions;
        const aboveGap = canvas.resolveBarSegmentLabelLayout(1, true, false).valueBoxHeight + 4;
        compare(bars[0].valueBox.y, bars[0].y + 2);
        compare(bars[1].valueBox.y, bars[1].y - aboveGap);
        compare(bars[2].valueBox.y, bars[2].y - aboveGap);
        compare(bars[2].valueBox.text, "0");
    }
}
