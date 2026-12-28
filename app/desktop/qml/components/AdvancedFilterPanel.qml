// Advanced filters tab: the scrollable grid of the advanced filter cards.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import SsaConsultaRapida

Rectangle {
    id: root
    required property var filterViewModel
    required property var advanced
    required property var hiddenCards
    property var cardOrder: []
    readonly property alias cardChoices: textFilterGrid.cardChoices
    readonly property alias shownKeys: textFilterGrid.shownKeys
    signal applyRequested

    color: Theme.panel
    border.color: "transparent"
    radius: 0

    function prepareSmokeValues(columnKey, values) {
        return textFilterGrid.prepareSmokeValues(columnKey, values);
    }

    function smokeGridGeometry() {
        return textFilterGrid.smokeGeometry();
    }

    ScrollView {
        id: filterScroll
        objectName: "advancedFilterScroll"
        // Measure at the full viewport width so reserving room for the vertical scroll bar never
        // feeds back into the grid column count (no binding loop).
        readonly property bool verticalOverflow: filterScroll.availableHeight > 0 && textFilterGrid.contentHeightForWidth(filterScroll.width) > filterScroll.availableHeight + 0.5
        anchors.fill: parent
        // Owner 2026-12-14: match the inner margin of the per-column filters tab.
        anchors.margins: Theme.filterPanelMargin
        // Owner 2026-12-15 (questionnaire item 5): show the vertical scroll bar whenever rows
        // extend past the bottom edge, and leave room so it never covers the rightmost cards.
        rightPadding: filterScroll.verticalOverflow ? filterScroll.ScrollBar.vertical.implicitWidth + Theme.spacingSm : 0
        clip: true
        opacity: availableHeight >= 1 ? 1 : 0 // as the list of ColumnFilterPanel
        contentWidth: availableWidth
        contentHeight: textFilterGrid.implicitHeight
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
        ScrollBar.vertical.policy: filterScroll.verticalOverflow ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff

        AdvancedTextFilterGrid {
            id: textFilterGrid
            width: filterScroll.availableWidth
            filterViewModel: root.filterViewModel
            textFilters: root.advanced.text
            advanced: root.advanced
            hiddenCards: root.hiddenCards
            cardOrder: root.cardOrder
            onApplyRequested: root.applyRequested()
        }
    }
}
