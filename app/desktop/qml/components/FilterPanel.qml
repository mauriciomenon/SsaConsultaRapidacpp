// Filter pane of the main window: per-column and advanced tabs, the status exclusion check box
// and the button that chooses which advanced cards are shown.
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
    readonly property string columnTabText: "Por coluna"
    readonly property string advancedTabText: "Avancados"
    // For the Filtros tab of Preferencias.
    readonly property alias advancedCardChoices: advancedPanel.cardChoices
    readonly property alias advancedShownKeys: advancedPanel.shownKeys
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
        anchors.margins: 8
        spacing: Theme.gap

        RowLayout {
            id: filterHeader
            Layout.fillWidth: true
            spacing: Theme.gap

            // Up to 330 px; shrinks to its natural width before the header overflows the panel.
            TabBar {
                id: filterTabs
                Layout.fillWidth: true
                Layout.preferredWidth: 330
                Layout.maximumWidth: 330
                Layout.minimumWidth: implicitWidth
                Layout.preferredHeight: Theme.controlHeight
                currentIndex: root.selectedTabIndex
                onCurrentIndexChanged: root.selectedTabIndex = currentIndex

                FilterTabButton {
                    id: columnTab
                    text: root.columnTabText
                }
                FilterTabButton {
                    id: advancedTab
                    text: root.advancedTabText
                }
            }

            Item {
                Layout.fillWidth: true
            }

            AppCheckBox {
                id: excludeCheck
                text: "Excluir " + root.filterViewModel.excludedStatusCodesText
                checked: root.filterViewModel.excludeScaSesSte
                onToggled: {
                    root.filterViewModel.excludeScaSesSte = checked;
                }
            }

            // An option, not a tab: right corner, as tall as the tabs. Falls back to an icon
            // when the text would leave less than Theme.controlHeight of free header space.
            ActionButton {
                id: cardSelectorButton
                objectName: "advancedCardSelectorButton"
                readonly property real textWidth: Math.max(100, Math.ceil(cardSelectorText.advanceWidth + leftPadding + rightPadding))
                // Room of the panel (not of the header, which a layout can push past it).
                readonly property real freeWithText: root.width - 16 - filterTabs.Layout.preferredWidth - excludeCheck.implicitWidth - textWidth - 3 * filterHeader.spacing
                readonly property bool iconOnly: freeWithText < Theme.controlHeight
                visible: root.selectedTabIndex === 1
                secondary: true
                text: iconOnly ? String.fromCharCode(0x2630) : "Campos..." // trigram for heaven (menu)
                implicitWidth: iconOnly ? filterTabs.height : textWidth
                Layout.preferredHeight: filterTabs.height
                ToolTip.visible: hovered
                ToolTip.text: "Campos: escolher os filtros avancados exibidos"
                ToolTip.delay: 0
                Accessible.name: "Campos..."
                onClicked: cardSelectorPopup.open()

                TextMetrics {
                    id: cardSelectorText
                    font: cardSelectorButton.font
                    text: "Campos..."
                }
            }
        }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: root.selectedTabIndex

            ColumnFilterPanel {
                filterViewModel: root.filterViewModel
                columnViewModel: root.filterViewModel.columns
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
        cards: advancedPanel.cardChoices
        shownKeys: advancedPanel.shownKeys
    }

    onFocusColumnRequestChanged: {
        root.showColumnFilters();
    }
}
