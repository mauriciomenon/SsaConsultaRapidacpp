// Indicators per stage of the SSA (owner 2026-12-03, drawing in tests/smoke/AreasLab.qml): one
// card per SAM report family with the count of the current search, the late line of its rule and
// a six-week trend, oldest first. Texts and numbers come ready from StageIndicatorsViewModel.
// Owner 2026-12-04: one row under the table, or a grid of at most `maxColumns` cards per row
// under the details. The rows share the cards evenly (4 cards in 3 columns make 2 rows of 2), so
// no row is left mostly empty; the cards of a grid have one width.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
// IconImage: draws tinted SVG chevrons for the sorted column header.
import QtQuick.Controls.impl
import QtQuick.Layouts
import SsaConsultaRapida

GridLayout {
    id: root
    // StageIndicatorsViewModel.indicators: family, value, caption, late, lateCount, state and
    // trend per card.
    required property var indicators
    // Optional StageIndicatorsViewModel for card clicks (P157 (2)); null keeps cards read-only.
    property var viewModel: null
    // All cards in one row unless a place asks for fewer per row.
    property int maxColumns: indicators.length
    readonly property int cardCount: indicators.length
    property Item activeCardItem: null
    property string activeCardTitle: ""
    property bool showSlowLoading: false
    // Owner 2026-12-17 (P182 (1), P157): named text constants for the stage cards and popup.
    readonly property string locationHeaderText: "Localização"
    readonly property string noDataText: "Sem dados"

    signal openSsaDetailsRequested(string ssaNumber)

    component SortableHeaderCell: Item {
        id: headerCell
        required property string labelText
        required property string columnKey
        required property int columnWidth
        required property string activeSortColumn
        required property bool sortAscending
        readonly property bool isSorted: headerCell.activeSortColumn === headerCell.columnKey

        signal activated

        Layout.preferredWidth: headerCell.columnWidth
        Layout.minimumWidth: headerCell.columnWidth
        Layout.maximumWidth: headerCell.columnWidth
        Layout.fillHeight: true
        activeFocusOnTab: true
        Accessible.role: Accessible.Button
        Accessible.name: headerCell.labelText
        Accessible.onPressAction: headerCell.activated()
        Keys.onReturnPressed: headerCell.activated()
        Keys.onEnterPressed: headerCell.activated()
        Keys.onSpacePressed: headerCell.activated()

        RowLayout {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            spacing: Theme.spacingSm

            Label {
                Layout.maximumWidth: Math.max(0, headerCell.width - (sortArrow.visible ? Theme.stageSsaListSortArrowSize + Theme.spacingSm : 0))
                text: headerCell.labelText
                color: Theme.text
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeCaption
                font.bold: true
                elide: Text.ElideRight
            }
            IconImage {
                id: sortArrow
                objectName: headerCell.isSorted ? "stageSsaListSortArrow" : ""
                visible: headerCell.isSorted
                Layout.alignment: Qt.AlignVCenter
                Layout.preferredWidth: Theme.stageSsaListSortArrowSize
                Layout.preferredHeight: Theme.stageSsaListSortArrowSize
                source: Qt.resolvedUrl(headerCell.sortAscending ? "../icons/chevron-up.svg" : "../icons/chevron-down.svg")
                sourceSize: Qt.size(Theme.stageSsaListSortArrowSize, Theme.stageSsaListSortArrowSize)
                color: Theme.text
            }
            Item {
                Layout.fillWidth: true
            }
        }

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: headerCell.activated()
        }
    }

    function openCardPopup(cardItem, cardIndex, family) {
        if (root.viewModel === null)
            return;
        root.activeCardItem = cardItem;
        root.activeCardTitle = String(family ?? "");
        root.showSlowLoading = false;
        root.viewModel.loadSsaList(cardIndex);
        if (root.viewModel.ssaListLoading)
            slowLoadingTimer.restart();
        else
            slowLoadingTimer.stop();
        stageSsaPopup.updatePopupGeometry();
        if (!stageSsaPopup.visible)
            stageSsaPopup.open();
    }

    // Search results changed or the strip hid: the card list belongs to the search on screen.
    onIndicatorsChanged: {
        if (stageSsaPopup.visible)
            stageSsaPopup.close();
    }
    onVisibleChanged: {
        if (!visible && stageSsaPopup.visible)
            stageSsaPopup.close();
    }

    // A layout fills the height by default: under the filters in Main.qml the strip took the
    // whole band and left no room for them (capture of split "a", 2026-12-04).
    Layout.fillHeight: false
    columns: root.cardCount > 0 ? Math.ceil(root.cardCount / Math.ceil(root.cardCount / Math.max(1, root.maxColumns))) : 1
    columnSpacing: Theme.gap
    rowSpacing: Theme.gap
    uniformCellWidths: true

    Repeater {
        model: root.indicators

        Rectangle {
            id: card
            required property int index
            required property var modelData
            readonly property bool known: modelData.value !== root.noDataText
            readonly property real trendMax: Math.max(0, ...modelData.trend)
            // Owner 2026-12-04: the color tells the state of the data, the level of the late line
            // the view model gives (item 8: green, yellow up to 5%, orange up to 15%, red above);
            // a card whose late line has no number has no state.
            readonly property bool counted: typeof modelData.lateCount === "number"
            readonly property color stateColor: Theme.dataStateColor(modelData.state)
            // The lines a narrow card or a larger letter cuts, whole under the mouse (rule 39).
            readonly property string cutLines: [captionLabel, lateLabel, partialLabel].filter(label => label.truncated).map(label => label.text).join("\n")

            objectName: "stageIndicatorCard"
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredHeight: cardColumn.implicitHeight + 2 * Theme.gap
            color: Theme.panelRaised
            border.color: cardMouse.containsMouse && root.viewModel !== null ? Theme.accent : Theme.border
            radius: Theme.radius
            ToolTip.visible: cardMouse.containsMouse && card.cutLines.length > 0
            ToolTip.text: card.cutLines
            ToolTip.delay: Theme.toolTipDelayMs

            // The state stripe along the left border, inside it.
            Rectangle {
                objectName: "stageIndicatorStripe"
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.margins: card.border.width
                width: Theme.spacingSm
                radius: Theme.radius
                color: card.stateColor
            }

            ColumnLayout {
                id: cardColumn
                anchors.fill: parent
                anchors.margins: Theme.gap
                anchors.leftMargin: Theme.gap + Theme.spacingSm
                spacing: Theme.spacingSm / 2

                Label {
                    objectName: "stageIndicatorFamily"
                    Layout.fillWidth: true
                    text: card.modelData.family
                    color: Theme.mutedText
                    font.pixelSize: Theme.fontSizeLabel
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.gap
                    Label {
                        id: valueLabel
                        objectName: "stageIndicatorValue"
                        text: card.modelData.value
                        color: card.known ? Theme.text : Theme.mutedText
                        font.pixelSize: Theme.fontSizeHeader
                        font.weight: Font.DemiBold
                    }
                    Label {
                        id: captionLabel
                        objectName: "stageIndicatorCaption"
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignBaseline
                        text: card.modelData.caption
                        color: Theme.text
                        font.pixelSize: Theme.fontSizeMicro
                        elide: Text.ElideRight
                    }
                    // Six weeks, oldest first; the tallest bar is as high as the number.
                    Item {
                        id: trendArea
                        objectName: "stageIndicatorTrend"
                        visible: card.modelData.trend.length > 0
                        Layout.alignment: Qt.AlignBottom
                        Layout.preferredWidth: bars.implicitWidth
                        Layout.preferredHeight: valueLabel.implicitHeight

                        Row {
                            id: bars
                            anchors.bottom: parent.bottom
                            height: trendArea.height
                            spacing: Theme.spacingSm / 2

                            Repeater {
                                model: card.modelData.trend

                                Rectangle {
                                    required property real modelData
                                    objectName: "stageIndicatorBar"
                                    anchors.bottom: parent.bottom
                                    width: Theme.spacingSm
                                    height: card.trendMax > 0 ? trendArea.height * modelData / card.trendMax : 0
                                    // A trend is not a state.
                                    color: Theme.stateNone
                                }
                            }
                        }
                    }
                }
                Label {
                    id: lateLabel
                    objectName: "stageIndicatorLate"
                    Layout.fillWidth: true
                    text: card.modelData.late
                    // Red only for SSAs late or in deviation; "0 em desvio" and "sem dado" muted.
                    color: card.counted && card.modelData.lateCount > 0 ? Theme.dangerStrong : Theme.mutedText
                    font.pixelSize: Theme.fontSizeMicro
                    elide: Text.ElideRight
                }
                // Owner 2026-12-17 (P196): the wait after a partial execution (R07), a line of its
                // own on the Programacao card; empty on the others, which keep the same height.
                Label {
                    id: partialLabel
                    objectName: "stageIndicatorPartial"
                    Layout.fillWidth: true
                    text: card.modelData.partial ?? ""
                    color: Theme.mutedText
                    font.pixelSize: Theme.fontSizeMicro
                    elide: Text.ElideRight
                }
            }

            MouseArea {
                id: cardMouse
                anchors.fill: parent
                enabled: root.viewModel !== null
                hoverEnabled: true
                cursorShape: root.viewModel !== null ? Qt.PointingHandCursor : Qt.ArrowCursor
                onClicked: root.openCardPopup(card, card.index, card.modelData.family)
            }
        }
    }

    Timer {
        id: slowLoadingTimer
        interval: Theme.slowLoadingDelayMs
        repeat: false
        onTriggered: {
            if (stageSsaPopup.visible && root.viewModel !== null && root.viewModel.ssaListLoading) {
                root.showSlowLoading = true;
                stageSsaPopup.updatePopupGeometry();
            }
        }
    }

    TextMetrics {
        id: locationSampleMetrics
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeBody
        text: Theme.stageSsaListLocationSample
    }

    TextMetrics {
        id: locationHeaderMetrics
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeCaption
        font.bold: true
        text: root.locationHeaderText
    }

    Connections {
        target: root.viewModel
        function onChanged() {
            if (stageSsaPopup.visible)
                stageSsaPopup.close();
        }
        function onSsaListChanged() {
            if (root.viewModel.ssaListLoading) {
                if (stageSsaPopup.visible && !root.showSlowLoading && !slowLoadingTimer.running)
                    slowLoadingTimer.restart();
            } else {
                slowLoadingTimer.stop();
                root.showSlowLoading = false;
            }
            if (stageSsaPopup.visible)
                stageSsaPopup.updatePopupGeometry();
        }
    }

    // Owner 2026-12-16 (P157 (2)): clicking a stage card opens a popup above the card with the
    // SSAs counted in that stage; clicking an SSA number emits openSsaDetailsRequested.
    Popup {
        id: stageSsaPopup
        objectName: "stageSsaListPopup"
        parent: Overlay.overlay
        modal: false
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        padding: Theme.cardPadding
        readonly property string sortColumn: root.viewModel !== null ? String(root.viewModel.ssaListSortColumn ?? "") : ""
        readonly property bool sortAscending: root.viewModel !== null && root.viewModel.ssaListSortAscending === true
        // Owner 2026-12-17 (P182 (1)): fixed-length 8-char location sample plus Theme padding, or
        // the Localizacao header with its sort arrow, whichever is wider.
        readonly property int locationColumnWidth: {
            const sampleWidth = Math.ceil(Math.max(locationSampleMetrics.advanceWidth, locationSampleMetrics.width)) + Theme.stageSsaListLocationPadding;
            const headerWidth = Math.ceil(Math.max(locationHeaderMetrics.advanceWidth, locationHeaderMetrics.width)) + Theme.spacingSm + Theme.stageSsaListSortArrowSize + Theme.stageSsaListLocationPadding;
            return Math.max(sampleWidth, headerWidth);
        }

        function resolvePopupGeometry() {
            const overlayRoot = Overlay.overlay;
            const host = overlayRoot !== null ? overlayRoot : root;
            const anchor = root.activeCardItem;
            if (anchor === null) {
                return ({
                        x: Theme.popupMargin,
                        y: Theme.popupMargin,
                        w: Theme.stageSsaListPopupMaxWidth,
                        h: Theme.popupPreferredHeight
                    });
            }
            const win = anchor.Window.window;
            const boundsWidth = win !== null && win.width > 0 ? win.width : host.width;
            const boundsHeight = win !== null && win.height > 0 ? win.height : host.height;
            const origin = anchor.mapToItem(host, 0, 0);
            const availableWidth = Math.max(Theme.stageSsaListPopupMinWidth, boundsWidth - 2 * Theme.popupMargin);
            const popupWidth = Math.min(Theme.stageSsaListPopupMaxWidth, availableWidth);
            const x = Theme.clampedPopupX(boundsWidth, origin.x + popupWidth, popupWidth);
            const loading = root.viewModel !== null && root.viewModel.ssaListLoading;
            const hasError = root.viewModel !== null && root.viewModel.ssaListError.length > 0;
            const rowCount = root.viewModel !== null && !loading && !hasError ? root.viewModel.ssaList.length : 0;
            const isTruncated = root.viewModel !== null && !loading && !hasError && root.viewModel.ssaListTruncated;
            const listHeight = rowCount > 0 ? Math.min(Theme.popupMaxHeight, rowCount * Theme.listRowHeight + 2 * Theme.listFrameInset) : (hasError ? Math.max(Theme.controlHeight, errorLabel.implicitHeight) : Theme.controlHeight);
            const headerHeight = Math.max(Theme.iconBoxSmall, popupHeader.implicitHeight);
            const tableHeaderHeight = rowCount > 0 ? Theme.controlHeight + popupColumn.spacing : 0;
            const truncatedHeight = isTruncated ? Math.max(Theme.fontSizeCaption, truncatedLabel.implicitHeight) + popupColumn.spacing : 0;
            const preferredHeight = stageSsaPopup.topPadding + stageSsaPopup.bottomPadding + headerHeight + popupColumn.spacing + tableHeaderHeight + listHeight + truncatedHeight;
            const availableAbove = origin.y - Theme.shortcutGap - Theme.popupMargin;
            const maxHeight = Math.max(Theme.controlHeight * 3, boundsHeight - 2 * Theme.popupMargin);
            if (availableAbove >= Theme.controlHeight * 3) {
                const h = Math.min(preferredHeight, availableAbove, maxHeight);
                const y = Math.max(Theme.popupMargin, origin.y - Theme.shortcutGap - h);
                return ({
                        x: x,
                        y: y,
                        w: popupWidth,
                        h: h
                    });
            }
            const h = Theme.clampedPopupHeight(boundsHeight, preferredHeight, 0);
            const y = Theme.clampedPopupY(boundsHeight, origin.y, anchor.height, h);
            return ({
                    x: x,
                    y: y,
                    w: popupWidth,
                    h: h
                });
        }

        function updatePopupGeometry() {
            const g = stageSsaPopup.resolvePopupGeometry();
            stageSsaPopup.x = g.x;
            stageSsaPopup.y = g.y;
            stageSsaPopup.width = g.w;
            stageSsaPopup.height = g.h;
        }

        onAboutToShow: stageSsaPopup.updatePopupGeometry()
        onOpened: stageSsaPopup.updatePopupGeometry()
        onClosed: {
            slowLoadingTimer.stop();
            root.showSlowLoading = false;
        }

        Connections {
            target: root.Window.window
            function onWidthChanged() {
                if (stageSsaPopup.visible)
                    stageSsaPopup.updatePopupGeometry();
            }
            function onHeightChanged() {
                if (stageSsaPopup.visible)
                    stageSsaPopup.updatePopupGeometry();
            }
        }

        background: Rectangle {
            color: Theme.panelRaised
            border.color: Theme.border
            border.width: 1
            radius: Theme.radius
        }

        contentItem: ColumnLayout {
            id: popupColumn
            spacing: Theme.gap

            RowLayout {
                id: popupHeader
                Layout.fillWidth: true
                spacing: Theme.gap

                Label {
                    id: stageSsaListTitle
                    objectName: "stageSsaListTitle"
                    function activateWorstCaseSort() {
                        if (root.viewModel !== null)
                            root.viewModel.sortSsaListByWorstCase();
                    }

                    text: root.activeCardTitle
                    color: Theme.text
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeLabel
                    font.bold: true
                    activeFocusOnTab: true
                    Accessible.role: Accessible.Button
                    Accessible.name: stageSsaListTitle.text
                    Accessible.onPressAction: stageSsaListTitle.activateWorstCaseSort()
                    Keys.onReturnPressed: stageSsaListTitle.activateWorstCaseSort()
                    Keys.onEnterPressed: stageSsaListTitle.activateWorstCaseSort()
                    Keys.onSpacePressed: stageSsaListTitle.activateWorstCaseSort()
                    ToolTip.visible: titleMouse.containsMouse
                    ToolTip.text: "Ordenar pelo pior caso"
                    ToolTip.delay: Theme.toolTipDelayMs

                    MouseArea {
                        id: titleMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: stageSsaListTitle.activateWorstCaseSort()
                    }
                }
                Label {
                    objectName: "stageSsaListCount"
                    visible: root.viewModel !== null && !root.viewModel.ssaListLoading && root.viewModel.ssaListError.length === 0
                    text: root.viewModel !== null ? "(" + root.viewModel.ssaListTotal + ")" : ""
                    color: Theme.mutedText
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeBody
                }
                Item {
                    Layout.fillWidth: true
                }
                IconButton {
                    objectName: "stageSsaListClose"
                    symbol: "close"
                    hint: "Fechar"
                    small: true
                    onClicked: stageSsaPopup.close()
                }
            }

            Label {
                id: truncatedLabel
                objectName: "stageSsaListTruncated"
                Layout.fillWidth: true
                visible: root.viewModel !== null && !root.viewModel.ssaListLoading && root.viewModel.ssaListError.length === 0 && root.viewModel.ssaListTruncated
                text: root.viewModel !== null ? "Mostrando " + root.viewModel.ssaList.length + " de " + root.viewModel.ssaListTotal : ""
                color: Theme.mutedText
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeCaption
                elide: Text.ElideRight
            }

            Label {
                id: errorLabel
                objectName: "stageSsaListError"
                Layout.fillWidth: true
                visible: root.viewModel !== null && root.viewModel.ssaListError.length > 0
                text: root.viewModel !== null ? root.viewModel.ssaListError : ""
                color: Theme.danger
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeBody
                wrapMode: Text.Wrap
            }

            Label {
                objectName: "stageSsaListLoading"
                Layout.fillWidth: true
                visible: root.showSlowLoading && root.viewModel !== null && root.viewModel.ssaListLoading
                text: "Consultando..."
                color: Theme.mutedText
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeBody
            }

            Label {
                objectName: "stageSsaListEmpty"
                Layout.fillWidth: true
                visible: root.viewModel !== null && !root.viewModel.ssaListLoading && root.viewModel.ssaListError.length === 0 && root.viewModel.ssaList.length === 0
                text: root.noDataText
                color: Theme.mutedText
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeBody
            }

            Rectangle {
                id: tableHeaderRow
                Layout.fillWidth: true
                Layout.preferredHeight: Theme.controlHeight
                visible: ssaListFrame.visible
                color: Theme.tableHeader
                border.color: Theme.borderSoft
                radius: Theme.radius

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.gap + Theme.listFrameInset
                    anchors.rightMargin: Theme.gap + Theme.listFrameInset
                    spacing: Theme.gap

                    Item {
                        objectName: "stageSsaListHeaderStatus"
                        Layout.preferredWidth: Theme.stageSsaListStatusWidth
                        Layout.minimumWidth: Theme.stageSsaListStatusWidth
                        Layout.maximumWidth: Theme.stageSsaListStatusWidth
                    }
                    SortableHeaderCell {
                        objectName: "stageSsaListHeaderNumber"
                        labelText: "SSA"
                        columnKey: "number"
                        columnWidth: Theme.stageSsaListNumberWidth
                        activeSortColumn: stageSsaPopup.sortColumn
                        sortAscending: stageSsaPopup.sortAscending
                        onActivated: {
                            if (root.viewModel !== null)
                                root.viewModel.sortSsaList("number");
                        }
                    }
                    SortableHeaderCell {
                        objectName: "stageSsaListHeaderLocation"
                        labelText: root.locationHeaderText
                        columnKey: "location"
                        columnWidth: stageSsaPopup.locationColumnWidth
                        activeSortColumn: stageSsaPopup.sortColumn
                        sortAscending: stageSsaPopup.sortAscending
                        onActivated: {
                            if (root.viewModel !== null)
                                root.viewModel.sortSsaList("location");
                        }
                    }
                    Label {
                        objectName: "stageSsaListHeaderDescription"
                        Layout.fillWidth: true
                        text: "Descrição"
                        color: Theme.text
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeCaption
                        font.bold: true
                        elide: Text.ElideRight
                    }
                }
            }

            Rectangle {
                id: ssaListFrame
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: root.viewModel !== null && !root.viewModel.ssaListLoading && root.viewModel.ssaListError.length === 0 && root.viewModel.ssaList.length > 0
                color: Theme.window
                border.color: Theme.border
                radius: Theme.radius
                clip: true

                ListView {
                    id: ssaListView
                    objectName: "stageSsaListView"
                    anchors.fill: parent
                    anchors.margins: Theme.listFrameInset
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    model: stageSsaPopup.visible && root.viewModel !== null ? root.viewModel.ssaList : []
                    ScrollBar.vertical: ScrollBar {
                        id: ssaListScrollBar
                    }

                    delegate: Rectangle {
                        id: ssaRow
                        required property int index
                        required property var modelData
                        readonly property string ssaNumber: String(ssaRow.modelData.number ?? "")
                        readonly property string ssaLocation: String(ssaRow.modelData.location ?? "")
                        readonly property string ssaDescription: Theme.oneLine(ssaRow.modelData.description)
                        readonly property bool ssaOverdue: ssaRow.modelData.overdue === true

                        width: ssaListView.width
                        height: Theme.listRowHeight
                        color: ssaRow.index % 2 === 0 ? Theme.panel : Theme.rowAlt

                        Rectangle {
                            objectName: "stageSsaRowLine"
                            anchors.bottom: parent.bottom
                            width: parent.width
                            height: 1
                            color: Theme.borderSoft
                            visible: ssaRow.index < ssaListView.count - 1
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: Theme.gap
                            anchors.rightMargin: Theme.gap + (ssaListScrollBar.visible ? ssaListScrollBar.width : 0)
                            spacing: Theme.gap

                            Item {
                                objectName: "stageSsaStatusCell-" + ssaRow.index
                                Layout.preferredWidth: Theme.stageSsaListStatusWidth
                                Layout.minimumWidth: Theme.stageSsaListStatusWidth
                                Layout.maximumWidth: Theme.stageSsaListStatusWidth
                                Layout.fillHeight: true

                                Rectangle {
                                    id: overdueSquare
                                    objectName: "stageSsaOverdue-" + ssaRow.index
                                    anchors.centerIn: parent
                                    width: Theme.stageSsaListStatusSquareSize
                                    height: Theme.stageSsaListStatusSquareSize
                                    visible: ssaRow.ssaOverdue
                                    color: Theme.danger
                                    ToolTip.visible: overdueHover.hovered && visible
                                    ToolTip.text: "Atrasada"
                                    ToolTip.delay: Theme.toolTipDelayMs

                                    HoverHandler {
                                        id: overdueHover
                                    }
                                }
                            }

                            Label {
                                objectName: "stageSsaNumber-" + ssaRow.index
                                Layout.preferredWidth: Theme.stageSsaListNumberWidth
                                Layout.minimumWidth: Theme.stageSsaListNumberWidth
                                Layout.maximumWidth: Theme.stageSsaListNumberWidth
                                Layout.fillHeight: true
                                verticalAlignment: Text.AlignVCenter
                                text: ssaRow.ssaNumber
                                textFormat: Text.PlainText
                                color: Theme.link
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSizeBody
                                font.underline: true
                                elide: Text.ElideRight

                                MouseArea {
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    ToolTip.visible: containsMouse
                                    ToolTip.text: "Abrir janela de detalhes (grafo)"
                                    ToolTip.delay: Theme.toolTipDelayMs
                                    onClicked: {
                                        const number = ssaRow.ssaNumber;
                                        stageSsaPopup.close();
                                        if (number.length > 0)
                                            root.openSsaDetailsRequested(number);
                                    }
                                }
                            }

                            Label {
                                objectName: "stageSsaLocation-" + ssaRow.index
                                Layout.preferredWidth: stageSsaPopup.locationColumnWidth
                                Layout.minimumWidth: stageSsaPopup.locationColumnWidth
                                Layout.maximumWidth: stageSsaPopup.locationColumnWidth
                                Layout.fillHeight: true
                                verticalAlignment: Text.AlignVCenter
                                text: ssaRow.ssaLocation
                                textFormat: Text.PlainText
                                color: Theme.text
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSizeBody
                                elide: Text.ElideRight
                                ToolTip.visible: locationHover.hovered && truncated
                                ToolTip.text: text
                                ToolTip.delay: Theme.toolTipDelayMs

                                HoverHandler {
                                    id: locationHover
                                }
                            }

                            Label {
                                objectName: "stageSsaDescription-" + ssaRow.index
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                verticalAlignment: Text.AlignVCenter
                                text: ssaRow.ssaDescription
                                textFormat: Text.PlainText
                                color: Theme.text
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSizeBody
                                // Owner 2026-12-17 (P192): no preview of the whole description on
                                // hover; the text took the whole screen and hid the next rows.
                                elide: Text.ElideRight
                            }
                        }
                    }
                }
            }
        }
    }
}
