// SSA results table: headers that sort, resize and reorder the columns, row selection by mouse
// and keyboard, and context menus to copy, filter by a cell, open SAM or the details window.
// Owner 2026-12-02: a click on the SSA number copies it, a double click opens the SSA (in the
// program when it has the SAM tabs), and the cell menu offers the program and the browser.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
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

    readonly property int headerHeight: Theme.densityValue(root.density, 26, 30, 36)
    readonly property int rowHeight: Theme.densityValue(root.density, 25, 30, 35)
    readonly property int textSize: Theme.densityValue(root.density, 12, 13, 14)
    readonly property int fallbackColumnWidth: 120
    readonly property var tableColumns: root.viewModel.tableHeaders
    property int previewColumnIndex: -1
    property int previewColumnWidth: 0
    property int draggedColumnIndex: -1
    property int reorderHoverIndex: -1
    property string contextCellText: ""
    property string contextRowText: ""
    property string contextSsaNumber: ""
    property string contextColumnKey: ""
    // Menu label only: long values are cut and "&" is not a mnemonic. The filter gets the full value.
    readonly property string contextCellLabel: (contextCellText.length > 30 ? contextCellText.substring(0, 30) + "..." : contextCellText).replace(/&/g, "&&")
    readonly property bool contextCellFilterable: contextCellText.length > 0 && viewModel.filters.columns.canFilterByCell(contextColumnKey)

    function firstCellCenterForSmoke() {
        const cell = table.itemAtCell(Qt.point(0, 0));
        if (cell === null)
            return Qt.point(-1, -1);
        return cell.mapToItem(root, cell.width / 2, cell.height / 2);
    }

    function headerCellForSmoke(columnKey) {
        for (let index = 0; index < headerRepeater.count; ++index) {
            const cell = headerRepeater.itemAt(index);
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

    Menu {
        id: cellContextMenu
        objectName: "cellContextMenu"
        parent: root

        // Without the SAM tabs "Abrir SAM" already goes to the browser: no second item.
        Component.onCompleted: {
            if (!root.internalBrowserAvailable)
                cellContextMenu.removeItem(openSamExternalAction);
        }

        MenuItem {
            objectName: "copyCellAction"
            property string actionId: "copy_cell"
            text: "Copiar celula"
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
            text: "Copiar numero SSA"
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
            objectName: "filterEqualsCellAction"
            property string actionId: "filter_equals_cell"
            text: "Filtrar igual a " + root.contextCellLabel
            enabled: root.contextCellFilterable
            onTriggered: root.viewModel.filters.columns.filterByCellValue(root.contextColumnKey, root.contextCellText, false)
        }
        MenuItem {
            objectName: "filterDifferentCellAction"
            property string actionId: "filter_different_cell"
            text: "Filtrar diferente de " + root.contextCellLabel
            enabled: root.contextCellFilterable
            onTriggered: root.viewModel.filters.columns.filterByCellValue(root.contextColumnKey, root.contextCellText, true)
        }
        MenuSeparator {}
        MenuItem {
            objectName: "openSamAction"
            property string actionId: "open_sam"
            text: root.internalBrowserAvailable ? "Abrir SSA no programa" : "Abrir SAM"
            enabled: root.contextSsaNumber.length > 0
            onTriggered: root.openRequested()
        }
        MenuItem {
            id: openSamExternalAction
            objectName: "openSamExternalAction"
            property string actionId: "open_sam_external"
            text: "Abrir SSA no navegador externo"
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
        MenuItem {
            id: cellConfigureColumnsAction
            objectName: "cellConfigureColumnsAction"
            property string actionId: "configure_columns_from_cell"
            text: "Alterar colunas visiveis"
            onTriggered: root.configureColumnsRequested(cellConfigureColumnsAction)
        }
    }

    Column {
        anchors.fill: parent
        anchors.margins: 1
        spacing: 0

        Flickable {
            id: header
            width: parent.width
            height: root.headerHeight
            contentWidth: headerRow.width
            clip: true
            interactive: false

            Row {
                id: headerRow
                height: parent.height
                spacing: 0

                Repeater {
                    id: headerRepeater
                    model: root.tableColumns

                    delegate: Rectangle {
                        id: headerCell
                        objectName: "ssaHeaderCell_" + columnKey
                        property alias contextMenuForSmoke: headerMenu
                        required property int index
                        required property var modelData
                        readonly property bool hasColumnKey: modelData.key !== undefined && modelData.key !== null && modelData.key !== ""
                        readonly property string columnKey: hasColumnKey ? modelData.key : ""
                        readonly property bool centerText: columnKey === "situacao" || columnKey === "derivada_de" || columnKey === "localizacao_codigo" || columnKey === "setor_emissor" || columnKey === "setor_executor" || columnKey === "qtd_derivadas" || columnKey === "data_cadastro" || columnKey === "semana_cadastro" || columnKey === "semana_programada" || columnKey === "semana_executada"
                        readonly property int modelWidth: modelData.width !== undefined && modelData.width !== null ? modelData.width : root.fallbackColumnWidth
                        readonly property string effectiveLabel: {
                            const shortLabel = modelData.label !== undefined ? modelData.label : "";
                            const full = modelData.labelFull !== undefined ? modelData.labelFull : "";
                            return shortLabel.length > 0 ? shortLabel : full;
                        }
                        property int dragStartWidth: 0
                        property real dragStartX: 0
                        property int previewWidth: modelWidth
                        readonly property bool reorderTarget: root.draggedColumnIndex >= 0 && root.draggedColumnIndex !== index && root.reorderHoverIndex === index

                        width: previewWidth
                        height: header.height
                        color: reorderTarget ? Theme.accentSoft : Theme.tableHeader
                        border.color: Theme.borderSoft
                        border.width: 0

                        onModelDataChanged: previewWidth = modelWidth

                        Text {
                            anchors.fill: parent
                            anchors.leftMargin: 8
                            anchors.rightMargin: 8
                            anchors.topMargin: 4
                            anchors.bottomMargin: 4
                            text: headerCell.effectiveLabel + (headerCell.modelData.sorted ? (headerCell.modelData.sortAscending ? "  ^" : "  v") : "")
                            color: Theme.readableText(headerCell.color, Theme.accentStrong)
                            font.bold: false
                            font.pixelSize: root.textSize
                            horizontalAlignment: headerCell.centerText ? Text.AlignHCenter : Text.AlignLeft
                            verticalAlignment: Text.AlignVCenter
                            elide: Text.ElideRight
                        }

                        Text {
                            visible: headerCell.modelData.filtered === true
                            anchors.right: parent.right
                            anchors.rightMargin: 3
                            anchors.verticalCenter: parent.verticalCenter
                            text: "f"
                            color: Theme.readableText(headerCell.color, Theme.accentStrong)
                            font.bold: false
                            font.pixelSize: Math.max(9, root.textSize - 3)
                        }

                        // The reorder handle covers the left 14 px: the name shows there too, not while dragging.
                        ToolTip.visible: (headerMouseArea.containsMouse || reorderDragArea.containsMouse) && !reorderDragArea.pressed
                        ToolTip.text: headerCell.modelData.labelFull !== undefined && headerCell.modelData.labelFull.length > 0 ? headerCell.modelData.labelFull : headerCell.effectiveLabel
                        ToolTip.delay: 500

                        MouseArea {
                            id: headerMouseArea
                            anchors.fill: parent
                            anchors.rightMargin: 8
                            // P73 (h): the full name tooltip shows on hover, not only while pressed.
                            hoverEnabled: true
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            onClicked: function (mouse) {
                                if (mouse.button === Qt.RightButton) {
                                    headerMenu.popup();
                                    return;
                                }
                                root.viewModel.sortByColumn(headerCell.index);
                            }
                        }

                        Rectangle {
                            id: reorderHandle
                            anchors.left: parent.left
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            width: 14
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
                                    const x = reorderDragArea.mapToItem(headerRow, mouse.x, mouse.y).x;
                                    for (let column = 0; column < headerRepeater.count; ++column) {
                                        const cell = headerRepeater.itemAt(column);
                                        if (cell !== null && x >= cell.x && x < cell.x + cell.width)
                                            return column;
                                    }
                                    return -1;
                                }
                                onPressed: {
                                    root.draggedColumnIndex = headerCell.index;
                                    root.reorderHoverIndex = headerCell.index;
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

                        Menu {
                            id: headerMenu
                            objectName: "headerContextMenu_" + headerCell.columnKey

                            MenuItem {
                                objectName: "filterColumnAction"
                                property string actionId: "filter_column"
                                text: "Filtrar coluna"
                                enabled: headerCell.hasColumnKey
                                onTriggered: root.viewModel.setFilterPanelFocusColumn(headerCell.columnKey)
                            }
                            MenuItem {
                                objectName: "hideColumnAction"
                                property string actionId: "hide_column"
                                text: "Ocultar coluna"
                                enabled: headerCell.hasColumnKey && root.columnFlow !== null && root.columnFlow.canHideColumn(headerCell.columnKey)
                                onTriggered: root.columnFlow.setColumnVisibleAndApply(headerCell.columnKey, false)
                            }
                            MenuItem {
                                objectName: "resetSortAction"
                                property string actionId: "reset_sort"
                                text: "Limpar ordenacao"
                                enabled: root.viewModel !== null && root.viewModel.sortColumnKey !== undefined && root.viewModel.sortColumnKey !== null && String(root.viewModel.sortColumnKey).length > 0
                                onTriggered: root.viewModel.resetSort()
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

                        Rectangle {
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            width: 8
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
                                    headerCell.dragStartX = resizeHandle.mapToItem(null, mouse.x, mouse.y).x;
                                    root.previewColumnIndex = headerCell.index;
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
                                    const bounded = Math.max(root.columnSettings.minColumnWidth, Math.min(root.columnSettings.maxColumnWidth, headerCell.dragStartWidth + (currentX - headerCell.dragStartX)));
                                    headerCell.previewWidth = bounded;
                                    root.previewColumnWidth = bounded;
                                    table.forceLayout();
                                }
                                onReleased: {
                                    if (root.columnFlow !== null && headerCell.hasColumnKey) {
                                        const changed = root.columnFlow.setColumnWidthAndApply(headerCell.columnKey, headerCell.previewWidth);
                                        if (!changed) {
                                            headerCell.previewWidth = headerCell.modelWidth;
                                        }
                                    } else {
                                        headerCell.previewWidth = headerCell.modelWidth;
                                    }
                                    root.previewColumnIndex = -1;
                                    root.previewColumnWidth = 0;
                                    table.forceLayout();
                                }
                            }
                        }
                    }
                }
            }
        }

        TableView {
            id: table
            width: parent.width
            height: Math.max(0, parent.height - header.height)
            model: root.viewModel.tableModel
            clip: true
            rowSpacing: 0
            columnSpacing: 0
            boundsBehavior: Flickable.StopAtBounds
            columnWidthProvider: function (column) {
                if (column < 0 || column >= root.tableColumns.length) {
                    return 0;
                }
                if (column === root.previewColumnIndex) {
                    return root.previewColumnWidth;
                }
                const configuredWidth = root.tableColumns[column].width;
                return configuredWidth !== undefined && configuredWidth !== null ? configuredWidth : root.fallbackColumnWidth;
            }
            rowHeightProvider: function (row) {
                return table.cachedRowHeight;
            }
            readonly property int cachedRowHeight: root.rowHeight
            readonly property int cachedTextSize: root.textSize
            onContentXChanged: header.contentX = contentX
            ScrollBar.horizontal: ScrollBar {}
            ScrollBar.vertical: ScrollBar {}

            Timer {
                id: relayoutTimer
                interval: 33
                repeat: false
                onTriggered: table.forceLayout()
            }

            Connections {
                target: root.viewModel.tableModel

                function onColumnsChanged() {
                    relayoutTimer.restart();
                }
            }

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
            }

            delegate: Rectangle {
                id: cellDelegate
                required property int row
                required property int column
                required property var displayValue
                readonly property var columnConfig: root.tableColumns[column] ? root.tableColumns[column] : ({})
                readonly property bool isStriped: (row % 2) !== 0
                readonly property bool isSelected: row === root.viewModel.currentRow
                readonly property bool opensSam: columnConfig.opensSam === true
                readonly property bool hasCellText: displayValue !== undefined && displayValue !== null && String(displayValue).length > 0
                readonly property string cellText: hasCellText ? String(displayValue) : ""
                readonly property bool isDerivationLink: columnConfig.key === "derivada_de" && hasCellText
                readonly property bool opensDerivationGraph: columnConfig.key === "qtd_derivadas" && Number(cellText) > 0
                readonly property bool centerText: columnConfig.key === "situacao" || columnConfig.key === "derivada_de" || columnConfig.key === "localizacao_codigo" || columnConfig.key === "setor_emissor" || columnConfig.key === "setor_executor" || columnConfig.key === "qtd_derivadas" || columnConfig.key === "data_cadastro" || columnConfig.key === "semana_cadastro" || columnConfig.key === "semana_programada" || columnConfig.key === "semana_executada"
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
                    anchors.leftMargin: 8
                    anchors.rightMargin: 8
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
                    ToolTip.delay: 500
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
