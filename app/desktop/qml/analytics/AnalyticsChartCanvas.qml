// Plot area of a chart: draws bars, stacked bars, percent bars or lines with axes, value labels
// and series tags, and reports the bar or point under the pointer.
import QtQuick
import SsaConsultaRapida

Item {
    id: root

    required property string chartType
    required property var categories
    required property var series
    property var trendValues: []
    property string xAxisTitle: ""
    property string yAxisTitle: ""
    property string valueSuffix: ""
    property bool showValueLabels: true
    property bool showSeriesTags: true
    property int tickCount: 5
    property int modelRevision: 0
    // PNG export: another palette, and twice the pixels in the same logical size.
    property var colors: Theme.palette
    property real renderScale: 1
    // Axis, category and badge text; the margins grow with it.
    property int fontSize: Theme.fontSizeCaption
    readonly property real fontScale: fontSize / Theme.fontSizeCaption

    readonly property int categoryCount: listCount(categories)
    readonly property int seriesCount: listCount(series)
    readonly property bool hasData: modelRevision >= 0 && computeHasData()
    readonly property real axisMinimum: modelRevision >= 0 ? calculateAxisMinimum() : 0
    readonly property real axisMaximum: modelRevision >= 0 ? calculateAxisMaximum() : 0
    readonly property real plotWidth: Math.max(0, width - leftMargin - rightMargin)
    readonly property real plotHeight: Math.max(0, height - topMargin - bottomMargin)
    readonly property real leftMargin: (yAxisTitle.length > 0 ? 62 : 50) * fontScale
    readonly property real rightMargin: 16
    readonly property real topMargin: 18 * fontScale
    // A tag that does not fit a short bar goes below it (resolveBarSegmentLabelLayout); the
    // category names start one tag row lower so the two never overlap (owner captures, 2026-11-24).
    readonly property real tagRowHeight: showSeriesTags && seriesCount >= 2 ? barLabelMetrics().tagBoxHeight + 4 : 0
    readonly property real bottomMargin: (xAxisTitle.length > 0 ? 58 : 46) * fontScale + tagRowHeight
    readonly property real categoryLabelTop: topMargin + plotHeight + 8 + tagRowHeight
    // A lone series keeps the theme accent; several need colors that tell them apart.
    readonly property var defaultColors: seriesCount === 1 ? [colors.accent] : Theme.chartSeriesColors
    // Owner 2026-12-08 (item 20): series past the palette stay at a medium luminance. The WCAG
    // band below is an assumed reading of "luminancia media", not asked to the owner; it was
    // measured: inside it every bar has a contrast of 1.5 or more against the panel of
    // catppuccin, ssa-dark and classico.
    readonly property real seriesLuminanceMin: 0.09
    readonly property real seriesLuminanceMax: 0.55
    // The colors of the series past the palette, by palette color and round, as seriesColor
    // makes them.
    property var shadedColors: ({})
    // The bars of the last paint; each keeps the badges drawn for it (valueBox, tagBox: null
    // only when the bar asks for none).
    property var hitRegions: []
    // Badge text widths of the current paint, by font and text: a dense chart measures the same
    // few texts thousands of times.
    property var textWidths: ({})
    // The Y marks of the last paint (value and line position); empty without data.
    property var axisMarks: []
    property real paintedWidth: 0
    property real paintedHeight: 0

    signal hovered(int categoryIndex, int seriesIndex, real pointerX, real pointerY)
    // The plot is in the canvas image: an export grabs only after this.
    signal painted

    // Measure with the drawing context so font fallback and glyph advances match the badge.
    function badgeBoxWidth(text, pixelSize, weight, padX) {
        const font = canvasFont(String(weight), pixelSize);
        const key = font + "\n" + text;
        let width = root.textWidths[key];
        if (width === undefined) {
            const context = chartCanvas.getContext("2d");
            context.save();
            context.font = font;
            width = context.measureText(text).width;
            context.restore();
            root.textWidths[key] = width;
        }
        return width + padX * 2;
    }

    function barLabelFit(barWidth, valueText, tagText) {
        return {
            "value": badgeBoxWidth(valueText, root.fontSize + 1, Font.DemiBold, 4) <= barWidth,
            "tag": tagText.length > 0 && badgeBoxWidth(tagText, root.fontSize - 1, Font.Normal, 3) <= barWidth
        };
    }

    function listCount(values) {
        if (values === null || values === undefined)
            return 0;
        if (typeof values.count === "number")
            return values.count;
        return typeof values.length === "number" ? values.length : 0;
    }

    function itemAt(values, index) {
        if (values === null || values === undefined || index < 0 || index >= listCount(values))
            return undefined;
        if (typeof values.get === "function")
            return values.get(index);
        return values[index];
    }

    function seriesAt(index) {
        return itemAt(root.series, index);
    }

    function categoryAt(index) {
        return itemAt(root.categories, index);
    }

    function displayCategory(index, emptyText) {
        const value = categoryAt(index);
        if (value === null || value === undefined || String(value).trim().length === 0)
            return emptyText;
        return String(value);
    }

    // Render audit 2026-12-08 (N01): 8 short sector names had 4 on the axis, and the first bar,
    // the tallest, had none. Design recommendation, pending owner questionnaire X3-Q5: names
    // skip only when they do not fit side by side, and the first bar always has its name.
    function categoryLabelStride(maxLabelWidth) {
        const targetWidth = Math.min(260 * root.fontScale, maxLabelWidth + 12);
        const visibleLabels = Math.max(1, Math.floor(root.plotWidth / targetWidth));
        return Math.max(1, Math.ceil(root.categoryCount / visibleLabels));
    }

    function categoryLabelIndices(stride) {
        const indices = [];
        for (let index = 0; index < root.categoryCount; index += stride)
            indices.push(index);
        return indices;
    }

    function elidedCategoryLabel(context, label, maxWidth) {
        if (context.measureText(label).width <= maxWidth)
            return label;
        let shortened = label;
        while (shortened.length > 1 && context.measureText(shortened + "...").width > maxWidth)
            shortened = shortened.slice(0, -1);
        return shortened + "...";
    }

    function categoryLabelLines(label) {
        return String(label).split("\n");
    }

    function numericValue(value) {
        return typeof value === "number" && Number.isFinite(value) ? value : null;
    }

    function valueAt(seriesIndex, categoryIndex) {
        const entry = seriesAt(seriesIndex);
        if (!entry || entry.values === undefined)
            return null;
        return numericValue(itemAt(entry.values, categoryIndex));
    }

    function trendValueAt(seriesIndex, categoryIndex) {
        const entry = seriesAt(seriesIndex);
        if (entry && entry.trendValues !== undefined)
            return numericValue(itemAt(entry.trendValues, categoryIndex));
        if (root.seriesCount === 1 && listCount(root.trendValues) > 0 && !Array.isArray(itemAt(root.trendValues, 0)))
            return numericValue(itemAt(root.trendValues, categoryIndex));
        const values = itemAt(root.trendValues, seriesIndex);
        return numericValue(itemAt(values, categoryIndex));
    }

    function categoryTotal(categoryIndex) {
        let total = 0;
        for (let seriesIndex = 0; seriesIndex < root.seriesCount; ++seriesIndex) {
            const value = valueAt(seriesIndex, categoryIndex);
            if (value !== null && value >= 0)
                total += value;
        }
        return total;
    }

    function normalizedValue(seriesIndex, categoryIndex) {
        return valueAt(seriesIndex, categoryIndex);
    }

    function computeHasData() {
        for (let seriesIndex = 0; seriesIndex < root.seriesCount; ++seriesIndex) {
            for (let categoryIndex = 0; categoryIndex < root.categoryCount; ++categoryIndex) {
                if (valueAt(seriesIndex, categoryIndex) !== null)
                    return true;
            }
        }
        return false;
    }

    function lineRange() {
        let minimum = null;
        let maximum = null;
        for (let seriesIndex = 0; seriesIndex < root.seriesCount; ++seriesIndex) {
            for (let categoryIndex = 0; categoryIndex < root.categoryCount; ++categoryIndex) {
                const value = valueAt(seriesIndex, categoryIndex);
                const trend = trendValueAt(seriesIndex, categoryIndex);
                if (value !== null) {
                    minimum = minimum === null ? value : Math.min(minimum, value);
                    maximum = maximum === null ? value : Math.max(maximum, value);
                }
                if (trend !== null) {
                    minimum = minimum === null ? trend : Math.min(minimum, trend);
                    maximum = maximum === null ? trend : Math.max(maximum, trend);
                }
            }
        }
        if (minimum === null)
            return {
                "minimum": 0,
                "maximum": 0
            };
        if (minimum === maximum) {
            const padding = Math.max(1, Math.abs(minimum) * 0.1);
            return {
                "minimum": minimum - padding,
                "maximum": maximum + padding
            };
        }
        return {
            "minimum": minimum,
            "maximum": maximum
        };
    }

    function calculateAxisMinimum() {
        return root.chartType === "trendLine" ? lineRange().minimum : 0;
    }

    function calculateAxisMaximum() {
        if (root.chartType === "percentStackedBar")
            return 100;
        if (root.chartType === "trendLine")
            return lineRange().maximum;
        let maximum = 0;
        for (let categoryIndex = 0; categoryIndex < root.categoryCount; ++categoryIndex) {
            if (root.chartType === "stackedBar") {
                maximum = Math.max(maximum, categoryTotal(categoryIndex));
                continue;
            }
            for (let seriesIndex = 0; seriesIndex < root.seriesCount; ++seriesIndex) {
                const value = valueAt(seriesIndex, categoryIndex);
                if (value !== null && value >= 0)
                    maximum = Math.max(maximum, value);
            }
        }
        return maximum;
    }

    function formatNumber(value) {
        if (value === null || !Number.isFinite(value))
            return "";
        const rounded = Math.round(value * 10) / 10;
        return Number.isInteger(rounded) ? String(rounded) : rounded.toFixed(1);
    }

    function formattedValue(value) {
        const text = formatNumber(value);
        return text.length > 0 ? text + root.valueSuffix : text;
    }

    function seriesName(seriesIndex) {
        const entry = seriesAt(seriesIndex);
        if (entry && entry.name !== undefined && String(entry.name).trim().length > 0)
            return String(entry.name);
        return qsTr("Série %1").arg(seriesIndex + 1);
    }

    function seriesColor(seriesIndex) {
        const entry = seriesAt(seriesIndex);
        if (entry && entry.color !== undefined && String(entry.color).length > 0)
            return entry.color;
        const palette = root.defaultColors;
        const base = palette[seriesIndex % palette.length];
        const round = Math.floor(seriesIndex / palette.length);
        if (round === 0)
            return base;
        // Owner 2026-12-08 (item 20): past the palette each round turns the hue a little and
        // takes a darker, then a lighter, shade, always inside the medium luminance band.
        const key = base + "/" + round;
        if (root.shadedColors[key] === undefined) {
            const color = Qt.color(base);
            const hue = (color.hslHue + 14 * round / 360) % 1;
            let lightness = Math.min(0.68, Math.max(0.35, color.hslLightness + (round % 2 === 1 ? -0.13 : 0.11) * Math.ceil(round / 2) * 0.6));
            let shade = Qt.hsla(hue, color.hslSaturation, lightness, 1);
            while (Theme.wcagLuminance(shade) < root.seriesLuminanceMin && lightness < 0.95) {
                lightness += 0.01;
                shade = Qt.hsla(hue, color.hslSaturation, lightness, 1);
            }
            while (Theme.wcagLuminance(shade) > root.seriesLuminanceMax && lightness > 0.05) {
                lightness -= 0.01;
                shade = Qt.hsla(hue, color.hslSaturation, lightness, 1);
            }
            root.shadedColors[key] = String(shade);
        }
        return root.shadedColors[key];
    }

    function seriesTag(seriesIndex) {
        // domain::chartSeriesTag is the single source of truth for tags and the card
        // normalizes every series entry, so an absent tag means "no tag to draw".
        const entry = seriesAt(seriesIndex);
        if (!entry || entry.tag === undefined)
            return "";
        return String(entry.tag);
    }

    function tagTextFor(seriesIndex) {
        return seriesTag(seriesIndex);
    }

    function shouldDrawSeriesTag(segmentHeight, value, seriesIndex) {
        if (!root.showSeriesTags || root.seriesCount < 2)
            return false;
        const tag = seriesTag(seriesIndex);
        if (tag.length === 0)
            return false;
        return segmentHeight >= 10 || value > 0;
    }

    // Canvas font shorthand needs the family quoted, otherwise Qt collapses
    // "Segoe UI" into the unknown family "SegoeUI" and warns on every repaint.
    function canvasFont(weight, pixelSize) {
        const prefix = weight.length === 0 ? "" : weight + " ";
        return prefix + pixelSize + "px \"" + Theme.fontFamily + "\"";
    }

    // The box of the value or tag badge of a bar, centered on the bar and kept inside the
    // canvas; drawBarLabels gives it its top.
    function badgeBox(bar, text, isTag) {
        const width = isTag ? badgeBoxWidth(text, root.fontSize - 1, Font.Normal, 3) : badgeBoxWidth(text, root.fontSize + 1, Font.DemiBold, 4);
        return {
            "x": Math.max(0, Math.min(root.width - width, bar.x + (bar.width - width) / 2)),
            "y": 0,
            "width": width,
            "height": root.fontSize + (isTag ? 3 : 5),
            "text": text,
            "isTag": isTag,
            "seriesIndex": bar.seriesIndex
        };
    }

    function drawBadge(context, box, textColor) {
        const centerX = box.x + box.width / 2;
        context.save();
        context.globalAlpha = box.isTag ? 0.92 : 0.94;
        context.fillStyle = root.colors.panelRaised;
        context.fillRect(box.x, box.y, box.width, box.height);
        context.globalAlpha = 1;
        context.textAlign = "center";
        context.fillStyle = textColor;
        if (box.isTag) {
            context.font = canvasFont("", root.fontSize - 1);
            // A tag under its bar hangs from the top of the box; the others stand on its bottom.
            context.textBaseline = box.below ? "top" : "bottom";
            context.fillText(box.text, centerX, box.below ? box.y + 1 : box.y + box.height - 1);
        } else {
            context.font = canvasFont("600", root.fontSize + 1);
            context.textBaseline = "top";
            context.fillText(box.text, centerX, box.y + 2);
        }
        context.restore();
    }

    function barLabelMetrics() {
        const tagFontSize = root.fontSize - 1;
        const valueFontSize = root.fontSize + 1;
        return {
            "valueBoxHeight": valueFontSize + 6,
            "tagBoxHeight": tagFontSize + 4,
            "labelGap": 2,
            "edgePad": 2
        };
    }

    function resolveBarSegmentLabelLayout(segmentHeight, wantsValue, wantsTag) {
        const metrics = barLabelMetrics();
        const minInsideBoth = metrics.valueBoxHeight + metrics.tagBoxHeight + metrics.labelGap + metrics.edgePad * 2;
        const minTagInside = metrics.tagBoxHeight + metrics.edgePad * 2;
        const minValueInside = metrics.valueBoxHeight + metrics.edgePad * 2;
        let valuePlacement = "none";
        let tagPlacement = "none";
        if (wantsValue && wantsTag) {
            if (segmentHeight >= minInsideBoth) {
                valuePlacement = "inside";
                tagPlacement = "inside";
            } else {
                valuePlacement = "above";
                tagPlacement = segmentHeight >= minTagInside ? "inside" : "below";
            }
        } else if (wantsValue) {
            valuePlacement = segmentHeight >= minValueInside ? "inside" : "above";
        } else if (wantsTag) {
            tagPlacement = segmentHeight >= minTagInside ? "inside" : "below";
        }
        return {
            "valuePlacement": valuePlacement,
            "tagPlacement": tagPlacement,
            "valueBoxHeight": metrics.valueBoxHeight,
            "tagBoxHeight": metrics.tagBoxHeight
        };
    }

    // The badges a bar asks for. seat: the top of the badge in or under the bar
    // (resolveBarSegmentLabelLayout), undefined when it is wider than the bar or the bar is too
    // short for it. lift: its top just above the column, where it goes without a seat.
    function barBadges(bar) {
        const segmentHeight = Math.max(0, bar.bottom - bar.y);
        const valueText = formattedValue(bar.value);
        const tagText = seriesTag(bar.seriesIndex);
        const wantsValue = root.showValueLabels && bar.numbered;
        const wantsTag = shouldDrawSeriesTag(segmentHeight, bar.value, bar.seriesIndex);
        const fit = barLabelFit(bar.labelWidth, valueText, tagText);
        const layout = resolveBarSegmentLabelLayout(segmentHeight, wantsValue && fit.value, wantsTag && fit.tag);
        const badges = [];
        if (wantsValue) {
            const box = badgeBox(bar, valueText, false);
            box.seat = layout.valuePlacement === "inside" ? bar.y + 2 : undefined;
            box.lift = bar.top - layout.valueBoxHeight - 4;
            badges.push(box);
        }
        if (wantsTag) {
            const box = badgeBox(bar, tagText, true);
            box.below = layout.tagPlacement === "below";
            box.seat = box.below ? bar.bottom + 2 : layout.tagPlacement === "inside" ? bar.bottom - 2 - box.height : undefined;
            box.lift = bar.top - box.height - 2;
            badges.push(box);
        }
        return badges;
    }

    // Owner 2026-12-08 (item 20): every badge is drawn, at the chart text size, and none sits on
    // another (but for the last resort below, still open with the owner). A badge with a seat in
    // its bar keeps it. The others go above the top of their
    // column, stepping up past the badges already there; without room up to the canvas top they
    // come down into their own bar.
    // Owner 2026-12-08 (C-Q1): never hidden, and none on top of another. Assumed reading of
    // 'so nao da para nao ver', not asked to the owner: the last resort draws even if it overlaps.
    // A badge without a free place there either goes right above its column.
    // Badges come after every bar, so no bar covers one.
    function drawBarLabels(context, bars) {
        const gap = barLabelMetrics().labelGap;
        const placed = [];
        const lifted = [];
        // The placed badges by 32 px cell of the canvas (column, then row), so the look for a
        // free place reads only the badges near it; a dense chart has thousands.
        const cells = [];
        // The badge in the way: of the first column with one, the first placed.
        const blocker = (box, top) => {
            for (let column = Math.floor(box.x / 32); column * 32 < box.x + box.width; ++column) {
                const rows = cells[column];
                if (rows === undefined)
                    continue;
                let hit;
                for (let row = Math.floor(top / 32); row * 32 < top + box.height; ++row) {
                    const others = rows[row];
                    for (let index = 0; others !== undefined && index < others.length; ++index) {
                        const other = others[index];
                        if ((hit === undefined || other.order < hit.order) && other.x < box.x + box.width && box.x < other.x + other.width && other.y < top + box.height && top < other.y + other.height)
                            hit = other;
                    }
                }
                if (hit !== undefined)
                    return hit;
            }
            return undefined;
        };
        // The first free top from start, stepping up (-1) or down (1) past each badge in the
        // way, between ceiling and floor; undefined when there is none.
        const freeTop = (box, start, direction, ceiling, floor) => {
            let top = start;
            while (top >= ceiling && top + box.height <= floor) {
                const hit = blocker(box, top);
                if (hit === undefined)
                    return top;
                top = direction < 0 ? hit.y - box.height - gap : hit.y + hit.height + gap;
            }
            return undefined;
        };
        const place = (bar, box, top) => {
            box.y = top;
            box.order = placed.length;
            placed.push(box);
            for (let column = Math.floor(box.x / 32); column * 32 < box.x + box.width; ++column) {
                const rows = cells[column] || (cells[column] = []);
                for (let row = Math.floor(top / 32); row * 32 < top + box.height; ++row)
                    (rows[row] || (rows[row] = [])).push(box);
            }
            if (box.isTag)
                bar.tagBox = box;
            else
                bar.valueBox = box;
        };
        for (const bar of bars) {
            bar.valueBox = null;
            bar.tagBox = null;
            for (const box of barBadges(bar)) {
                if (box.seat !== undefined && blocker(box, box.seat) === undefined)
                    place(bar, box, box.seat);
                else
                    lifted.push({
                        "bar": bar,
                        "box": box
                    });
            }
        }
        for (const entry of lifted) {
            const bar = entry.bar;
            const box = entry.box;
            box.below = false;
            let top = freeTop(box, Math.max(0, box.lift), -1, 0, root.height);
            if (top === undefined)
                top = freeTop(box, bar.y + 2, 1, bar.y, bar.bottom);
            place(bar, box, top === undefined ? Math.max(0, box.lift) : top);
        }
        // One text color for the numbers and one a series for the tags, not one a badge.
        const valueColor = Theme.readableText(root.colors.panelRaised, root.colors.text, root.colors);
        const tagColors = [];
        for (const box of placed) {
            if (box.isTag && tagColors[box.seriesIndex] === undefined)
                tagColors[box.seriesIndex] = Theme.readableText(root.colors.panelRaised, seriesColor(box.seriesIndex), root.colors);
            drawBadge(context, box, box.isTag ? tagColors[box.seriesIndex] : valueColor);
        }
    }

    function legendEntries() {
        const entries = [];
        for (let seriesIndex = 0; seriesIndex < root.seriesCount; ++seriesIndex) {
            // The tag the bars show (initials or sector code), only where the bars show it. The trend
            // of a monthly model is drawn by the line chart only, so a bar legend does not name it.
            entries.push({
                "name": seriesName(seriesIndex),
                "color": seriesColor(seriesIndex),
                "hasTrend": root.chartType === "trendLine" && hasTrend(seriesIndex),
                "tag": root.showSeriesTags && root.seriesCount >= 2 ? seriesTag(seriesIndex) : ""
            });
        }
        return entries;
    }

    function hasTrend(seriesIndex) {
        for (let categoryIndex = 0; categoryIndex < root.categoryCount; ++categoryIndex) {
            if (trendValueAt(seriesIndex, categoryIndex) !== null)
                return true;
        }
        return false;
    }

    function tableRows(emptyCategoryText, missingValueText) {
        const rows = [];
        for (let categoryIndex = 0; categoryIndex < root.categoryCount; ++categoryIndex) {
            const values = [];
            for (let seriesIndex = 0; seriesIndex < root.seriesCount; ++seriesIndex) {
                const value = valueAt(seriesIndex, categoryIndex);
                values.push(value === null ? missingValueText : formattedValue(value));
            }
            rows.push({
                "category": displayCategory(categoryIndex, emptyCategoryText),
                "values": values
            });
        }
        return rows;
    }

    function tooltipText(categoryIndex, seriesIndex, emptyCategoryText, missingValueText) {
        if (categoryIndex < 0 || categoryIndex >= root.categoryCount)
            return "";
        const lines = [displayCategory(categoryIndex, emptyCategoryText)];
        if (seriesIndex >= 0) {
            const value = valueAt(seriesIndex, categoryIndex);
            lines.push(seriesName(seriesIndex) + ": " + (value === null ? missingValueText : formattedValue(value)));
        } else {
            for (let index = 0; index < root.seriesCount; ++index) {
                const value = valueAt(index, categoryIndex);
                lines.push(seriesName(index) + ": " + (value === null ? missingValueText : formattedValue(value)));
            }
        }
        return lines.join("\n");
    }

    function refresh() {
        ++root.modelRevision;
        chartCanvas.requestPaint();
    }

    function yFor(value, minimum, maximum) {
        const range = Math.max(0.000001, maximum - minimum);
        return root.topMargin + (maximum - value) * root.plotHeight / range;
    }

    function xCenter(categoryIndex) {
        if (root.categoryCount === 0)
            return root.leftMargin;
        return root.leftMargin + (categoryIndex + 0.5) * root.plotWidth / root.categoryCount;
    }

    function hitAt(pointerX, pointerY) {
        for (let index = root.hitRegions.length - 1; index >= 0; --index) {
            const region = root.hitRegions[index];
            if (pointerX >= region.x && pointerX <= region.x + region.width && pointerY >= region.y && pointerY <= region.y + region.height)
                return region;
        }
        return null;
    }

    // Round Y marks inside the axis range, about tickCount of them: steps of 1, 2 or 5 times a
    // power of ten, and never a fraction when the range is whole (owner capture 2026-12-08: a
    // count of SSAs had the marks 266.4, 199.8, 133.2).
    function axisMarkValues(minimum, maximum) {
        if (!(maximum > minimum))
            return [minimum];
        const rough = (maximum - minimum) / Math.max(2, root.tickCount);
        const magnitude = Math.pow(10, Math.floor(Math.log10(rough)));
        const lead = rough / magnitude;
        let step = (lead < 1.5 ? 1 : lead < 3 ? 2 : lead < 7 ? 5 : 10) * magnitude;
        if (Number.isInteger(minimum) && Number.isInteger(maximum))
            step = Math.max(1, step);
        const values = [];
        for (let index = Math.ceil(minimum / step - 1e-9); index * step <= maximum + step * 1e-9; ++index)
            values.push(index * step);
        return values;
    }

    function drawAxes(context, minimum, maximum) {
        context.strokeStyle = root.colors.border;
        context.fillStyle = root.colors.mutedText;
        context.lineWidth = 1;
        context.font = canvasFont("", root.fontSize);
        context.textBaseline = "middle";
        const marks = [];
        for (const value of axisMarkValues(minimum, maximum)) {
            // The middle of a pixel row: a 1 px line anywhere else blurs over two rows.
            const y = Math.floor(yFor(value, minimum, maximum)) + 0.5;
            context.beginPath();
            context.moveTo(root.leftMargin, y);
            context.lineTo(root.width - root.rightMargin, y);
            context.stroke();
            context.textAlign = "right";
            context.fillText(formatNumber(value) + root.valueSuffix, root.leftMargin - 7, y);
            marks.push({
                "value": value,
                "y": y
            });
        }
        root.axisMarks = marks;

        let maxLabelWidth = 0;
        for (let categoryIndex = 0; categoryIndex < root.categoryCount; ++categoryIndex) {
            const label = displayCategory(categoryIndex, qsTr("Nao atribuido"));
            const lines = categoryLabelLines(label);
            for (let lineIndex = 0; lineIndex < lines.length; ++lineIndex)
                maxLabelWidth = Math.max(maxLabelWidth, context.measureText(lines[lineIndex]).width);
        }
        const labelStride = categoryLabelStride(maxLabelWidth);
        // The caps grow with the text, as the margins do (audit 2026-12-01 night, N4).
        const labelWidth = Math.min(260 * root.fontScale, Math.max(30, root.plotWidth / Math.max(1, root.categoryCount) * labelStride - 12));
        context.textAlign = "center";
        context.textBaseline = "top";
        const labelIndices = categoryLabelIndices(labelStride);
        for (let index = 0; index < labelIndices.length; ++index) {
            const categoryIndex = labelIndices[index];
            const label = displayCategory(categoryIndex, qsTr("Nao atribuido"));
            const lines = categoryLabelLines(label);
            for (let lineIndex = 0; lineIndex < lines.length; ++lineIndex)
                context.fillText(elidedCategoryLabel(context, lines[lineIndex], labelWidth), xCenter(categoryIndex), root.categoryLabelTop + lineIndex * (root.fontSize + 2));
        }

        if (root.xAxisTitle.length > 0) {
            context.fillStyle = root.colors.text;
            context.textAlign = "center";
            context.textBaseline = "bottom";
            context.fillText(root.xAxisTitle, root.leftMargin + root.plotWidth / 2, root.height - 2);
        }
        if (root.yAxisTitle.length > 0) {
            context.save();
            context.fillStyle = root.colors.text;
            context.textAlign = "center";
            context.textBaseline = "top";
            context.translate(5, root.topMargin + root.plotHeight / 2);
            context.rotate(-Math.PI / 2);
            context.fillText(root.yAxisTitle, 0, 0);
            context.restore();
        }
    }

    function drawSimpleBars(context, minimum, maximum, regions) {
        if (root.categoryCount === 0 || root.seriesCount === 0)
            return;
        const slotWidth = root.plotWidth / root.categoryCount;
        const groupWidth = slotWidth * 0.72;
        for (let categoryIndex = 0; categoryIndex < root.categoryCount; ++categoryIndex) {
            const groupX = root.leftMargin + categoryIndex * slotWidth + (slotWidth - groupWidth) / 2;
            // Only the series with a value here share the group, so a missing one leaves no gap.
            const drawn = [];
            for (let seriesIndex = 0; seriesIndex < root.seriesCount; ++seriesIndex) {
                const value = valueAt(seriesIndex, categoryIndex);
                if (value !== null && value >= 0)
                    drawn.push(seriesIndex);
            }
            const barWidth = Math.max(1, groupWidth / Math.max(1, drawn.length));
            for (let slot = 0; slot < drawn.length; ++slot) {
                const seriesIndex = drawn[slot];
                const value = valueAt(seriesIndex, categoryIndex);
                const x = groupX + slot * barWidth;
                const y = yFor(value, minimum, maximum);
                const bottom = yFor(0, minimum, maximum);
                context.fillStyle = seriesColor(seriesIndex);
                context.fillRect(x + 1, y, Math.max(1, barWidth - 2), Math.max(0, bottom - y));
                regions.push({
                    "x": x,
                    "y": y,
                    "width": barWidth,
                    "height": Math.max(3, bottom - y),
                    "categoryIndex": categoryIndex,
                    "seriesIndex": seriesIndex,
                    "value": value,
                    "bottom": bottom,
                    // The top of the column: a badge without a seat in the bar goes above it.
                    "top": y,
                    // The grouped bar is drawn 2 px narrower than its slot; a badge has a seat
                    // in the bar when it fits the drawn bar.
                    "labelWidth": Math.max(1, barWidth - 2),
                    "numbered": true
                });
            }
        }
        drawBarLabels(context, regions);
    }

    function drawStackedBars(context, minimum, maximum, regions) {
        if (root.categoryCount === 0 || root.seriesCount === 0)
            return;
        const slotWidth = root.plotWidth / root.categoryCount;
        const barWidth = Math.max(2, slotWidth * 0.62);
        for (let categoryIndex = 0; categoryIndex < root.categoryCount; ++categoryIndex) {
            let runningValue = 0;
            const x = root.leftMargin + categoryIndex * slotWidth + (slotWidth - barWidth) / 2;
            const top = yFor(categoryTotal(categoryIndex), minimum, maximum);
            for (let seriesIndex = 0; seriesIndex < root.seriesCount; ++seriesIndex) {
                const value = valueAt(seriesIndex, categoryIndex);
                if (value === null || value < 0)
                    continue;
                const y = yFor(runningValue + value, minimum, maximum);
                const bottom = yFor(runningValue, minimum, maximum);
                context.fillStyle = seriesColor(seriesIndex);
                context.fillRect(x, y, barWidth, Math.max(0, bottom - y));
                regions.push({
                    "x": x,
                    "y": y,
                    "width": barWidth,
                    "height": Math.max(3, bottom - y),
                    "categoryIndex": categoryIndex,
                    "seriesIndex": seriesIndex,
                    "value": value,
                    "bottom": bottom,
                    // Above the whole column: over another segment a number reads as its value.
                    "top": top,
                    "labelWidth": barWidth,
                    // A segment without SSAs has no number: its "0" would sit on the others.
                    "numbered": value > 0
                });
                runningValue += value;
            }
        }
        drawBarLabels(context, regions);
    }

    function drawLineValues(context, minimum, maximum, regions) {
        for (let seriesIndex = 0; seriesIndex < root.seriesCount; ++seriesIndex) {
            context.strokeStyle = seriesColor(seriesIndex);
            context.fillStyle = seriesColor(seriesIndex);
            context.lineWidth = 2;
            context.setLineDash([]);
            context.beginPath();
            let segmentStarted = false;
            for (let categoryIndex = 0; categoryIndex < root.categoryCount; ++categoryIndex) {
                const value = valueAt(seriesIndex, categoryIndex);
                if (value === null) {
                    segmentStarted = false;
                    continue;
                }
                const x = xCenter(categoryIndex);
                const y = yFor(value, minimum, maximum);
                if (!segmentStarted) {
                    context.moveTo(x, y);
                    segmentStarted = true;
                } else {
                    context.lineTo(x, y);
                }
            }
            context.stroke();

            for (let categoryIndex = 0; categoryIndex < root.categoryCount; ++categoryIndex) {
                const value = valueAt(seriesIndex, categoryIndex);
                if (value === null)
                    continue;
                const x = xCenter(categoryIndex);
                const y = yFor(value, minimum, maximum);
                context.beginPath();
                context.arc(x, y, 3, 0, Math.PI * 2);
                context.fill();
                regions.push({
                    "x": x - 7,
                    "y": y - 7,
                    "width": 14,
                    "height": 14,
                    "categoryIndex": categoryIndex,
                    "seriesIndex": seriesIndex
                });
                if (root.showValueLabels && root.categoryCount <= 18) {
                    context.fillStyle = root.colors.text;
                    context.textAlign = "center";
                    context.textBaseline = "bottom";
                    context.fillText(formattedValue(value), x, y - 6);
                    context.fillStyle = seriesColor(seriesIndex);
                }
            }

            if (!hasTrend(seriesIndex))
                continue;
            context.strokeStyle = seriesColor(seriesIndex);
            context.lineWidth = 1.5;
            context.setLineDash([5, 4]);
            context.beginPath();
            let trendStarted = false;
            for (let categoryIndex = 0; categoryIndex < root.categoryCount; ++categoryIndex) {
                const trend = trendValueAt(seriesIndex, categoryIndex);
                if (trend === null) {
                    trendStarted = false;
                    continue;
                }
                const x = xCenter(categoryIndex);
                const y = yFor(trend, minimum, maximum);
                if (!trendStarted) {
                    context.moveTo(x, y);
                    trendStarted = true;
                } else {
                    context.lineTo(x, y);
                }
            }
            context.stroke();
            context.setLineDash([]);
        }
    }

    function paintChart(context) {
        context.reset();
        context.scale(root.renderScale, root.renderScale);
        context.clearRect(0, 0, root.width, root.height);
        root.paintedWidth = root.width;
        root.paintedHeight = root.height;
        root.textWidths = {};
        const minimum = root.axisMinimum;
        const maximum = root.axisMaximum > minimum ? root.axisMaximum : minimum + 1;
        const regions = [];
        if (!root.hasData) {
            // Nothing to plot: no axes and no grid either; the card says why.
            root.axisMarks = [];
            root.hitRegions = regions;
            return;
        }
        drawAxes(context, minimum, maximum);
        if (root.chartType === "bar")
            drawSimpleBars(context, minimum, maximum, regions);
        else if (root.chartType === "stackedBar")
            drawStackedBars(context, minimum, maximum, regions);
        else if (root.chartType === "percentStackedBar")
            drawStackedBars(context, minimum, maximum, regions);
        else if (root.chartType === "trendLine")
            drawLineValues(context, minimum, maximum, regions);
        root.hitRegions = regions;
    }

    onCategoriesChanged: chartCanvas.requestPaint()
    onSeriesChanged: chartCanvas.requestPaint()
    onTrendValuesChanged: chartCanvas.requestPaint()
    onChartTypeChanged: chartCanvas.requestPaint()
    onTickCountChanged: chartCanvas.requestPaint()
    onShowValueLabelsChanged: chartCanvas.requestPaint()
    onShowSeriesTagsChanged: chartCanvas.requestPaint()
    onValueSuffixChanged: chartCanvas.requestPaint()
    onXAxisTitleChanged: chartCanvas.requestPaint()
    onYAxisTitleChanged: chartCanvas.requestPaint()
    onWidthChanged: chartCanvas.requestPaint()
    onHeightChanged: chartCanvas.requestPaint()
    onColorsChanged: chartCanvas.requestPaint()
    onFontSizeChanged: chartCanvas.requestPaint()

    Connections {
        target: Theme

        function onThemeNameChanged() {
            chartCanvas.requestPaint();
        }
    }

    Canvas {
        id: chartCanvas

        width: Math.max(1, root.width) * root.renderScale
        height: Math.max(1, root.height) * root.renderScale
        scale: 1 / root.renderScale
        transformOrigin: Item.TopLeft
        renderTarget: Canvas.Image

        onPaint: root.paintChart(getContext("2d"))
        onPainted: root.painted()
    }

    MouseArea {
        anchors.fill: parent
        hoverEnabled: true

        onExited: root.hovered(-1, -1, 0, 0)
        onPositionChanged: mouse => {
            const region = root.hitAt(mouse.x, mouse.y);
            if (region) {
                root.hovered(region.categoryIndex, region.seriesIndex, mouse.x, mouse.y);
                return;
            }
            root.hovered(-1, -1, mouse.x, mouse.y);
        }
    }
}
