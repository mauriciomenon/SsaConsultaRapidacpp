// Base chart card: title, plot with legend and hover tooltip, optional table of the values and
// the CSV, PNG and SVG export actions. The chart type selects how the plot is drawn.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

Rectangle {
    id: root

    property string chartType: "bar"
    property string title: ""
    property string subtitle: ""
    property string qualityText: ""
    property var categories: []
    property var series: []
    property var trendValues: []
    property string xAxisTitle: ""
    property string yAxisTitle: ""
    property string valueSuffix: ""
    property string emptyCategoryText: qsTr("Nao atribuido")
    property string missingValueText: qsTr("Sem dado")
    property string emptyMessage: qsTr("Sem dados disponiveis para o periodo selecionado")
    property bool showValueLabels: true
    property bool showSeriesTags: true
    property bool showTableToggle: true
    property bool showExportActions: false
    property bool tableVisible: false
    property bool compact: false
    // Card height without table or extra legend rows, text size of the plot, legend and buttons,
    // pixels per point of a PNG/SVG export, and whether the legend sits in the card or apart.
    property real baseHeight: 380
    property int fontSize: Theme.fontSizeCaption
    property real exportScale: 2
    property bool showLegend: true
    // Legend entries in columns of one width instead of each at its own text width.
    property bool alignedLegend: false
    property int axisTickCount: 5
    // fileWriter(path, content, done), imageWriter(context, image, path, done) and
    // svgWriter(context, image, shownSize, path, done) write on a worker (owner 2026-12-04: no
    // file work on the GUI thread); done(ok) ends the export.
    property var fileWriter: null
    property var imageWriter: null
    property var svgWriter: null
    // Palette of the next PNG/SVG export, chosen in the background menu.
    property var exportColors: Theme.palette
    property var pendingExport: null
    readonly property var chartCanvas: chartSnapshot.canvas
    readonly property var chartLegend: chartSnapshot.legend
    readonly property AnalyticsChartSnapshot exportItem: exportSnapshot.item as AnalyticsChartSnapshot

    signal exportFinished(bool success)
    signal exportCsvRequested
    signal exportPngRequested
    signal exportSvgRequested

    readonly property bool hasData: chartCanvas.hasData
    readonly property real axisMinimum: chartCanvas.axisMinimum
    readonly property real axisMaximum: chartCanvas.axisMaximum
    readonly property real plotWidth: chartCanvas.plotWidth
    readonly property var tableRows: chartCanvas.modelRevision >= 0 ? chartCanvas.tableRows(emptyCategoryText, missingValueText) : []
    readonly property var tableHeaders: chartCanvas.modelRevision >= 0 ? chartCanvas.legendEntries().map(entry => entry.name) : []
    readonly property var legendEntries: chartCanvas.modelRevision >= 0 ? chartCanvas.legendEntries() : []
    // A legend that wraps makes the card taller instead of running over its bottom edge.
    readonly property real legendOverflowHeight: compact || !showLegend ? 0 : chartLegend.overflowHeight

    property string tooltipText: ""
    property real tooltipX: 0
    property real tooltipY: 0

    function valueAt(seriesIndex, categoryIndex) {
        return chartCanvas.valueAt(seriesIndex, categoryIndex);
    }

    function trendValueAt(seriesIndex, categoryIndex) {
        return chartCanvas.trendValueAt(seriesIndex, categoryIndex);
    }

    function categoryTotal(categoryIndex) {
        return chartCanvas.categoryTotal(categoryIndex);
    }

    function normalizedValue(categoryIndex, seriesIndex) {
        return chartCanvas.normalizedValue(seriesIndex, categoryIndex);
    }

    function refresh() {
        chartCanvas.refresh();
    }

    function tagTextFor(seriesIndex) {
        return chartCanvas.tagTextFor(seriesIndex);
    }

    function barSegmentLabelLayout(segmentHeight, wantsValue, wantsTag) {
        return chartCanvas.resolveBarSegmentLabelLayout(segmentHeight, wantsValue, wantsTag);
    }

    function barLabelFit(barWidth, valueText, tagText) {
        return chartCanvas.barLabelFit(barWidth, valueText, tagText);
    }

    function badgeWidthFor(valueText) {
        return chartCanvas.badgeBoxWidth(valueText, root.fontSize + 1, Font.DemiBold, 4);
    }

    // Runs action(copy) once the copy has drawn its plot. The copy is the card with the chosen
    // palette and exportScale times the pixels, out of sight, built for one export: the screen
    // never changes.
    // The action ends the export (exportFinished) and drops the copy.
    function exportWith(action) {
        root.pendingExport = action;
        exportSnapshot.active = true;
    }

    function finishExport(succeeded) {
        exportSnapshot.active = false;
        root.exportFinished(succeeded);
    }

    function tryFinishPendingExport() {
        const item = root.exportItem;
        if (item === null || root.pendingExport === null)
            return;
        const legendReady = !item.legend.visible || root.showLegend || Math.abs(item.legend.height - item.legend.implicitHeight) < 0.5;
        const canvasReady = item.canvas.paintedWidth > 0 && item.canvas.paintedHeight > 0 && Math.abs(item.canvas.paintedWidth - item.canvas.width) < 0.5 && Math.abs(item.canvas.paintedHeight - item.canvas.height) < 0.5;
        if (!legendReady || !canvasReady)
            return;
        const action = root.pendingExport;
        root.pendingExport = null;
        action(item);
    }

    function localExportPath(fileUrl) {
        if (fileUrl === null || fileUrl === undefined)
            return "";
        if (typeof fileUrl === "object" && typeof fileUrl.toLocalFile === "function") {
            const local = fileUrl.toLocalFile();
            return local.length > 0 ? local : "";
        }
        const text = String(fileUrl);
        if (/^[A-Za-z][A-Za-z0-9+.-]*:/.test(text) && !/^[A-Za-z]:[\\/]/.test(text) && !text.startsWith("file:"))
            return "";
        if (!text.startsWith("file:"))
            return text;
        // QML exposes url values as strings, so the local path has to be rebuilt here:
        // file:///C:/dir keeps the drive letter, file://host/share keeps the UNC prefix
        // and percent escapes must be decoded before reaching saveToFile.
        const path = text.startsWith("file:///") ? text.slice(7) : text.slice(5);
        const decoded = decodeURIComponent(path);
        return /^\/[A-Za-z]:/.test(decoded) ? decoded.slice(1) : decoded;
    }

    function ensureExportExtension(localPath, extension) {
        if (localPath.length === 0)
            return localPath;
        const suffix = "." + extension;
        return localPath.toLowerCase().endsWith(suffix) ? localPath : localPath + suffix;
    }

    function savePng(fileUrl) {
        if (root.compact || !root.hasData) {
            root.exportFinished(false);
            return;
        }
        const localPath = root.ensureExportExtension(root.localExportPath(fileUrl), "png");
        if (localPath.length === 0) {
            root.exportFinished(false);
            return;
        }
        root.exportWith(target => root.grabExport(target, result => Theme.writeGrabbedImage(root.imageWriter, target, result, localPath, ok => root.finishExport(ok))));
    }

    function saveSvg(fileUrl) {
        if (root.compact || !root.hasData) {
            root.exportFinished(false);
            return;
        }
        const localPath = root.ensureExportExtension(root.localExportPath(fileUrl), "svg");
        if (localPath.length === 0) {
            root.exportFinished(false);
            return;
        }
        // The SVG embeds PNG bytes, which only the C++ writer makes; the app always passes it.
        if (typeof root.svgWriter !== "function") {
            root.exportFinished(false);
            return;
        }
        root.exportWith(target => root.grabExport(target, result => root.svgWriter(target, result.image, Qt.size(target.width, target.height), localPath, ok => root.finishExport(ok))));
    }

    function csvCell(value) {
        let text = value === null || value === undefined ? "" : String(value);
        const firstCode = text.length > 0 ? text.charCodeAt(0) : -1;
        const formula = firstCode >= 0 && (firstCode <= 31 || firstCode === 127 || /^[=+\-@\uFF1D\uFF0B\uFF0D\uFF20]/.test(text));
        if (formula)
            text = "'" + text;
        return formula || /[\",\r\n]/.test(text) ? "\"" + text.replace(/\"/g, "\"\"") + "\"" : text;
    }

    function csvContent(categoryHeader, headers, rows) {
        const lines = [];
        const header = [root.csvCell(categoryHeader)];
        for (let column = 0; column < headers.length; ++column)
            header.push(root.csvCell(headers[column]));
        lines.push(header.join(","));
        for (let rowIndex = 0; rowIndex < rows.length; ++rowIndex) {
            const row = rows[rowIndex];
            const cells = [root.csvCell(row.category)];
            for (let column = 0; column < headers.length; ++column)
                cells.push(root.csvCell(row.values[column]));
            lines.push(cells.join(","));
        }
        return "\uFEFF" + lines.join("\r\n") + "\r\n";
    }

    function saveCsvRows(fileUrl, categoryHeader, headers, rows) {
        const localPath = root.ensureExportExtension(root.localExportPath(fileUrl), "csv");
        if (localPath.length === 0 || rows.length === 0 || typeof root.fileWriter !== "function") {
            root.exportFinished(false);
            return;
        }
        root.fileWriter(localPath, root.csvContent(categoryHeader, headers, rows), ok => root.exportFinished(ok));
    }

    function saveCsv(fileUrl) {
        root.saveCsvRows(fileUrl, root.xAxisTitle.length > 0 ? root.xAxisTitle : qsTr("Categoria"), root.tableHeaders, root.tableRows);
    }

    // The copy at exportScale times its pixels, grabbed asynchronously; onGrabbed(result) runs
    // before the copy is dropped. Without an image the writers answer false (QML has no isNull on
    // the grabbed image).
    function grabExport(target, onGrabbed) {
        const grabbed = target.grabToImage(onGrabbed, Qt.size(target.width * root.exportScale, target.height * root.exportScale));
        if (!grabbed)
            root.finishExport(false);
    }

    implicitWidth: 520
    implicitHeight: compact ? 140 : (tableVisible ? baseHeight + 180 : baseHeight) + legendOverflowHeight
    color: Theme.panel
    border.color: Theme.border
    radius: Theme.radiusSoft
    Accessible.role: Accessible.Pane
    Accessible.name: title.length > 0 ? title : qsTr("Grafico de analise")
    Accessible.description: [subtitle, qualityText].filter(text => text.length > 0).join(". ")

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.cardGap
        spacing: Theme.gap

        AnalyticsChartSnapshot {
            id: chartSnapshot

            objectName: "analyticsChartSnapshot"
            Layout.fillWidth: true
            Layout.fillHeight: !root.compact
            chart: root
        }

        RowLayout {
            Layout.fillWidth: true
            visible: !root.compact && ((root.showExportActions && (root.hasData || root.tableRows.length > 0)) || (root.showTableToggle && root.tableRows.length > 0))
            spacing: Theme.gap

            Item {
                Layout.fillWidth: true
            }

            Button {
                id: exportCsvButton

                objectName: "analyticsChartExportCsv"
                visible: root.showExportActions && root.tableRows.length > 0
                text: qsTr("Exportar CSV")
                flat: true
                font.family: Theme.fontFamily
                font.pixelSize: root.fontSize
                Accessible.name: text
                onClicked: root.exportCsvRequested()

                contentItem: Text {
                    text: exportCsvButton.text
                    textFormat: Text.PlainText
                    color: Theme.readableText(exportCsvButton.hovered ? Theme.surface : Theme.panel, Theme.link)
                    font: exportCsvButton.font
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }

                background: Rectangle {
                    color: exportCsvButton.hovered ? Theme.surface : "transparent"
                    border.color: exportCsvButton.activeFocus ? Theme.accent : "transparent"
                    radius: Theme.radius
                }
            }

            Button {
                id: exportPngButton

                objectName: "analyticsChartExportPng"
                visible: root.showExportActions && root.hasData
                // One export at a time: a second one would replace the pending action.
                enabled: !exportSnapshot.active
                text: qsTr("Exportar PNG")
                flat: true
                font.family: Theme.fontFamily
                font.pixelSize: root.fontSize
                Accessible.name: text
                onClicked: exportMenu.openFor(exportPngButton, false)

                contentItem: Text {
                    text: exportPngButton.text
                    textFormat: Text.PlainText
                    color: Theme.readableText(exportPngButton.hovered ? Theme.surface : Theme.panel, Theme.link)
                    font: exportPngButton.font
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }

                background: Rectangle {
                    color: exportPngButton.hovered ? Theme.surface : "transparent"
                    border.color: exportPngButton.activeFocus ? Theme.accent : "transparent"
                    radius: Theme.radius
                }
            }

            Button {
                id: exportSvgButton

                objectName: "analyticsChartExportSvg"
                visible: root.showExportActions && root.hasData
                enabled: !exportSnapshot.active
                text: qsTr("Exportar SVG")
                flat: true
                font.family: Theme.fontFamily
                font.pixelSize: root.fontSize
                Accessible.name: text
                Accessible.description: ToolTip.text
                ToolTip.visible: hovered
                ToolTip.text: qsTr("SVG com a imagem do grafico embutida (raster, nao vetorial)")
                onClicked: exportMenu.openFor(exportSvgButton, true)

                contentItem: Text {
                    text: exportSvgButton.text
                    textFormat: Text.PlainText
                    color: Theme.readableText(exportSvgButton.hovered ? Theme.surface : Theme.panel, Theme.link)
                    font: exportSvgButton.font
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }

                background: Rectangle {
                    color: exportSvgButton.hovered ? Theme.surface : "transparent"
                    border.color: exportSvgButton.activeFocus ? Theme.accent : "transparent"
                    radius: Theme.radius
                }
            }

            Button {
                id: tableButton

                objectName: "analyticsChartTableToggle"
                visible: root.showTableToggle && root.tableRows.length > 0
                text: root.tableVisible ? qsTr("Ocultar tabela") : qsTr("Mostrar tabela")
                flat: true
                font.family: Theme.fontFamily
                font.pixelSize: root.fontSize
                Accessible.name: text
                onClicked: root.tableVisible = !root.tableVisible

                contentItem: Text {
                    text: tableButton.text
                    textFormat: Text.PlainText
                    color: Theme.readableText(tableButton.hovered ? Theme.surface : Theme.panel, Theme.link)
                    font: tableButton.font
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }

                background: Rectangle {
                    color: tableButton.hovered ? Theme.surface : "transparent"
                    border.color: tableButton.activeFocus ? Theme.accent : "transparent"
                    radius: Theme.radius
                }
            }
        }

        AnalyticsChartTable {
            objectName: "analyticsChartTable"
            Layout.fillWidth: true
            Layout.preferredHeight: implicitHeight
            visible: !root.compact && root.tableVisible
            headers: root.tableHeaders
            rows: root.tableRows
            categoryHeader: root.xAxisTitle.length > 0 ? root.xAxisTitle : qsTr("Categoria")
            fontSize: root.fontSize
        }
    }

    Loader {
        id: exportSnapshot

        // Out of sight: a grab renders the item even where the window does not show it.
        x: -100000
        width: chartSnapshot.width
        // Separate legend sits outside the screen card, so the export copy grows for the full legend.
        height: chartSnapshot.height + (root.showLegend || root.exportItem === null ? 0 : root.exportItem.legend.implicitHeight + Theme.gap)
        active: false
        sourceComponent: AnalyticsChartSnapshot {
            objectName: "analyticsChartExportSnapshot"
            chart: root
            colors: root.exportColors
            renderScale: root.exportScale
        }
    }

    Connections {
        target: root.exportItem

        // Outside the canvas paint: the C++ grabber waits for a frame in its own event loop.
        function onReady() {
            Qt.callLater(root.tryFinishPendingExport);
        }
    }

    Connections {
        target: root.exportItem !== null ? root.exportItem.legend : null

        function onHeightChanged() {
            Qt.callLater(root.tryFinishPendingExport);
        }
    }

    ExportBackgroundMenu {
        id: exportMenu

        property bool svg: false

        function openFor(button, svg) {
            exportMenu.svg = svg;
            exportMenu.openUnder(button);
        }

        onChosen: colors => {
            root.exportColors = colors;
            if (exportMenu.svg)
                root.exportSvgRequested();
            else
                root.exportPngRequested();
        }
    }
}
