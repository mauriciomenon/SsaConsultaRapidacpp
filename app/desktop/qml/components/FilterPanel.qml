// Filter pane of the main window: per-column and advanced tabs, the status exclusion check box
// and the button that chooses which advanced cards are shown (on the per-column tab, which
// column lines).
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

Rectangle {
    id: root
    required property var filterViewModel
    required property var ui
    property int selectedTabIndex: 1
    property int focusColumnRequest: filterViewModel.focusColumnRequest
    readonly property var advanced: filterViewModel.advanced
    // Inner margin around the filter header and tab stack (left + right = 2 * panelMargin).
    readonly property int panelMargin: 8
    // Upper bound for the per-column / advanced tab bar width before leaving room for "Campos".
    readonly property int filterTabsMaxWidth: 330
    readonly property string columnTabText: "Por coluna"
    readonly property string advancedTabText: "Avançados"
    // For the Filtros tab of Preferencias.
    readonly property alias advancedCardChoices: advancedPanel.cardChoices
    readonly property alias advancedShownKeys: advancedPanel.shownKeys
    readonly property alias columnFilterChoices: columnPanel.columnChoices
    readonly property alias columnFilterShownKeys: columnPanel.shownKeys
    signal applyRequested

    function showAdvancedFilters() {
        selectedTabIndex = 1;
    }

    function showColumnFilters() {
        selectedTabIndex = 0;
    }

    function prepareSmokeValues(columnKey, values) {
        root.showAdvancedFilters();
        return advancedPanel.prepareSmokeValues(columnKey, values);
    }

    function smokeGridGeometry() {
        return advancedPanel.smokeGridGeometry();
    }

    color: Theme.surface
    border.color: Theme.border
    radius: Theme.radius
    clip: true

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: root.panelMargin
        spacing: Theme.gap

        RowLayout {
            id: filterHeader
            Layout.fillWidth: true
            spacing: Theme.gap

            // Up to 330 px; shrinks to its natural width before the header overflows the panel.
            // Owner 2026-12-09 ("voltou a ser botao em vez de aba"; rule of 2026-11-29, real tabs,
            // not buttons): the browser-style tabs of the search, as the same two sub-tabs of
            // Preferencias > Filtros avancados.
            BrowserTabBar {
                id: filterTabs
                Layout.fillWidth: true
                Layout.preferredWidth: root.filterTabsMaxWidth
                Layout.maximumWidth: root.filterTabsMaxWidth
                Layout.minimumWidth: implicitWidth
                Layout.preferredHeight: Theme.controlHeight
                titles: [root.columnTabText, root.advancedTabText]
                currentIndex: root.selectedTabIndex
                onCurrentIndexChanged: root.selectedTabIndex = currentIndex
            }

            // Owner 2026-12-04: no "Excluir SCA, SES, STE" box here any more; the exclusion stays
            // in the filters (a saved filter or preference with it shows the "Exc:" tag).
            Item {
                Layout.fillWidth: true
            }

            // An option, not a tab: right corner, centered on the tabs line, with the size and the
            // font of the state buttons (owner 2026-12-04). Falls back to an icon when the text
            // would leave less than Theme.controlHeight of free header space.
            ActionButton {
                id: cardSelectorButton
                objectName: "advancedCardSelectorButton"
                readonly property real textWidth: Math.ceil(cardSelectorText.implicitWidth + 2 * Theme.gap)
                // Room of the panel (not of the header, which a layout can push past it).
                readonly property real freeWithText: root.width - 2 * root.panelMargin - filterTabs.Layout.preferredWidth - textWidth - 2 * filterHeader.spacing
                readonly property bool iconOnly: freeWithText < Theme.controlHeight
                // Owner 2026-12-06: on both tabs; each one chooses its own fields.
                secondary: true
                // Owner 2026-12-09: "Campos", without the "..." ("nao precisa da merda dos ...").
                text: iconOnly ? String.fromCharCode(0x2630) : "Campos" // trigram for heaven (menu)
                padding: iconOnly ? 0 : Theme.gap
                font.pixelSize: Theme.fontSizeMicro
                implicitWidth: iconOnly ? Theme.statusShortcutHeight : textWidth
                Layout.preferredHeight: Theme.statusShortcutHeight
                Layout.alignment: Qt.AlignVCenter
                ToolTip.visible: hovered
                ToolTip.text: root.selectedTabIndex === 0 ? "Campos: escolher os filtros por coluna exibidos" : "Campos: escolher os filtros avançados exibidos"
                ToolTip.delay: 0
                Accessible.name: "Campos"
                onClicked: cardSelectorPopup.open()

                // P155: a hidden Text lays the label out as the button draws it (same font and
                // render type); TextMetrics can measure a pixel short of the drawn Text and elide.
                Text {
                    id: cardSelectorText
                    visible: false
                    textFormat: Text.PlainText
                    font: cardSelectorButton.font
                    text: "Campos"
                }
            }
        }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: root.selectedTabIndex

            ColumnFilterPanel {
                id: columnPanel
                filterViewModel: root.filterViewModel
                columnViewModel: root.filterViewModel.columns
                hiddenColumns: root.ui.columnFilterHiddenColumns
            }

            AdvancedFilterPanel {
                id: advancedPanel
                filterViewModel: root.filterViewModel
                advanced: root.advanced
                hiddenCards: root.ui.advancedFilterHiddenCards
                onApplyRequested: root.applyRequested()
            }
        }
    }

    AdvancedCardSelectorPopup {
        id: cardSelectorPopup
        ui: root.ui
        trigger: cardSelectorButton
        columnFilters: root.selectedTabIndex === 0
        cards: cardSelectorPopup.columnFilters ? columnPanel.columnChoices : advancedPanel.cardChoices
        shownKeys: cardSelectorPopup.columnFilters ? columnPanel.shownKeys : advancedPanel.shownKeys
    }

    onFocusColumnRequestChanged: {
        root.showColumnFilters();
    }
}
