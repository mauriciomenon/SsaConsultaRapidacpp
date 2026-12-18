pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

// One check box per advanced filter card and "Mostrar todos". Shared by the "Campos..." popup
// of the filter panel and the Filtros tab of Preferencias; each change is applied and saved at
// once. With columnFilters, the same for the lines of the per-column filters (owner 2026-12-06).
ColumnLayout {
    id: root
    required property var ui
    // [{key, label}] in grid order, and the keys of the cards the grid shows now.
    required property var cards
    required property var shownKeys
    // "Todos" as the first check box of the list, in place of the "Mostrar todos" button.
    property bool allAsCheckBox: false
    property bool columnFilters: false
    // Columns of check boxes, filled top to bottom. Owner 2026-12-09: in Preferencias the lists
    // take a second column of the area instead of one endless column.
    property int columnCount: 1
    // Owner 2026-12-16 (P181 (3)): Preferencias > Filtros avancados lets the user reorder rows
    // with the Tabela handle and arrows, without separator lines or zebra; the Campos popup keeps
    // orderable false (0 px change).
    property bool orderable: false
    property string dragSourceKey: ""
    readonly property var hiddenKeys: columnFilters ? ui.columnFilterHiddenColumns : ui.advancedFilterHiddenCards
    readonly property string namePrefix: columnFilters ? "columnFilter" : "advancedCard"
    // The cards come in the order of the filter panel, which already follows the user order
    // (AdvancedTextFilterGrid.cardChoices, ColumnFilterPanel.columnChoices): no second sort here.
    readonly property var orderedCards: root.cards
    readonly property int orderableColumnWidth: {
        const cols = Math.max(1, root.columnCount);
        const room = choiceScroll.availableWidth;
        if (room <= 0)
            return 0;
        return Math.floor((room - (cols - 1) * Theme.listColumnGap) / cols);
    }

    function setShown(key, shown) {
        if (root.columnFilters)
            root.ui.setColumnFilterShown(key, shown);
        else
            root.ui.setAdvancedFilterCardShown(key, shown);
    }

    function showAll() {
        if (root.columnFilters)
            root.ui.showAllColumnFilters();
        else
            root.ui.showAllAdvancedFilterCards();
    }

    function moveCard(fromKey, toKey) {
        if (root.columnFilters)
            root.ui.moveColumnFilter(fromKey, toKey);
        else
            root.ui.moveAdvancedFilterCard(fromKey, toKey);
    }

    function resetOrder() {
        if (root.columnFilters)
            root.ui.resetColumnFilters();
        else
            root.ui.resetAdvancedFilterCards();
    }

    function keyAtGridPoint(px, py) {
        for (let i = 0; i < orderableRepeater.count; ++i) {
            const item = orderableRepeater.itemAt(i) as OrderableListRow;
            if (item === null || !item.visible)
                continue;
            const itemX = item.dragging ? item.dragStartX : item.x;
            const itemY = item.dragging ? item.dragStartY : item.y;
            if (px >= itemX && px <= itemX + item.width && py >= itemY && py <= itemY + item.height)
                return root.orderedCards[i].key;
        }
        return "";
    }

    // Owner 2026-12-09: spacing from Theme tokens; keep the two columns of check boxes far apart.
    spacing: Theme.gap

    ScrollView {
        id: choiceScroll
        readonly property bool verticalOverflow: root.orderable && choiceScroll.availableHeight > 0 && choiceColumn.implicitHeight > choiceScroll.availableHeight + 0.5
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        rightPadding: choiceScroll.verticalOverflow && choiceScroll.ScrollBar.vertical !== null ? choiceScroll.ScrollBar.vertical.implicitWidth + Theme.spacingSm : 0
        // Only the orderable list takes the view width: a contentWidth set to -1 made the
        // "Campos" popup lose its implicit width and open past the window (HelpAboutQmlTest).
        Binding on contentWidth {
            when: root.orderable
            value: choiceScroll.availableWidth
        }
        ScrollBar.horizontal.policy: root.orderable ? ScrollBar.AlwaysOff : ScrollBar.AsNeeded
        ScrollBar.vertical.policy: root.orderable ? (choiceScroll.verticalOverflow ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff) : ScrollBar.AsNeeded

        Column {
            id: choiceColumn
            spacing: Theme.spacingSm

            AppCheckBox {
                objectName: root.namePrefix + "ChoiceAll"
                visible: root.allAsCheckBox
                height: Theme.chipHeightCompact
                text: "Todos"
                // Checked and locked while every card is shown; checking it shows them all.
                checked: root.hiddenKeys.length === 0
                enabled: root.hiddenKeys.length > 0
                onToggled: {
                    root.showAll();
                    checked = Qt.binding(() => root.hiddenKeys.length === 0);
                }
            }

            Grid {
                id: choiceGrid
                objectName: root.namePrefix + "ChoiceGrid"
                columns: root.columnCount
                flow: Grid.TopToBottom
                // Owner 2026-12-09: keep the two columns far apart (at least Theme.spacingLg * 3).
                // Owner 2026-12-14: shared list column gap token with ColumnFilterPanel.
                columnSpacing: Theme.listColumnGap
                rowSpacing: root.orderable ? 0 : Theme.spacingSm

                Repeater {
                    model: root.orderable ? 0 : root.cards

                    AppCheckBox {
                        id: cardChoice
                        required property var modelData
                        // Marked hidden but still on screen: its filter is active.
                        readonly property bool keptByFilter: !checked && root.shownKeys.indexOf(modelData.key) >= 0
                        objectName: root.namePrefix + "Choice-" + modelData.key
                        height: Theme.chipHeightCompact
                        text: modelData.label + (keptByFilter ? " (filtro ativo)" : "")
                        checked: root.hiddenKeys.indexOf(modelData.key) < 0
                        onToggled: {
                            root.setShown(modelData.key, checked);
                            checked = Qt.binding(() => root.hiddenKeys.indexOf(cardChoice.modelData.key) < 0);
                        }
                    }
                }

                Repeater {
                    id: orderableRepeater
                    model: root.orderable ? root.orderedCards : 0

                    OrderableListRow {
                        id: orderableRow
                        required property int index
                        required property var modelData
                        // Marked hidden but still on screen: its filter is active.
                        readonly property bool keptByFilter: !checked && root.shownKeys.indexOf(modelData.key) >= 0
                        readonly property alias text: rowLabel.text
                        readonly property alias contentItem: rowLabel

                        objectName: root.namePrefix + "Choice-" + modelData.key
                        width: root.orderableColumnWidth > 0 ? root.orderableColumnWidth : implicitWidth
                        color: "transparent"
                        horizontalMargin: 0
                        checked: root.hiddenKeys.indexOf(modelData.key) < 0
                        checkEnabled: true
                        checkBoxObjectName: root.namePrefix + "VisibleBox-" + modelData.key
                        checkAccessibleName: (root.columnFilters ? "Alternar visibilidade do filtro " : "Alternar visibilidade do cartão ") + modelData.label
                        dragHandleObjectName: root.namePrefix + "DragHandle-" + modelData.key
                        dragHandleAccessibleName: "Arrastar " + modelData.label + " para reordenar"
                        dragAxis: Drag.XAndYAxis
                        upButtonObjectName: root.namePrefix + "UpButton-" + modelData.key
                        downButtonObjectName: root.namePrefix + "DownButton-" + modelData.key
                        // Hidden entries stay movable: the order includes every card and line.
                        upEnabled: orderableRow.index > 0
                        downEnabled: orderableRow.index < root.orderedCards.length - 1
                        upAccessibleName: "Mover " + modelData.label + " para cima"
                        downAccessibleName: "Mover " + modelData.label + " para baixo"
                        onCheckToggled: shown => root.setShown(orderableRow.modelData.key, shown)
                        onDragStarted: root.dragSourceKey = orderableRow.modelData.key
                        onDragReleased: function (mouseX, mouseY) {
                            const fromKey = root.dragSourceKey;
                            const point = orderableRow.dragHandleItem.mapToItem(choiceGrid, mouseX, mouseY);
                            root.dragSourceKey = "";
                            orderableRow.restoreDragOrigin();
                            const targetKey = root.keyAtGridPoint(point.x, point.y);
                            if (fromKey === orderableRow.modelData.key && targetKey.length > 0 && targetKey !== fromKey)
                                root.moveCard(fromKey, targetKey);
                        }
                        onMoveUpRequested: {
                            if (orderableRow.index > 0)
                                root.moveCard(orderableRow.modelData.key, root.orderedCards[orderableRow.index - 1].key);
                        }
                        onMoveDownRequested: {
                            if (orderableRow.index + 1 < root.orderedCards.length)
                                root.moveCard(orderableRow.modelData.key, root.orderedCards[orderableRow.index + 1].key);
                        }

                        middleContent: Label {
                            id: rowLabel
                            anchors.fill: parent
                            verticalAlignment: Text.AlignVCenter
                            text: orderableRow.modelData.label + (orderableRow.keptByFilter ? " (filtro ativo)" : "")
                            textFormat: Text.PlainText
                            color: Theme.text
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeBody
                            elide: Text.ElideRight
                            ToolTip.visible: rowLabel.truncated && labelHover.hovered
                            ToolTip.text: rowLabel.text
                            ToolTip.delay: Theme.toolTipDelayMs

                            HoverHandler {
                                id: labelHover
                            }
                        }
                    }
                }
            }
        }
    }

    // Owner 2026-12-16 (P181 (3)): "Restaurar padrao" asks first, as in Tabela and Detalhes.
    ActionButton {
        objectName: root.namePrefix + "RestoreDefaultButton"
        visible: root.orderable
        text: "Restaurar padrão"
        onClicked: restoreConfirm.open()
    }

    RestoreListConfirm {
        id: restoreConfirm
        objectName: root.namePrefix + "RestoreDefaultConfirm"
        onAccepted: root.resetOrder()
    }

    Rectangle {
        Layout.fillWidth: true
        Layout.preferredHeight: 1
        visible: !root.allAsCheckBox
        color: Theme.border
    }

    ActionButton {
        objectName: root.namePrefix + "ShowAllButton"
        Layout.alignment: Qt.AlignRight
        visible: !root.allAsCheckBox
        text: "Mostrar todos"
        enabled: root.hiddenKeys.length > 0
        onClicked: root.showAll()
    }
}
