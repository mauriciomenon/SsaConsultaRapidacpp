// Editable list of the table columns: filter by name, toggle visibility and reorder by dragging
// or with the arrow buttons. Shared by the column selector popup and the preferences window.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

Item {
    id: root
    required property var viewModel
    // Zero where the list sits in a card that already has a margin.
    property int contentMargin: Theme.cardGap
    // Optional item placed on the right of the filter field (Preferencias > Tabela; null in
    // ColumnSelectorPopup so its layout stays unchanged).
    property Component filterTrailing: null
    property int dragSourceRow: -1
    readonly property int filterDelayMs: 180

    // The column selector and Preferences share one model filter; each editor calls this when
    // it opens so the list matches its own filter field.
    function applyOwnFilter() {
        root.viewModel.setFilterText(columnFilter.text);
    }

    // Each editor calls this when it closes: a keystroke still waiting for its debounce must
    // not filter the list of the editor that opens next.
    function dropPendingFilter() {
        columnFilterTimer.stop();
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: root.contentMargin
        spacing: Theme.gap

        RowLayout {
            id: filterRow
            Layout.fillWidth: true
            spacing: Theme.spacingLg

            AppTextField {
                id: columnFilter
                objectName: "columnFilterField"
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                placeholderText: "Filtrar colunas por nome ou chave"
                selectByMouse: true

                Timer {
                    id: columnFilterTimer
                    interval: root.filterDelayMs
                    repeat: false
                    onTriggered: root.viewModel.setFilterText(columnFilter.text)
                }

                onTextChanged: columnFilterTimer.restart()
            }

            Loader {
                id: filterTrailingLoader
                objectName: "columnFilterTrailingLoader"
                active: root.filterTrailing !== null
                visible: active
                Layout.alignment: Qt.AlignVCenter
                sourceComponent: root.filterTrailing
            }
        }

        // The room of the list; its frame takes the whole rows that fit and leaves the rest (less
        // than a row) under it, so the last row on screen is never cut (N08).
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            Rectangle {
                objectName: "columnConfigFrame"
                width: parent.width
                height: Theme.wholeRowsHeight(parent.height, Theme.listRowHeight)
                color: Theme.window
                border.color: Theme.border
                radius: Theme.radius
                clip: true

                ListView {
                    id: columnList
                    objectName: "columnConfigRows"
                    anchors.fill: parent
                    anchors.margins: Theme.listFrameInset
                    clip: true
                    model: root.viewModel

                    delegate: OrderableListRow {
                        id: columnDelegate
                        required property int index
                        required property string columnKey
                        required property string columnLabel
                        required property string columnWholeLabel
                        required property bool columnVisible
                        required property bool columnVisibilityChangeEnabled
                        required property int columnWidth
                        required property int columnDefaultWidth

                        width: columnList.width
                        color: columnDelegate.index % 2 === 0 ? Theme.panel : Theme.rowAlt
                        horizontalMargin: Theme.gap
                        checked: columnDelegate.columnVisible
                        checkEnabled: columnDelegate.columnVisibilityChangeEnabled
                        checkBoxObjectName: "columnVisibleBox"
                        // Owner 2026-12-09: the line "Colunas visiveis e largura da
                        // tabela" of Preferencias became these two tips.
                        checkToolTipText: "Coluna visível na tabela"
                        checkAccessibleName: "Alternar visibilidade da coluna " + columnDelegate.columnLabel
                        dragHandleObjectName: "columnDragHandle"
                        dragHandleAccessibleName: "Arrastar coluna " + columnDelegate.columnLabel + " para reordenar"
                        dragAxis: Drag.YAxis
                        upButtonObjectName: "columnUpButton"
                        downButtonObjectName: "columnDownButton"
                        upEnabled: columnDelegate.index > 0 && columnDelegate.columnVisible
                        downEnabled: columnDelegate.index < columnList.count - 1 && columnDelegate.columnVisible
                        upAccessibleName: "Mover coluna para cima"
                        downAccessibleName: "Mover coluna para baixo"
                        onCheckToggled: shown => root.viewModel.setColumnVisibleByKey(columnDelegate.columnKey, shown)
                        onDragStarted: root.dragSourceRow = columnDelegate.index
                        onDragReleased: function (mouseX, mouseY) {
                            const from = root.dragSourceRow;
                            const point = columnDelegate.dragHandleItem.mapToItem(columnList.contentItem, mouseX, mouseY);
                            root.dragSourceRow = -1;
                            columnDelegate.restoreDragOrigin();
                            const target = columnList.indexAt(point.x, point.y);
                            if (from === columnDelegate.index && target >= 0 && target !== from)
                                root.viewModel.moveColumn(from, target);
                        }
                        onMoveUpRequested: root.viewModel.moveColumn(columnDelegate.index, columnDelegate.index - 1)
                        onMoveDownRequested: root.viewModel.moveColumn(columnDelegate.index, columnDelegate.index + 1)

                        // F2-15 / P190 (5): one soft line at the bottom of each row except the
                        // last, avoiding a contentY binding on every delegate while scrolling.
                        Rectangle {
                            objectName: "columnRowLine"
                            anchors.bottom: parent.bottom
                            width: parent.width
                            height: 1
                            color: Theme.borderSoft
                            visible: columnDelegate.index < columnList.count - 1
                        }

                        middleContent: RowLayout {
                            anchors.fill: parent
                            spacing: Theme.gap

                            Label {
                                id: shortName
                                objectName: "columnDisplayLabel"
                                Layout.preferredWidth: Theme.columnConfigLabelWidth
                                Layout.maximumWidth: Theme.columnConfigLabelWidth
                                text: columnDelegate.columnLabel
                                color: Theme.text
                                font.pixelSize: Theme.fontSizeBody
                                elide: Text.ElideRight
                                ToolTip.visible: shortNameHover.hovered && shortName.truncated
                                ToolTip.text: text
                                ToolTip.delay: Theme.toolTipDelayMs

                                HoverHandler {
                                    id: shortNameHover
                                }
                            }
                            Label {
                                id: wholeName
                                objectName: "columnWholeLabel"
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                // Owner 2026-12-16 (P179 (7)): show the long human label, never the DB column key.
                                text: columnDelegate.columnWholeLabel
                                color: Theme.mutedText
                                font.pixelSize: Theme.fontSizeBody
                                elide: Text.ElideRight
                                ToolTip.visible: wholeNameHover.hovered && wholeName.truncated
                                ToolTip.text: text
                                ToolTip.delay: Theme.toolTipDelayMs

                                HoverHandler {
                                    id: wholeNameHover
                                }
                            }
                            AppSpinBox {
                                id: widthSpin
                                objectName: "columnWidthSpin"
                                // A default width below the narrowest one a user can set shows as it is.
                                from: Math.min(root.viewModel.minColumnWidth, columnDelegate.columnDefaultWidth)
                                to: root.viewModel.maxColumnWidth
                                stepSize: 5
                                // The width the table shows (rule 40: a default width grows with the font).
                                modelValue: Theme.columnDisplayWidth(columnDelegate.columnWidth, columnDelegate.columnDefaultWidth)
                                ToolTip.visible: hovered
                                ToolTip.text: "Largura da coluna na tabela (px)"
                                ToolTip.delay: Theme.toolTipDelayMs
                                onValueModified: root.viewModel.setColumnWidth(columnDelegate.columnKey, value)
                            }
                        }
                    }
                }
            }
        }
    }
}
