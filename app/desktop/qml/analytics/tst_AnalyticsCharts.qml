// Qt Quick Test of the analytics charts: scales, bar labels and tags, legend, table and exports.
import QtQuick
import QtTest
import SsaConsultaRapida

TestCase {
    id: testCase

    name: "AnalyticsCharts"
    when: windowShown

    property var chart: null

    function cleanup() {
        if (chart)
            chart.destroy();
        chart = null;
    }

    function createChart(component) {
        chart = createTemporaryObject(component, testCase, {
            "width": 640,
            "height": 360
        });
        verify(chart !== null);
        waitForRendering(chart);
        return chart;
    }

    Component {
        id: simpleBarComponent

        SimpleBarChart {
            title: "Executadas"
            categories: ["SEE", ""]
            series: [
                {
                    "name": "SSAs",
                    "values": [5, null]
                }
            ]
        }
    }

    Component {
        id: stackedBarComponent

        StackedBarChart {
            categories: ["SEE", "MEL"]
            series: [
                {
                    "name": "Periodo",
                    "values": [3, 1]
                },
                {
                    "name": "Anteriores",
                    "values": [4, 2]
                }
            ]
        }
    }

    Component {
        id: taggedStackedBarComponent

        StackedBarChart {
            categories: ["SEE"]
            series: [
                {
                    "name": "Joao Silva Santos",
                    "tag": "JSS",
                    "values": [1]
                },
                {
                    "name": "Maria",
                    "tag": "M",
                    "values": [0]
                },
                {
                    "name": "IEE2",
                    "tag": "IEE2",
                    "values": [0]
                },
                {
                    "name": "Ana Costa",
                    "tag": "AC",
                    "values": [0]
                }
            ]
        }
    }

    Component {
        id: shortTaggedStackedBarComponent

        StackedBarChart {
            width: 640
            height: 360
            categories: ["Short", "Tall"]
            series: [
                {
                    "name": "Afra Person",
                    "tag": "AFRA",
                    "values": [1, 40]
                },
                {
                    "name": "LCC Person",
                    "tag": "LCC",
                    "values": [1, 60]
                }
            ]
        }
    }

    Component {
        id: shortTaggedGroupedBarComponent

        SimpleBarChart {
            width: 640
            height: 360
            categories: ["Short", "Tall"]
            series: [
                {
                    "name": "Afra Person",
                    "tag": "AFRA",
                    "values": [1, 100]
                },
                {
                    "name": "LCC Person",
                    "tag": "LCC",
                    "values": [1, 80]
                }
            ]
        }
    }

    Component {
        id: percentBarComponent

        PercentStackedBarChart {
            categories: ["202601"]
            series: [
                {
                    "name": "No prazo",
                    "values": [25]
                },
                {
                    "name": "Alerta",
                    "values": [75]
                }
            ]
        }
    }

    Component {
        id: totalOnlyBarComponent

        SimpleBarChart {
            categories: ["Ana", "Bruno"]
            series: [
                {
                    "key": "total",
                    "name": "Total",
                    "tag": "",
                    "values": [1, 2]
                }
            ]
        }
    }

    Component {
        id: trendLineComponent

        TrendLineChart {
            categories: ["Jan", "Fev", "Mar"]
            series: [
                {
                    "name": "Executadas",
                    "values": [10, null, 30],
                    "trendValues": [12, 20, 28]
                }
            ]
        }
    }

    function test_simple_bars_start_at_zero_and_keep_missing_values() {
        const item = createChart(simpleBarComponent);

        compare(item.chartType, "bar");
        verify(item.hasData);
        compare(item.axisMinimum, 0);
        compare(item.axisMaximum, 5);
        compare(item.tableRows.length, 2);
        compare(item.tableRows[0].category, "SEE");
        compare(item.tableRows[0].values[0], "5");
        compare(item.tableRows[1].category, "Nao atribuido");
        compare(item.tableRows[1].values[0], "Sem dado");
    }

    function test_stacked_bars_reconcile_series_totals() {
        const item = createChart(stackedBarComponent);

        compare(item.chartType, "stackedBar");
        compare(item.axisMinimum, 0);
        compare(item.axisMaximum, 7);
        compare(item.categoryTotal(0), 7);
        compare(item.categoryTotal(1), 3);
    }

    function test_stacked_bars_expose_series_tags_for_harness() {
        const item = createChart(taggedStackedBarComponent);

        compare(item.tagTextFor(0), "JSS");
        compare(item.tagTextFor(1), "M");
        compare(item.tagTextFor(2), "IEE2");
        compare(item.tagTextFor(3), "AC");
    }

    function test_short_bar_label_layout_keeps_value_above_tag() {
        const layout = createChart(simpleBarComponent).barSegmentLabelLayout(22, true, true);

        compare(layout.valuePlacement, "above");
        compare(layout.tagPlacement, "inside");
    }

    function test_tall_bar_label_layout_allows_both_inside() {
        const layout = createChart(simpleBarComponent).barSegmentLabelLayout(40, true, true);

        compare(layout.valuePlacement, "inside");
        compare(layout.tagPlacement, "inside");
    }

    function test_very_short_bar_label_layout_puts_tag_below() {
        const layout = createChart(simpleBarComponent).barSegmentLabelLayout(8, true, true);

        compare(layout.valuePlacement, "above");
        compare(layout.tagPlacement, "below");
    }

    function test_short_tagged_stacked_bars_render_with_values_and_tags() {
        const item = createChart(shortTaggedStackedBarComponent);

        compare(item.tagTextFor(0), "AFRA");
        compare(item.tagTextFor(1), "LCC");
        compare(item.showValueLabels, true);
        compare(item.showSeriesTags, true);
        compare(item.axisMaximum, 100);

        const segmentHeight = Math.max(1, Math.round(item.plotHeight / item.axisMaximum));
        const layout = item.barSegmentLabelLayout(segmentHeight, true, true);
        compare(layout.valuePlacement, "above");
        verify(layout.tagPlacement === "inside" || layout.tagPlacement === "below");
    }

    function test_short_tagged_grouped_bars_render_with_values_and_tags() {
        const item = createChart(shortTaggedGroupedBarComponent);

        compare(item.tagTextFor(0), "AFRA");
        compare(item.tagTextFor(1), "LCC");
        compare(item.axisMaximum, 100);

        const segmentHeight = Math.max(1, Math.round(item.plotHeight / item.axisMaximum));
        const layout = item.barSegmentLabelLayout(segmentHeight, true, true);
        compare(layout.valuePlacement, "above");
        verify(layout.tagPlacement === "inside" || layout.tagPlacement === "below");
    }

    // 2026-11-24, said to be the owner's (no written owner source, audit G1/G2 2026-12-08): an
    // export suggests a name with date and time, so it never overwrites the previous one; Windows
    // refuses ':' in a file name.
    function test_export_dialogs_suggest_a_timestamped_name_in_documents() {
        const suggested = Theme.suggestedExportFile("analise", "png");
        const fileName = suggested.substring(suggested.lastIndexOf("/") + 1);
        verify(suggested.startsWith("file:"), suggested);
        verify(/^analise-\d{4}-\d{2}-\d{2}_\d{2}-\d{2}-\d{2}\.png$/.test(fileName), fileName);
    }

    // Owner captures 2026-11-24: the tag below a short bar ("MP") sat on the category name ("IEE2").
    function test_tags_below_short_bars_stay_above_the_category_names() {
        const item = createChart(shortTaggedGroupedBarComponent);
        const canvas = findChildByObjectName(item, "analyticsChartCanvas");
        verify(canvas !== null);
        const layout = item.barSegmentLabelLayout(1, true, true);
        compare(layout.tagPlacement, "below");
        // barBadges seats a tag below a short bar at the bar bottom + 2.
        const tagBottom = canvas.topMargin + canvas.plotHeight + 2 + layout.tagBoxHeight;
        verify(canvas.categoryLabelTop >= tagBottom + 2, "category names start " + canvas.categoryLabelTop + ", tag ends " + tagBottom);

        // Without tags the names keep their place.
        const plain = createChart(simpleBarComponent);
        const plainCanvas = findChildByObjectName(plain, "analyticsChartCanvas");
        compare(plainCanvas.categoryLabelTop, plainCanvas.topMargin + plainCanvas.plotHeight + 8);
    }

    function test_percent_bars_use_fixed_scale_and_normalized_values() {
        const item = createChart(percentBarComponent);

        compare(item.chartType, "percentStackedBar");
        compare(item.axisMinimum, 0);
        compare(item.axisMaximum, 100);
        compare(item.normalizedValue(0, 0), 25);
        compare(item.normalizedValue(0, 1), 75);
    }

    function test_single_total_series_hides_tags() {
        const item = createChart(totalOnlyBarComponent);

        compare(item.tagTextFor(0), "");
    }

    function test_chart_exposes_png_svg_and_csv_export_invokables() {
        const item = createChart(simpleBarComponent);

        compare(typeof item.savePng, "function");
        compare(typeof item.saveSvg, "function");
        compare(typeof item.saveCsv, "function");
    }

    function test_export_path_decodes_dialog_urls() {
        const item = createChart(simpleBarComponent);

        // "ana" below is a fictional user (scripts/checks/personal_data.py skips each line marked personal-data: example)
        compare(item.localExportPath("file:///C:/Users/ana/Meus%20Graficos/ssa.png"), "C:/Users/ana/Meus Graficos/ssa.png"); // personal-data: example
        compare(item.localExportPath("file:///home/ana/ssa%20chart.png"), "/home/ana/ssa chart.png"); // personal-data: example
        compare(item.localExportPath(""), "");
        compare(item.localExportPath("https://example.invalid/report.csv"), "");
        compare(item.ensureExportExtension("C:/tmp/chart", "png"), "C:/tmp/chart.png");
        compare(item.ensureExportExtension("C:/tmp/chart.PNG", "png"), "C:/tmp/chart.PNG");
    }

    function test_csv_export_matches_visible_table_and_neutralizes_formulas() {
        const item = createChart(simpleBarComponent);
        item.categories = ["SEE, Norte", "=SUM(A1:A2)"];
        item.series = [
            {
                "name": "Serie \"A\"",
                "values": [0, null]
            }
        ];
        item.refresh();

        let exportedPath = "";
        let exportedContent = "";
        // Owner 2026-12-04: the writer runs on a worker and answers through done.
        item.fileWriter = function (path, content, done) {
            exportedPath = path;
            exportedContent = content;
            done(true);
        };
        item.saveCsv("C:/tmp/relatorio");

        compare(exportedPath, "C:/tmp/relatorio.csv");
        compare(exportedContent, "\uFEFFCategoria,\"Serie \"\"A\"\"\"\r\n\"SEE, Norte\",0\r\n\"'=SUM(A1:A2)\",Sem dado\r\n");
    }

    function test_table_formats_multiline_categories_and_uses_measured_widths() {
        const item = createChart(simpleBarComponent);
        item.tableVisible = true;
        waitForRendering(item);
        const table = findChildByObjectName(item, "analyticsChartTable");

        verify(table !== null);
        compare(table.displayCategory("IEE\nIEE2"), "IEE / IEE2");
        verify(table.categoryColumnWidth >= table.minimumCategoryColumnWidth);
        verify(table.tableWidth >= table.width);
    }

    function findChildByObjectName(parentItem, objectName) {
        if (parentItem === null || parentItem === undefined)
            return null;
        if (parentItem.objectName === objectName)
            return parentItem;
        const children = parentItem.children;
        for (let index = 0; index < children.length; ++index) {
            const found = findChildByObjectName(children[index], objectName);
            if (found !== null)
                return found;
        }
        return null;
    }

    function test_export_grabs_full_card_snapshot() {
        const item = createChart(shortTaggedStackedBarComponent);
        item.title = "AFRA/LCC Export";

        const snapshot = findChildByObjectName(item, "analyticsChartSnapshot");
        const canvas = findChildByObjectName(item, "analyticsChartCanvas");
        verify(snapshot !== null);
        verify(canvas !== null);

        // Owner 2026-11-23: the export draws a copy of the whole card (light or dark, 2x) so the
        // screen never changes; the copy only lives during the grab.
        // Owner 2026-12-04: the copy is grabbed here and the writer gets it as the context.
        let grabbed = null;
        item.imageWriter = function (target, image, path, done) {
            grabbed = {
                "name": target.objectName,
                "width": target.width,
                "height": target.height,
                "isCanvas": target === canvas
            };
            done(path.length > 0);
        };
        item.savePng("C:/tmp/analytics-export-test.png");
        tryVerify(() => grabbed !== null, 3000); // after the copy has drawn its plot
        compare(grabbed.name, "analyticsChartExportSnapshot");
        compare(grabbed.width, snapshot.width);
        compare(grabbed.height, snapshot.height);
        verify(!grabbed.isCanvas);
    }

    function test_export_copy_uses_the_chosen_palette_at_twice_the_canvas_pixels() {
        const item = createChart(shortTaggedStackedBarComponent);
        item.title = "AFRA/LCC Export";
        const snapshot = findChildByObjectName(item, "analyticsChartSnapshot");
        const screenColor = String(snapshot.color);
        item.exportColors = Theme.palettes["classico"];

        let grabbed = null;
        item.imageWriter = function (target, image, path, done) {
            const exportCanvas = findChildByObjectName(target, "analyticsChartExportCanvas");
            grabbed = {
                "color": String(target.color),
                "renderScale": target.renderScale,
                "canvasFound": exportCanvas !== null
            };
            done(true);
        };
        item.savePng("C:/tmp/analytics-export-test.png");
        tryVerify(() => grabbed !== null, 3000); // after the copy has drawn its plot
        compare(grabbed.color, String(Qt.color(Theme.palettes["classico"].panel)));
        compare(grabbed.renderScale, 2);
        verify(grabbed.canvasFound);
        compare(String(snapshot.color), screenColor); // the screen kept its theme
        tryVerify(() => findChildByObjectName(item, "analyticsChartExportSnapshot") === null, 1000); // dropped
    }

    // Seen in an exported PNG 2026-12-28: the legend started on the left border of the image.
    function test_export_copy_has_a_margin_and_the_screen_keeps_none() {
        const item = createChart(shortTaggedStackedBarComponent);
        compare(findChildByObjectName(item, "analyticsChartLegend").mapToItem(findChildByObjectName(item, "analyticsChartSnapshot"), 0, 0).x, 0);
        let legend = null;
        item.imageWriter = function (target, image, path, done) {
            const box = findChildByObjectName(target, "analyticsChartLegend");
            const topLeft = box.mapToItem(target, 0, 0);
            legend = {
                "left": topLeft.x,
                "right": target.width - topLeft.x - box.width,
                "bottom": target.height - topLeft.y - box.height
            };
            done(true);
        };
        item.savePng("C:/tmp/analytics-export-test.png");
        tryVerify(() => legend !== null, 3000); // after the copy has drawn its plot
        compare(legend.left, Theme.cardGap);
        compare(legend.right, Theme.cardGap);
        verify(legend.bottom >= Theme.cardGap, "bottom " + legend.bottom);
    }

    // External review 2026-12-28: in a low card the margin pushed the legend out of the image.
    function test_export_of_a_low_card_keeps_the_whole_legend() {
        const item = createChart(shortTaggedStackedBarComponent);
        item.title = "AFRA/LCC Export";
        item.height = 200;
        waitForRendering(item);
        let bottom = null;
        item.imageWriter = function (target, image, path, done) {
            const box = findChildByObjectName(target, "analyticsChartLegend");
            bottom = target.height - box.mapToItem(target, 0, 0).y - box.implicitHeight;
            done(true);
        };
        item.savePng("C:/tmp/analytics-export-test.png");
        tryVerify(() => bottom !== null, 3000); // after the copy has drawn its plot
        verify(bottom >= Theme.cardGap, "bottom " + bottom);
    }

    function test_export_snapshot_taller_than_plot_canvas() {
        const item = createChart(shortTaggedStackedBarComponent);
        item.title = "AFRA/LCC Export";

        const snapshot = findChildByObjectName(item, "analyticsChartSnapshot");
        const canvas = findChildByObjectName(item, "analyticsChartCanvas");
        verify(snapshot !== null);
        verify(canvas !== null);
        verify(snapshot.height > canvas.height);
    }

    Component {
        id: manyCategoryBarComponent

        SimpleBarChart {
            categories: ["A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M", "N", "O", "P", "Q", "R", "S", "T", "U", "V", "W", "X", "Y", "Z", "AA"]
            series: [
                {
                    "name": "SSAs",
                    "values": [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27]
                }
            ]
        }
    }

    function test_bar_badges_are_drawn_only_when_they_fit_the_bar() {
        const item = createChart(manyCategoryBarComponent);

        // A 10 px bar cannot hold a value or a login badge; a 200 px bar holds both.
        const narrow = item.barLabelFit(10, "41", "albertov");
        compare(narrow.value, false);
        compare(narrow.tag, false);
        const wide = item.barLabelFit(200, "41", "albertov");
        compare(wide.value, true);
        compare(wide.tag, true);
        // At the boundary: a badge exactly as wide as the bar fits, one pixel narrower bar does not.
        const exact = item.badgeWidthFor("41");
        compare(item.barLabelFit(exact, "41", "").value, true);
        compare(item.barLabelFit(exact - 1, "41", "").value, false);
        // No tag text never fits: nothing to draw.
        compare(item.barLabelFit(200, "41", "").tag, false);
    }

    function test_many_categories_keep_value_labels_enabled() {
        const item = createChart(manyCategoryBarComponent);

        compare(item.categories.length, 27);
        compare(item.axisMaximum, 27);
        compare(item.showValueLabels, true);
    }

    function test_line_chart_uses_automatic_scale_and_keeps_gap() {
        const item = createChart(trendLineComponent);

        compare(item.chartType, "trendLine");
        compare(item.axisMinimum, 10);
        compare(item.axisMaximum, 30);
        compare(item.valueAt(0, 1), null);
        compare(item.valueAt(0, 2), 30);
        compare(item.trendValueAt(0, 1), 20);
    }

    function test_resize_updates_canvas_without_changing_data_contract() {
        const item = createChart(simpleBarComponent);
        const originalWidth = item.plotWidth;

        item.width = 420;
        waitForRendering(item);

        verify(item.plotWidth < originalWidth);
        compare(item.tableRows[0].values[0], "5");
    }

    function test_refresh_rebuilds_derived_models_after_in_place_update() {
        const item = createChart(simpleBarComponent);

        item.series[0].values[0] = 9;
        item.refresh();

        tryCompare(item, "axisMaximum", 9);
        compare(item.tableRows[0].values[0], "9");
    }

    Component {
        id: partlyMissingGroupedBarComponent

        SimpleBarChart {
            categories: ["Both", "One"]
            series: [
                {
                    "name": "Ana",
                    "values": [5, null]
                },
                {
                    "name": "Bia",
                    "values": [3, 4]
                }
            ]
        }
    }

    Component {
        id: manyPeopleBarComponent

        SimpleBarChart {
            categories: ["IEE2", "IEE3"]
            series: testCase.peopleSeries(14)
        }
    }

    function peopleSeries(count) {
        const series = [];
        for (let index = 0; index < count; ++index)
            series.push({
                "name": "Pessoa Com Nome Comprido Numero " + (index + 1),
                "values": [index + 1, null]
            });
        return series;
    }

    function test_grouped_bars_give_missing_values_no_slot() {
        const item = createChart(partlyMissingGroupedBarComponent);
        const canvas = findChildByObjectName(item, "analyticsChartCanvas");
        verify(canvas !== null);
        tryVerify(() => canvas.hitRegions.length === 3);

        const both = canvas.hitRegions.filter(region => region.categoryIndex === 0);
        const one = canvas.hitRegions.filter(region => region.categoryIndex === 1);
        console.info("grouped bar slots: both=" + both.map(region => region.width).join("/") + " one=" + one.map(region => region.width).join("/"));
        compare(both.length, 2);
        compare(one.length, 1);
        compare(one[0].seriesIndex, 1);
        // Bia is alone in the second category, so her bar takes the whole group.
        fuzzyCompare(one[0].width, both[0].width * 2, 0.5);
    }

    // 2026-11-16, said to be the owner's (no written owner source, audit G1/G2 2026-12-08): the
    // legend showed only the color; it now carries the bar tag (initials).
    function test_legend_entries_carry_the_bar_tags() {
        const tagged = createChart(taggedStackedBarComponent).legendEntries;
        compare(tagged.length, 4);
        compare(tagged[0].tag, "JSS");
        compare(tagged[1].tag, "M");
        compare(tagged[2].tag, "IEE2");
        compare(tagged[3].tag, "AC");

        const total = createChart(totalOnlyBarComponent).legendEntries;
        compare(total[0].tag, "");
    }

    // 2026-12-24: a monthly model carries trend values whatever the chart; only the line chart draws
    // the dotted line, and the legend of the bars named it too.
    function test_the_legend_names_the_trend_only_where_it_is_drawn() {
        const item = createChart(trendLineComponent);
        compare(item.legendEntries[0].hasTrend, true);
        for (const type of ["bar", "stackedBar", "percentStackedBar"]) {
            item.chartType = type;
            compare(item.legendEntries[0].hasTrend, false, type);
        }
    }

    function test_multi_row_legend_grows_the_card() {
        const oneRow = createChart(stackedBarComponent);
        const oneRowLegend = findChildByObjectName(oneRow, "analyticsChartLegend");
        verify(oneRowLegend !== null);
        console.info("one-row legend: implicitHeight=" + oneRowLegend.implicitHeight + " card implicitHeight=" + oneRow.implicitHeight);
        compare(oneRow.implicitHeight, 380);

        const item = createChart(manyPeopleBarComponent);
        const legend = findChildByObjectName(item, "analyticsChartLegend");
        verify(legend !== null);
        tryVerify(() => legend.implicitHeight > oneRowLegend.implicitHeight);
        item.height = item.implicitHeight;
        waitForRendering(item);
        const legendBottom = legend.mapToItem(item, 0, legend.implicitHeight).y;
        const colors = item.legendEntries.map(entry => String(entry.color));
        const distinctColors = colors.filter((color, index) => colors.indexOf(color) === index).length;
        console.info("multi-row legend: width=" + legend.width + " implicitHeight=" + legend.implicitHeight + " card implicitHeight=" + item.implicitHeight + " legendBottom=" + legendBottom + " cardHeight=" + item.height + " distinctColors=" + distinctColors + "/" + colors.length);

        compare(item.implicitHeight, 380 + legend.implicitHeight - oneRowLegend.implicitHeight);
        verify(legendBottom <= item.height, "legend ends at " + legendBottom + " in a card of " + item.height);
    }

    Component {
        id: hundredsBarComponent

        SimpleBarChart {
            categories: ["IEE1", "IEE3"]
            series: [
                {
                    "name": "SSAs",
                    "values": [324, 333]
                }
            ]
        }
    }

    function test_axis_marks_are_round_numbers_data() {
        return [
            {
                "tag": "hundreds",
                "minimum": 0,
                "maximum": 333,
                "marks": "0 50 100 150 200 250 300"
            },
            {
                "tag": "few",
                "minimum": 0,
                "maximum": 5,
                "marks": "0 1 2 3 4 5"
            },
            {
                "tag": "one",
                "minimum": 0,
                "maximum": 1,
                "marks": "0 1"
            },
            {
                "tag": "percent",
                "minimum": 0,
                "maximum": 100,
                "marks": "0 20 40 60 80 100"
            },
            {
                "tag": "line",
                "minimum": 10,
                "maximum": 30,
                "marks": "10 15 20 25 30"
            },
            {
                "tag": "fractions",
                "minimum": 0,
                "maximum": 2.5,
                "marks": "0 0.5 1 1.5 2 2.5"
            }
        ];
    }

    // Owner capture 2026-12-08: a count of SSAs up to 333 had the marks 266.4, 199.8, 133.2 and
    // 66.6, and one up to 1 had 0.8, 0.6, 0.4 and 0.2.
    function test_axis_marks_are_round_numbers(data) {
        const item = createChart(hundredsBarComponent);
        const canvas = findChildByObjectName(item, "analyticsChartCanvas");
        verify(canvas !== null);
        compare(canvas.axisMarkValues(data.minimum, data.maximum).map(value => canvas.formatNumber(value)).join(" "), data.marks);
    }

    // The alpha of the pixels the chart canvas painted in a rectangle, read back from its surface.
    function paintedAlpha(canvas, x, y, width, height) {
        const surface = canvas.children[0];
        verify(typeof surface.getContext === "function");
        const pixels = surface.getContext("2d").getImageData(x, y, width, height).data;
        const alpha = [];
        for (let index = 3; index < pixels.length; index += 4)
            alpha.push(pixels[index]);
        return alpha;
    }

    // Owner capture 2026-12-08: grid lines blurred over two pixel rows, one of them sharp.
    function test_grid_lines_fill_one_pixel_row() {
        const item = createChart(hundredsBarComponent);
        const canvas = findChildByObjectName(item, "analyticsChartCanvas");
        verify(canvas !== null);
        tryVerify(() => canvas.axisMarks !== undefined && canvas.axisMarks.length > 0);
        compare(canvas.axisMarks.map(mark => mark.value), [0, 50, 100, 150, 200, 250, 300]);
        // The scale stays the one of the data: only the marks moved.
        compare(item.axisMaximum, 333);
        // A column of the plot left of the first bar: only grid lines cross it.
        const column = paintedAlpha(canvas, canvas.leftMargin + 2, 0, 1, Math.floor(canvas.height));
        let offRow = 0;
        for (const mark of canvas.axisMarks) {
            const exact = canvas.yFor(mark.value, 0, 333);
            const row = Math.floor(mark.y);
            verify(Math.abs(mark.y - exact) <= 0.5, "mark " + mark.value + " at " + mark.y + " for " + exact);
            compare(column.slice(row - 1, row + 2), [0, 255, 0], "rows around the line of " + mark.value);
            if (Math.abs(exact - row - 0.5) > 0.01)
                ++offRow;
        }
        verify(offRow > 0, "every line of this chart was on the middle of a row already");
    }

    // Owner captures 2026-12-08: a chart with nothing to plot drew an axis from 0 to 1 ("1",
    // "0.8") and its grid lines behind the text that says there is no data.
    function test_chart_without_data_draws_no_axes_and_no_grid() {
        const item = createChart(hundredsBarComponent);
        const canvas = findChildByObjectName(item, "analyticsChartCanvas");
        verify(canvas !== null);
        tryVerify(() => canvas.hitRegions.length === 2);
        verify(paintedAlpha(canvas, 0, 0, Math.floor(canvas.width), Math.floor(canvas.height)).some(alpha => alpha > 0), "a chart with data left its canvas blank");

        item.series = [
            {
                "name": "SSAs",
                "values": [null, null]
            }
        ];
        tryVerify(() => !item.hasData && canvas.hitRegions.length === 0);
        verify(paintedAlpha(canvas, 0, 0, Math.floor(canvas.width), Math.floor(canvas.height)).every(alpha => alpha === 0), "a chart without data painted on its canvas");
    }

    // Render audit 2026-12-08 (N01): the axis named every other bar although each name fit its
    // bar, and began at the second bar.
    function test_category_names_skip_only_without_room_and_start_at_the_first_bar() {
        const item = createChart(hundredsBarComponent);
        const canvas = findChildByObjectName(item, "analyticsChartCanvas");
        verify(canvas !== null);
        const names = [];
        const values = [];
        for (let index = 0; index < 16; ++index) {
            names.push("N" + index);
            values.push(16 - index);
        }
        item.categories = names;
        item.series = [
            {
                "name": "SSAs",
                "values": values
            }
        ];
        tryCompare(canvas, "categoryCount", 16);
        const slot = canvas.plotWidth / 16;
        verify(slot > 20 && slot < 70, "this chart needs bars narrower than 70 px: " + slot);
        const everyBar = canvas.categoryLabelIndices(canvas.categoryLabelStride(slot - 13));
        compare(everyBar.length, 16);
        compare(everyBar[0], 0);
        // Names of two slots: every other bar, from the first one.
        compare(canvas.categoryLabelIndices(canvas.categoryLabelStride(2 * slot - 13)), [0, 2, 4, 6, 8, 10, 12, 14]);
    }

    Component {
        id: unavailableCardComponent

        AnalyticsChartCard {
            width: 560
            height: preferredCardHeight
            title: "Estoque SPG"
            chartModel: ({
                    "available": false,
                    "unavailableReason": "histórico de capturas indisponível",
                    "qualityText": "histórico de capturas indisponível"
                })
        }
    }

    Component {
        id: zeroValuesTableComponent

        AnalyticsChartTable {
            width: 480
            categoryHeader: "Categoria"
            headers: ["Série", "Valor"]
            leftAlignedColumns: [0]
            rows: [
                {
                    "category": "IEE1",
                    "values": ["Executadas", "0"]
                }
            ]
        }
    }

    // External review 2026-12-28: with the window open, a larger letter grew the texts of the table
    // and not its columns, and the texts were cut.
    function test_table_columns_follow_the_letter_size() {
        const table = createTemporaryObject(zeroValuesTableComponent, testCase.Window.window.contentItem);
        verify(table !== null && table.visible);
        const category = table.categoryColumnWidth;
        const value = table.measuredValueColumnWidths[0];
        table.fontSize = 40;
        verify(table.categoryColumnWidth > category, table.categoryColumnWidth + " of " + category);
        verify(table.measuredValueColumnWidths[0] > value, table.measuredValueColumnWidths[0] + " of " + value);
    }

    // Pictures of 2026-12-28: a chart with no data drew its title in the middle of the card and its
    // message over the lower border, after the same reason in red.
    function test_a_chart_with_no_data_says_why_inside_its_card() {
        const card = createTemporaryObject(unavailableCardComponent, testCase.Window.window.contentItem);
        verify(card !== null && card.unavailable);
        const texts = [];
        const collect = item => {
            for (const child of item.children) {
                if (child.visible && child.text !== undefined && String(child.text).length > 0)
                    texts.push(child);
                collect(child);
            }
        };
        tryVerify(() => {
            texts.length = 0;
            collect(card);
            return texts.length === 2 && texts[0].height > 0 && texts[1].height > 0;
        });
        compare(texts.map(item => item.text), ["Estoque SPG", "Indisponível: histórico de capturas indisponível"]);
        for (const item of texts) {
            const top = item.mapToItem(card, 0, 0).y;
            verify(top >= Theme.cardGap - 1, item.text + " at " + top);
            verify(top + item.height <= card.height - Theme.cardGap + 1, item.text + " ends at " + (top + item.height) + " of " + card.height);
        }
        verify(texts[0].mapToItem(card, 0, 0).y < card.height / 4, "the title is at the top");
    }

    // Owner 2026-12-16 (P177 (5)): text columns listed in leftAlignedColumns align left while
    // numeric value columns stay right-aligned.
    function test_table_aligns_text_columns_left_and_numeric_columns_right() {
        // Column 1 ("Valor") is not listed in leftAlignedColumns: it keeps the right alignment every
        // table column had before. The cells themselves are not built here: a TestCase is
        // invisible, so the table builds no cell under it; tst_CustomAnalysisForm checks the cells
        // of the real zero-values table.
        const zeroTable = createTemporaryObject(zeroValuesTableComponent, testCase);
        verify(zeroTable !== null);
        compare(zeroTable.columnAlignment(0), Text.AlignLeft);
        compare(zeroTable.columnAlignment(1), Text.AlignRight);
        const chartTable = createTemporaryObject(zeroValuesTableComponent, testCase, {
            "leftAlignedColumns": []
        });
        compare(chartTable.columnAlignment(0), Text.AlignRight);
    }
}
