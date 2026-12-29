// SSA results table: headers that sort, resize and reorder the columns, row selection by mouse
// and keyboard, and context menus to copy, filter by a cell, open SAM or the details window.
// The owner asked for table gestures on 2026-12-02 (P145); which click does what is a design
// choice 2026-12-03, not asked to the owner: a click on the SSA number copies it, a double click
// opens the SSA (in the program when it has the SAM tabs), and the cell menu offers the program
// and the browser.
// Owner 2026-12-17 (P188): the header is a HorizontalHeaderView synced to the table; the old
// Flickable header, moved only by contentX, drifted from the columns the TableView estimated.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
// IconImage: draws the tinted chevron of the sorted column.
import QtQuick.Controls.impl
import SsaConsultaRapida

Rectangle {
    id: root
    required property var viewModel
    property var columnSettings: null
    property var columnFlow: null
    required property string density
    // True in builds with the SAM tabs: openRequested then opens a tab and the browser gets
    // its own menu item.
    property bool internalBrowserAvailable: false
    signal openRequested
    signal openExternalRequested
    signal configureColumnsRequested(var trigger)
    signal copyDerivationSvgRequested
    signal copyTextRequested(string text)
    signal navigateToRelationRequested(string ssaNumber)
    signal detailsWindowRequested

    // Rule 40 (P157 (13)): the font size option moves the table with the rest of the program.
    readonly property int headerHeight: Math.round(Theme.densityValue(root.density, 26, 30, 36) * Theme.fontGrowth)
    readonly property int rowHeight: Math.round(Theme.densityValue(root.density, 25, 30, 35) * Theme.fontGrowth)
    readonly property int textSize: Math.max(Theme.minimumFontSize, Math.round(Theme.densityValue(root.density, 12, 13, 14) * Theme.fontScale))
    readonly property int fallbackColumnWidth: 120
    readonly property int cellHorizontalMargin: 8
    readonly property int filterMarkMargin: 3
    readonly property int filterMarkSizeDrop: 3 // the "f" mark is this much smaller than the header text
    readonly property int reorderHandleWidth: 14
    readonly property int resizeHandleWidth: 8
    readonly property int relayoutDelayMs: 33
    readonly property bool relayoutPendingForSmoke: relayoutTimer.running
    readonly property real bestFitMaxShareOfTable: 0.5
    readonly property int sortArrowRoom: Theme.sortArrowSize + Theme.spacingSm // the arrow and the gap before it
    readonly property var tableColumns: root.viewModel.tableHeaders
    // The exact width of all columns: TableView would estimate it (P188), and the scroll bar with it.
    readonly property real totalColumnsWidth: {
        const count = root.tableColumns ? root.tableColumns.length : 0;
        let total = 0;
        for (let column = 0; column < count; ++column)
            total += root.columnWidthFor(column);
        return total;
    }
    // Single list of centered columns shared by header and cell delegates.
    readonly property var centeredColumnKeys: ["situacao", "derivada_de", "localizacao_codigo", "setor_emissor", "setor_executor", "qtd_derivadas", "data_cadastro", "semana_cadastro", "semana_programada", "semana_executada"]
    property int previewColumnIndex: -1
    property int previewColumnWidth: 0
    property int draggedColumnIndex: -1
    property int reorderHoverIndex: -1
    // Header menus on screen. The name tooltip of a title stays off under them: the pointer rests
    // on the title, or on the cell made again there, while the menu is open.
    property int openHeaderMenus: 0
    property string contextCellText: ""
    property string contextRowText: ""
    property string contextSsaNumber: ""
    property string contextColumnKey: ""
    readonly property bool contextCellFilterable: contextCellText.length > 0 && viewModel.filters.columns.canFilterByCell(contextColumnKey)

    function headerLabelFromData(entry) {
        if (entry === undefined || entry === null)
            return "";
        const shortLabel = entry.label !== undefined && entry.label !== null ? String(entry.label) : "";
        const full = entry.labelFull !== undefined && entry.labelFull !== null ? String(entry.labelFull) : "";
        return shortLabel.length > 0 ? shortLabel : full;
    }

    function bestFitWidth(column) {
        if (root.columnSettings === null || !root.tableColumns || column < 0 || column >= root.tableColumns.length)
            return root.fallbackColumnWidth;
        const minWidth = root.columnSettings.minColumnWidth;
        const halfTable = Math.floor(table.width * root.bestFitMaxShareOfTable);
        const maxLimit = halfTable > 0 ? Math.min(root.columnSettings.maxColumnWidth, halfTable) : root.columnSettings.maxColumnWidth;
        const maxWidth = Math.max(minWidth, maxLimit);
        const headerLabel = root.headerLabelFromData(root.tableColumns[column]);
        let widest = Theme.measurePlainTextWidth(bestFitMeasure, headerLabel) + root.sortArrowRoom;
        const maxTextWidth = maxWidth - 2 * root.cellHorizontalMargin;
        const tableModel = root.viewModel ? root.viewModel.tableModel : null;
        if (widest < maxTextWidth && tableModel !== null && tableModel !== undefined && typeof tableModel.columnTexts === "function") {
            const texts = tableModel.columnTexts(column);
            if (texts) {
                for (let index = 0; index < texts.length; ++index) {
                    widest = Math.max(widest, Theme.measurePlainTextWidth(bestFitMeasure, texts[index]));
                    if (widest >= maxTextWidth)
                        break;
                }
            }
        }
        const desired = Math.ceil(widest) + 2 * root.cellHorizontalMargin;
        return Math.max(minWidth, Math.min(maxWidth, desired));
    }

    // The narrowest width a drag gives: a column whose default width is below the general minimum
    // can go back to it.
    function narrowestWidth(entry) {
        const least = root.columnSettings.minColumnWidth;
        return typeof entry.defaultWidth === "number" ? Math.min(least, entry.defaultWidth) : least;
    }

    function columnOfKey(key) {
        const count = root.tableColumns ? root.tableColumns.length : 0;
        for (let column = 0; column < count; ++column) {
            if (root.tableColumns[column].key === key)
                return column;
        }
        return -1;
    }

    function fitColumn(column) {
        if (root.columnSettings === null || root.columnFlow === null || !root.tableColumns || column < 0 || column >= root.tableColumns.length)
            return false;
        const entry = root.tableColumns[column];
        const key = entry !== undefined && entry !== null && entry.key !== undefined && entry.key !== null ? String(entry.key) : "";
        if (key.length === 0)
            return false;
        const widths = {};
        widths[key] = root.bestFitWidth(column);
        return root.columnFlow.setColumnWidthsAndApply(widths);
    }

    function fitVisibleColumns() {
        if (root.columnSettings === null || root.columnFlow === null || !root.tableColumns)
            return false;
        const widths = {};
        let count = 0;
        for (let column = 0; column < root.tableColumns.length; ++column) {
            const entry = root.tableColumns[column];
            const key = entry !== undefined && entry !== null && entry.key !== undefined && entry.key !== null ? String(entry.key) : "";
            if (key.length === 0)
                continue;
            widths[key] = root.bestFitWidth(column);
            ++count;
        }
        if (count === 0)
            return false;
        return root.columnFlow.setColumnWidthsAndApply(widths);
    }

    function realignColumns() {
        table.forceLayout();
        header.forceLayout();
        table.returnToBounds();
    }

    // The end of a live column resize, released or canceled.
    function endColumnPreview() {
        root.previewColumnIndex = -1;
        root.previewColumnWidth = 0;
        table.forceLayout();
    }

    function columnWidthFor(column) {
        const columns = root.tableColumns;
        if (!columns || column < 0 || column >= columns.length)
            return 0;
        if (column === root.previewColumnIndex)
            return root.previewColumnWidth;
        return root.displayedWidth(columns[column]);
    }

    // The width a column has on screen: the stored one, widened with the font when it is the default.
    function displayedWidth(entry) {
        const configuredWidth = entry !== undefined && entry !== null ? entry.width : undefined;
        if (configuredWidth === undefined || configuredWidth === null)
            return root.fallbackColumnWidth;
        return Theme.columnDisplayWidth(configuredWidth, entry.defaultWidth);
    }

    function firstCellCenterForSmoke() {
        const cell = table.itemAtCell(Qt.point(0, 0));
        if (cell === null)
            return Qt.point(-1, -1);
        return cell.mapToItem(root, cell.width / 2, cell.height / 2);
    }

    function headerCellForSmoke(columnKey) {
        const count = root.tableColumns ? root.tableColumns.length : 0;
        for (let column = 0; column < count; ++column) {
            const cell = header.itemAtCell(Qt.point(column, 0));
            if (cell !== null && cell.objectName === "ssaHeaderCell_" + columnKey)
                return cell;
        }
        return null;
    }

    color: Theme.surface
    border.color: Theme.border
    radius: Theme.radius
    clip: true
    activeFocusOnTab: true
    Accessible.role: Accessible.Table
    Accessible.name: "Tabela de SSAs"

    // The menu of a header cell belongs to the table, not to the cell. The header makes its cells
    // again when a page arrives or the table settles; a menu inside the cell died open, and the
    // click on it was lost (P194, measured 2026-12-25). A menu whose cell is gone goes on closing.
    Component {
        id: headerMenuComponent

        AppMenu {
            id: headerMenu
            objectName: "headerContextMenu_" + headerMenu.columnKey
            property string columnKey: ""
            property bool cellGone: false
            readonly property bool hasColumnKey: headerMenu.columnKey.length > 0
            onVisibleChanged: root.openHeaderMenus += headerMenu.visible ? 1 : -1
            onClosed: {
                if (headerMenu.cellGone)
                    headerMenu.destroy();
            }

            MenuItem {
                objectName: "filterColumnAction"
                property string actionId: "filter_column"
                text: "Filtrar coluna"
                enabled: headerMenu.hasColumnKey
                onTriggered: root.viewModel.setFilterPanelFocusColumn(headerMenu.columnKey)
            }
            MenuItem {
                objectName: "hideColumnAction"
                property string actionId: "hide_column"
                text: "Ocultar coluna"
                enabled: headerMenu.hasColumnKey && root.columnFlow !== null && root.columnFlow.canHideColumn(headerMenu.columnKey)
                onTriggered: root.columnFlow.setColumnVisibleAndApply(headerMenu.columnKey, false)
            }
            MenuItem {
                objectName: "resetSortAction"
                property string actionId: "reset_sort"
                text: "Limpar ordenação"
                enabled: root.viewModel !== null && root.viewModel.sortColumnKey !== undefined && root.viewModel.sortColumnKey !== null && String(root.viewModel.sortColumnKey).length > 0
                onTriggered: root.viewModel.resetSort()
            }
            MenuItem {
                objectName: "fitColumnAction"
                property string actionId: "fit_column"
                text: "Ajustar largura"
                enabled: headerMenu.hasColumnKey && root.columnSettings !== null && root.columnFlow !== null
                onTriggered: root.fitColumn(root.columnOfKey(headerMenu.columnKey))
            }
            MenuItem {
                objectName: "fitVisibleColumnsAction"
                property string actionId: "fit_visible_columns"
                text: "Ajustar colunas visíveis"
                enabled: root.columnSettings !== null && root.columnFlow !== null && root.tableColumns !== undefined && root.tableColumns !== null && root.tableColumns.length > 0
                onTriggered: root.fitVisibleColumns()
            }
            MenuItem {
                objectName: "realignColumnsAction"
                property string actionId: "realign_columns"
                text: "Realinhar colunas"
                onTriggered: root.realignColumns()
            }
            MenuSeparator {}
            MenuItem {
                id: headerConfigureColumnsAction
                objectName: "headerConfigureColumnsAction"
                property string actionId: "configure_columns_from_header"
                text: "Configurar colunas"
                onTriggered: root.configureColumnsRequested(headerConfigureColumnsAction)
            }
        }
    }

    Text {
        id: bestFitMeasure
        visible: false
        textFormat: Text.PlainText
        font.pixelSize: root.textSize
        font.bold: false
        font.weight: Font.Normal
    }

    Connections {
        target: root.columnFlow
        ignoreUnknownSignals: true

        function onColumnSettingsApplied() {
            root.realignColumns();
        }
    }

    Keys.onPressed: function (event) {
        if (event.key === Qt.Key_Down) {
            if (root.viewModel.currentRow < 0 && root.viewModel.totalRows > 0)
                root.viewModel.selectRow(0);
            else if (root.viewModel.canSelectNextRow)
                root.viewModel.selectNextRow();
            event.accepted = true;
        } else if (event.key === Qt.Key_Up) {
            if (root.viewModel.canSelectPreviousRow)
                root.viewModel.selectPreviousRow();
            event.accepted = true;
        } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
            if (root.viewModel.currentRow >= 0)
                root.detailsWindowRequested();
            event.accepted = true;
        }
    }

    AppMenu {
        id: cellContextMenu
        objectName: "cellContextMenu"
        parent: root

        // Without the SAM tabs "Abrir SAM" already goes to the browser: no second item.
        Component.onCompleted: {
            if (!root.internalBrowserAvailable)
                cellContextMenu.removeItem(openSamExternalAction);
        }

        MenuItem {
            objectName: "openSamAction"
            property string actionId: "open_sam"
            text: root.internalBrowserAvailable ? "Abrir no SAM" : "Abrir SAM"
            enabled: root.contextSsaNumber.length > 0
            onTriggered: root.openRequested()
        }
        MenuItem {
            id: openSamExternalAction
            objectName: "openSamExternalAction"
            property string actionId: "open_sam_external"
            text: "Abrir no SAM (navegador)"
            enabled: root.contextSsaNumber.length > 0
            onTriggered: root.openExternalRequested()
        }
        MenuItem {
            objectName: "openDetailsAction"
            property string actionId: "open_details"
            text: "Abrir tela de detalhes"
            enabled: root.contextSsaNumber.length > 0
            onTriggered: root.detailsWindowRequested()
        }
        MenuSeparator {}
        MenuItem {
            objectName: "filterEqualsCellAction"
            property string actionId: "filter_equals_cell"
            text: "Filtrar igual"
            enabled: root.contextCellFilterable
            onTriggered: root.viewModel.filters.columns.filterByCellValue(root.contextColumnKey, root.contextCellText, false)
        }
        MenuItem {
            objectName: "filterDifferentCellAction"
            property string actionId: "filter_different_cell"
            text: "Filtrar diferente"
            enabled: root.contextCellFilterable
            onTriggered: root.viewModel.filters.columns.filterByCellValue(root.contextColumnKey, root.contextCellText, true)
        }
        MenuSeparator {}
        MenuItem {
            objectName: "copyCellAction"
            property string actionId: "copy_cell"
            text: "Copiar célula"
            enabled: root.contextCellText.length > 0
            onTriggered: root.copyTextRequested(root.contextCellText)
        }
        MenuItem {
            objectName: "copyRowAction"
            property string actionId: "copy_row"
            text: "Copiar linha"
            enabled: root.contextRowText.length > 0
            onTriggered: root.copyTextRequested(root.contextRowText)
        }
        MenuItem {
            objectName: "copySsaAction"
            property string actionId: "copy_ssa"
            text: "Copiar número SSA"
            enabled: root.contextSsaNumber.length > 0
            onTriggered: root.copyTextRequested(root.contextSsaNumber)
        }
        MenuItem {
            objectName: "copyGraphAction"
            property string actionId: "copy_graph_svg"
            text: "Copiar diagrama SVG"
            enabled: root.viewModel.details.graphModel.nodeCount > 0
            onTriggered: root.copyDerivationSvgRequested()
        }
        MenuSeparator {}
        MenuItem {
            id: cellConfigureColumnsAction
            objectName: "cellConfigureColumnsAction"
            property string actionId: "configure_columns_from_cell"
            text: "Alterar colunas visíveis"
            onTriggered: root.configureColumnsRequested(cellConfigureColumnsAction)
        }
    }

    Column {
        anchors.fill: parent
        anchors.margins: Theme.listFrameInset
        spacing: 0

        HorizontalHeaderView {
            id: header
            objectName: "ssaTableHeaderView"
            width: parent.width
            height: root.headerHeight
            syncView: table
            model: root.tableColumns
            resizableColumns: false
            interactive: false
            reuseItems: false
            clip: true

            delegate: Rectangle {
                id: headerCell
                objectName: "ssaHeaderCell_" + columnKey
                property AppMenu contextMenuForSmoke: null
                // A HorizontalHeaderView over a list hands each cell its section in index; column is 0
                // in every cell (measured 2026-12-18), so sort, fit, reorder and resize all hit column 0.
                required property int index
                required property var modelData
                readonly property int section: index
                readonly property var columnData: modelData !== undefined && modelData !== null ? modelData : ({})
                readonly property bool hasColumnKey: columnData.key !== undefined && columnData.key !== null && columnData.key !== ""
                readonly property string columnKey: hasColumnKey ? columnData.key : ""
                readonly property bool centerText: root.centeredColumnKeys.indexOf(columnKey) >= 0
                readonly property int modelWidth: root.displayedWidth(columnData)
                readonly property string effectiveLabel: root.headerLabelFromData(columnData)
                property int dragStartWidth: 0
                property real dragStartX: 0
                property int previewWidth: modelWidth
                readonly property bool reorderTarget: root.draggedColumnIndex >= 0 && root.draggedColumnIndex !== section && root.reorderHoverIndex === section

                Component.onCompleted: headerCell.contextMenuForSmoke = headerMenuComponent.createObject(root, {
                    "columnKey": headerCell.columnKey
                })
                Component.onDestruction: {
                    const menu = headerCell.contextMenuForSmoke;
                    if (menu === null)
                        return;
                    if (menu.visible)
                        menu.cellGone = true;
                    else
                        menu.destroy();
                }

                implicitWidth: modelWidth
                implicitHeight: root.headerHeight
                color: reorderTarget ? Theme.accentSoft : Theme.tableHeader
                border.color: Theme.borderSoft
                border.width: 0

                onModelDataChanged: previewWidth = modelWidth

                Text {
                    id: titleText
                    anchors.fill: parent
                    anchors.leftMargin: root.cellHorizontalMargin
                    anchors.rightMargin: root.cellHorizontalMargin + (sortArrow.visible ? root.sortArrowRoom : 0)
                    anchors.topMargin: Theme.spacingSm
                    anchors.bottomMargin: Theme.spacingSm
                    text: headerCell.effectiveLabel
                    color: Theme.readableText(headerCell.color, Theme.accentStrong)
                    font.bold: false
                    font.pixelSize: root.textSize
                    horizontalAlignment: headerCell.centerText ? Text.AlignHCenter : Text.AlignLeft
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                }

                // Right after the title, which leaves it room, so a cut title never hides it.
                IconImage {
                    id: sortArrow
                    readonly property real titleWidth: Math.min(titleText.contentWidth, titleText.width)
                    objectName: "ssaHeaderSortArrow"
                    visible: headerCell.columnData.sorted === true
                    x: Math.round(titleText.x + (headerCell.centerText ? (titleText.width + titleWidth) / 2 : titleWidth)) + Theme.spacingSm
                    anchors.verticalCenter: parent.verticalCenter
                    width: Theme.sortArrowSize
                    height: Theme.sortArrowSize
                    source: visible ? Qt.resolvedUrl(headerCell.columnData.sortAscending ? "../icons/chevron-up.svg" : "../icons/chevron-down.svg") : ""
                    sourceSize: Qt.size(Theme.sortArrowSize, Theme.sortArrowSize)
                    color: Theme.readableText(headerCell.color, Theme.accentStrong)
                }

                Text {
                    objectName: "ssaHeaderFilterMark"
                    visible: headerCell.columnData.filtered === true
                    anchors.right: parent.right
                    anchors.rightMargin: root.filterMarkMargin
                    anchors.verticalCenter: parent.verticalCenter
                    text: "f"
                    color: Theme.readableText(headerCell.color, Theme.accentStrong)
                    font.bold: false
                    font.pixelSize: Math.max(Theme.minimumFontSize, root.textSize - root.filterMarkSizeDrop)
                }

                // The reorder handle covers the left 14 px: the name shows there too, not while dragging.
                ToolTip.visible: (headerMouseArea.containsMouse || reorderDragArea.containsMouse) && !reorderDragArea.pressed && root.openHeaderMenus === 0
                ToolTip.text: headerCell.columnData.labelFull !== undefined && headerCell.columnData.labelFull.length > 0 ? headerCell.columnData.labelFull : headerCell.effectiveLabel
                ToolTip.delay: Theme.toolTipDelayMs

                MouseArea {
                    id: headerMouseArea
                    anchors.fill: parent
                    anchors.rightMargin: root.resizeHandleWidth
                    // P73 (h): the full name tooltip shows on hover, not only while pressed.
                    hoverEnabled: true
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onClicked: function (mouse) {
                        if (mouse.button === Qt.RightButton) {
                            // Reparent to Overlay.overlay and clamp to window bounds at the click point.
                            Theme.openPopupAt(headerCell.contextMenuForSmoke, Overlay.overlay, headerMouseArea, mouse.x, mouse.y);
                            return;
                        }
                        root.viewModel.sortByColumn(headerCell.section);
                    }
                }

                Rectangle {
                    id: reorderHandle
                    anchors.left: parent.left
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    width: root.reorderHandleWidth
                    visible: root.columnFlow !== null && headerCell.hasColumnKey
                    color: "transparent"

                    MouseArea {
                        id: reorderDragArea
                        anchors.fill: parent
                        cursorShape: Qt.SizeAllCursor
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton
                        // The cell under the pointer is the target: a Drag without a moving
                        // item never reached the DropArea and never dropped.
                        function headerIndexAt(mouse) {
                            const pos = reorderDragArea.mapToItem(header.contentItem, mouse.x, mouse.y);
                            const y = Math.max(0, Math.min(header.height - 1, pos.y));
                            return header.cellAtPosition(Qt.point(pos.x, y)).x;
                        }
                        onPressed: {
                            root.draggedColumnIndex = headerCell.section;
                            root.reorderHoverIndex = headerCell.section;
                        }
                        onPositionChanged: function (mouse) {
                            if (pressed)
                                root.reorderHoverIndex = headerIndexAt(mouse);
                        }
                        onReleased: function (mouse) {
                            const from = root.draggedColumnIndex;
                            const target = headerIndexAt(mouse);
                            root.draggedColumnIndex = -1;
                            root.reorderHoverIndex = -1;
                            if (from >= 0 && target >= 0 && target !== from && root.columnFlow !== null)
                                root.columnFlow.moveVisibleColumnAndApply(from, target);
                        }
                        onCanceled: {
                            root.draggedColumnIndex = -1;
                            root.reorderHoverIndex = -1;
                        }
                    }
                }

                Rectangle {
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    width: root.resizeHandleWidth
                    visible: root.columnSettings !== null && root.columnFlow !== null && headerCell.hasColumnKey
                    color: resizeHandle.containsMouse || resizeHandle.pressed ? Theme.accentSoft : "transparent"

                    MouseArea {
                        id: resizeHandle
                        anchors.fill: parent
                        cursorShape: Qt.SizeHorCursor
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton

                        onPressed: function (mouse) {
                            headerCell.dragStartWidth = headerCell.width;
                            headerCell.previewWidth = headerCell.dragStartWidth;
                            headerCell.dragStartX = resizeHandle.mapToItem(null, mouse.x, mouse.y).x;
                            root.previewColumnIndex = headerCell.section;
                            root.previewColumnWidth = headerCell.width;
                        }
                        onPositionChanged: function (mouse) {
                            if (!pressed) {
                                return;
                            }
                            if (root.columnSettings === null) {
                                return;
                            }
                            const currentX = resizeHandle.mapToItem(null, mouse.x, mouse.y).x;
                            const bounded = Math.max(root.narrowestWidth(headerCell.columnData), Math.min(root.columnSettings.maxColumnWidth, headerCell.dragStartWidth + (currentX - headerCell.dragStartX)));
                            headerCell.previewWidth = bounded;
                            root.previewColumnWidth = bounded;
                            table.forceLayout();
                        }
                        onReleased: {
                            // A click with no drag sets nothing: with a larger font a column at its
                            // default width is drawn wider than stored, and the click stored that.
                            const moved = headerCell.previewWidth !== headerCell.dragStartWidth;
                            if (!moved || root.columnFlow === null || !headerCell.hasColumnKey || !root.columnFlow.setColumnWidthAndApply(headerCell.columnKey, headerCell.previewWidth))
                                headerCell.previewWidth = headerCell.modelWidth;
                            root.endColumnPreview();
                        }
                        // Review 2026-12-17: a drag another item or window took over ends
                        // without a release; the preview width must not stay applied.
                        onCanceled: {
                            headerCell.previewWidth = headerCell.modelWidth;
                            root.endColumnPreview();
                        }
                    }
                }
            }
        }

        TableView {
            id: table
            objectName: "ssaTableBodyView"
            width: parent.width
            height: Math.max(0, parent.height - header.height)
            model: root.viewModel.tableModel
            // 2026-12-18 (owner: "o redimensionamento das colunas com mouse esta absolutamente quebrado
            // arrasta de forma desvinculada e nao faz nada"): after a jump (scroll bar dragged to the
            // end) the TableView places the columns it loads at an estimated x, so the last column can
            // end past the exact sum of the widths; the content then grows to its real right edge, or
            // the end of that column, and its resize edge, stay out of reach.
            property real lastColumnRight: 0
            contentWidth: Math.max(root.totalColumnsWidth, lastColumnRight)
            clip: true
            rowSpacing: 0
            columnSpacing: 0
            boundsBehavior: Flickable.StopAtBounds
            columnWidthProvider: function (column) {
                return root.columnWidthFor(column);
            }
            rowHeightProvider: function (row) {
                return table.cachedRowHeight;
            }
            readonly property int cachedRowHeight: root.rowHeight
            readonly property int cachedTextSize: root.textSize
            ScrollBar.horizontal: AppScrollBar {}
            ScrollBar.vertical: AppScrollBar {}

            Timer {
                id: relayoutTimer
                interval: root.relayoutDelayMs
                repeat: false
                onTriggered: {
                    table.forceLayout();
                    header.forceLayout();
                }
            }

            Connections {
                target: root.viewModel.tableModel

                function onColumnsChanged() {
                    relayoutTimer.restart();
                }
            }

            function updateLastColumnRight() {
                const last = table.columns - 1;
                const cell = last >= 0 && table.rightColumn === last ? table.itemAtCell(Qt.point(last, Math.max(0, table.topRow))) : null;
                table.lastColumnRight = cell !== null ? cell.x + cell.width : 0;
            }
            onLayoutChanged: updateLastColumnRight()

            // Keyboard selection must keep the current row on screen. A page change selects the
            // row before the table learns the new row count, so the row count retries it.
            function positionCurrentRow() {
                const row = root.viewModel.currentRow;
                if (row >= 0 && row < table.rows)
                    table.positionViewAtRow(row, TableView.Contain);
            }
            onRowsChanged: positionCurrentRow()
            // P73c: a smaller window must not hide the current row (Contain moves only if needed).
            onHeightChanged: positionCurrentRow()

            Connections {
                target: root.viewModel

                function onCurrentRowChanged() {
                    table.positionCurrentRow();
                }
            }

            Connections {
                target: root

                function onDensityChanged() {
                    relayoutTimer.restart();
                }

                // Review 2026-12-17: a drag or a preview names a column of the old list.
                function onTableColumnsChanged() {
                    root.draggedColumnIndex = -1;
                    root.reorderHoverIndex = -1;
                    root.previewColumnIndex = -1;
                    root.previewColumnWidth = 0;
                    relayoutTimer.restart();
                }
            }

            // The widths come from a function the table cannot watch: a font change asks again.
            Connections {
                target: Theme

                function onFontScaleChanged() {
                    relayoutTimer.restart();
                }
            }

            delegate: Rectangle {
                id: cellDelegate
                required property int row
                required property int column
                // The model object, not the role: the header test's TableModel has no displayValue role.
                required property var model
                readonly property var displayValue: model ? model.displayValue : undefined
                readonly property var columnConfig: root.tableColumns[column] ? root.tableColumns[column] : ({})
                readonly property bool isStriped: (row % 2) !== 0
                readonly property bool isSelected: row === root.viewModel.currentRow
                readonly property bool opensSam: columnConfig.opensSam === true
                readonly property bool hasCellText: displayValue !== undefined && displayValue !== null && String(displayValue).length > 0
                readonly property string cellText: hasCellText ? String(displayValue) : ""
                readonly property bool isDerivationLink: columnConfig.key === "derivada_de" && hasCellText
                readonly property bool opensDerivationGraph: columnConfig.key === "qtd_derivadas" && Number(cellText) > 0
                readonly property bool centerText: root.centeredColumnKeys.indexOf(columnConfig.key) >= 0
                Accessible.role: Accessible.Cell
                Accessible.name: cellText
                Accessible.description: cellMouse.statusDescription

                // Overlap by 1px to the right to eliminate subpixel gaps
                // between adjacent cells that show the table background.
                implicitWidth: (table.columnWidthProvider(column) || 0) + 1
                implicitHeight: table.cachedRowHeight
                color: isSelected ? Theme.rowSelected : (isStriped ? Theme.rowAlt : Theme.surface)
                border.width: 0
                Rectangle {
                    anchors.left: parent.left
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    width: 1
                    visible: cellDelegate.isSelected && cellDelegate.column === 0
                    color: Theme.accent
                    opacity: 0.35
                }
                // Thin themed divider on top and bottom edges of the selected
                // row, giving a subtle highlight without heavy borders.
                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    height: 1
                    visible: cellDelegate.isSelected
                    color: Theme.accent
                    opacity: 0.35
                }
                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 1
                    visible: cellDelegate.isSelected
                    color: Theme.accent
                    opacity: 0.35
                }

                Text {
                    anchors.fill: parent
                    anchors.leftMargin: root.cellHorizontalMargin
                    anchors.rightMargin: root.cellHorizontalMargin
                    text: cellDelegate.cellText
                    textFormat: Text.PlainText
                    color: Theme.readableText(cellDelegate.color, Theme.text)
                    horizontalAlignment: cellDelegate.centerText ? Text.AlignHCenter : Text.AlignLeft
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    font.pixelSize: table.cachedTextSize
                    font.bold: false
                    font.weight: Font.Normal
                    font.underline: false
                }

                MouseArea {
                    id: cellMouse
                    anchors.fill: parent
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    cursorShape: cellDelegate.opensSam || cellDelegate.isDerivationLink || cellDelegate.opensDerivationGraph ? Qt.PointingHandCursor : Qt.ArrowCursor
                    // Only the situation column hovers: its code gets the SAM meaning as tooltip.
                    readonly property bool isStatusCell: cellDelegate.columnConfig.key === "situacao" && cellDelegate.hasCellText
                    readonly property string statusDescription: isStatusCell && root.viewModel.filters ? root.viewModel.filters.statusDescription(cellDelegate.cellText) : ""
                    hoverEnabled: isStatusCell
                    ToolTip.visible: containsMouse && statusDescription.length > 0
                    ToolTip.delay: Theme.toolTipDelayMs
                    ToolTip.text: cellDelegate.cellText + " - " + statusDescription
                    onClicked: function (mouse) {
                        root.forceActiveFocus();
                        root.viewModel.selectRow(cellDelegate.row);
                        if (mouse.button === Qt.RightButton) {
                            root.contextCellText = cellDelegate.cellText;
                            root.contextColumnKey = cellDelegate.columnConfig.key !== undefined ? cellDelegate.columnConfig.key : "";
                            root.contextRowText = root.viewModel.tableModel.rowText(cellDelegate.row);
                            root.contextSsaNumber = root.viewModel.tableModel.ssaNumberAt(cellDelegate.row);
                            const menuParent = Overlay.overlay !== null ? Overlay.overlay : root;
                            if (cellContextMenu.parent !== menuParent)
                                cellContextMenu.parent = menuParent;
                            const menuPosition = cellDelegate.mapToItem(menuParent, mouse.x, mouse.y);
                            cellContextMenu.x = Theme.clampedPopupX(menuParent.width, menuPosition.x + cellContextMenu.width, cellContextMenu.width);
                            cellContextMenu.y = Theme.clampedPopupY(menuParent.height, menuPosition.y, 0, cellContextMenu.height);
                            cellContextMenu.open();
                            return;
                        }
                        if (cellDelegate.opensSam) {
                            root.copyTextRequested(root.viewModel.tableModel.ssaNumberAt(cellDelegate.row));
                        } else if (cellDelegate.isDerivationLink) {
                            root.navigateToRelationRequested(cellDelegate.cellText);
                        } else if (cellDelegate.opensDerivationGraph) {
                            root.detailsWindowRequested();
                        }
                    }
                    // The first click of a double click on the number has already copied it.
                    // Only the left button opens: a second right press belongs to the cell menu.
                    onDoubleClicked: function (mouse) {
                        if (mouse.button !== Qt.LeftButton)
                            return;
                        if (cellDelegate.isDerivationLink || cellDelegate.opensDerivationGraph)
                            return;
                        if (cellDelegate.opensSam)
                            root.openRequested();
                        else
                            root.detailsWindowRequested();
                    }
                }
            }
        }
    }
}
