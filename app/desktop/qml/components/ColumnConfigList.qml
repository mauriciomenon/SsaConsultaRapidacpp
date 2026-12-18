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
    property int dragSourceRow: -1
    readonly property int filterDelayMs: 180
    readonly property int dragHandleWidth: 30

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

        AppTextField {
            id: columnFilter
            objectName: "columnFilterField"
            Layout.fillWidth: true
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

        // The room of the list; its frame takes the whole rows that fit and leaves the rest (less
        // than a row) under it, so the last row on screen is never cut (N08, applied by Claude).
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

                    delegate: Rectangle {
                        id: columnDelegate
                        required property int index
                        required property string columnKey
                        required property string columnLabel
                        required property string columnWholeLabel
                        required property bool columnVisible
                        required property bool columnVisibilityChangeEnabled
                        required property int columnWidth
                        property bool dragging: dragMouseArea.pressed
                        property real dragStartY: 0

                        width: columnList.width
                        height: Theme.listRowHeight
                        z: columnDelegate.dragging ? 2 : 0
                        opacity: columnDelegate.dragging ? 0.82 : 1.0
                        color: columnDelegate.index % 2 === 0 ? Theme.panel : Theme.rowAlt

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

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: Theme.gap
                            anchors.rightMargin: Theme.gap
                            spacing: Theme.gap

                            AppCheckBox {
                                id: visibleBox
                                objectName: "columnVisibleBox"
                                Layout.preferredWidth: visibleBox.indicator.width
                                // A locked box looks locked, as a disabled icon button does.
                                opacity: enabled ? 1.0 : 0.5
                                checked: columnDelegate.columnVisible
                                enabled: columnDelegate.columnVisibilityChangeEnabled
                                // Owner 2026-12-09: the line "Colunas visiveis e largura da
                                // tabela" of Preferencias became these two tips.
                                ToolTip.visible: hovered
                                ToolTip.text: "Coluna visível na tabela"
                                ToolTip.delay: Theme.toolTipDelayMs
                                Accessible.name: "Alternar visibilidade da coluna " + columnDelegate.columnLabel
                                onToggled: root.viewModel.setColumnVisibleByKey(columnDelegate.columnKey, checked)
                            }
                            Rectangle {
                                id: dragHandle
                                objectName: "columnDragHandle"
                                Layout.preferredWidth: root.dragHandleWidth
                                Layout.fillHeight: true
                                color: dragMouseArea.containsMouse ? Theme.accentSoft : "transparent"
                                radius: Theme.radius

                                Text {
                                    anchors.centerIn: parent
                                    text: "..."
                                    color: Theme.mutedText
                                    font.bold: true
                                    font.pixelSize: Theme.fontSizeBody
                                }

                                MouseArea {
                                    id: dragMouseArea
                                    anchors.fill: parent
                                    cursorShape: Qt.OpenHandCursor
                                    hoverEnabled: true
                                    drag.target: columnDelegate
                                    drag.axis: Drag.YAxis
                                    onPressed: {
                                        root.dragSourceRow = columnDelegate.index;
                                        columnDelegate.dragStartY = columnDelegate.y;
                                    }
                                    // Drag.active going false sends only a leave event, never a
                                    // drop: the release point picks the target row instead.
                                    onReleased: function (mouse) {
                                        const from = root.dragSourceRow;
                                        const point = dragMouseArea.mapToItem(columnList.contentItem, mouse.x, mouse.y);
                                        root.dragSourceRow = -1;
                                        columnDelegate.x = 0;
                                        columnDelegate.y = columnDelegate.dragStartY;
                                        const target = columnList.indexAt(point.x, point.y);
                                        if (from === columnDelegate.index && target >= 0 && target !== from)
                                            root.viewModel.moveColumn(from, target);
                                    }
                                    ToolTip.visible: containsMouse
                                    ToolTip.text: "Arraste para reordenar"
                                    ToolTip.delay: Theme.toolTipDelayMs
                                }
                            }
                            Label {
                                objectName: "columnDisplayLabel"
                                Layout.preferredWidth: Theme.columnConfigLabelWidth
                                Layout.maximumWidth: Theme.columnConfigLabelWidth
                                text: columnDelegate.columnLabel
                                color: Theme.text
                                elide: Text.ElideRight
                            }
                            Label {
                                objectName: "columnWholeLabel"
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                // Owner 2026-12-16 (P179 (7)): show the long human label, never the DB column key.
                                text: columnDelegate.columnWholeLabel
                                color: Theme.mutedText
                                elide: Text.ElideRight
                            }
                            AppSpinBox {
                                id: widthSpin
                                objectName: "columnWidthSpin"
                                from: root.viewModel.minColumnWidth
                                to: root.viewModel.maxColumnWidth
                                stepSize: 5
                                modelValue: columnDelegate.columnWidth
                                ToolTip.visible: hovered
                                ToolTip.text: "Largura da coluna na tabela (px)"
                                ToolTip.delay: Theme.toolTipDelayMs
                                onValueModified: root.viewModel.setColumnWidth(columnDelegate.columnKey, value)
                            }
                            IconButton {
                                objectName: "columnUpButton"
                                symbol: "chevron-up"
                                hint: "Subir"
                                small: true
                                enabled: columnDelegate.index > 0 && columnDelegate.columnVisible
                                Accessible.name: "Mover coluna para cima"
                                onClicked: root.viewModel.moveColumn(columnDelegate.index, columnDelegate.index - 1)
                            }
                            IconButton {
                                objectName: "columnDownButton"
                                symbol: "chevron-down"
                                hint: "Descer"
                                small: true
                                enabled: columnDelegate.index < columnList.count - 1 && columnDelegate.columnVisible
                                Accessible.name: "Mover coluna para baixo"
                                onClicked: root.viewModel.moveColumn(columnDelegate.index, columnDelegate.index + 1)
                            }
                        }
                    }
                }
            }
        }
    }
}
