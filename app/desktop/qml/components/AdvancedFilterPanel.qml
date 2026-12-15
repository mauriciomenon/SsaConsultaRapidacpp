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
        anchors.fill: parent
        // Owner 2026-12-14: match the inner margin of the per-column filters tab.
        anchors.margins: Theme.filterPanelMargin
        clip: true
        contentWidth: availableWidth

        AdvancedTextFilterGrid {
            id: textFilterGrid
            width: parent.width
            filterViewModel: root.filterViewModel
            textFilters: root.advanced.text
            advanced: root.advanced
            hiddenCards: root.hiddenCards
            onApplyRequested: root.applyRequested()
        }
    }
}
