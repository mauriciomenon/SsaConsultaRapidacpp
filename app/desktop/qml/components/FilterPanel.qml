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
            Layout.fillWidth: true
            spacing: Theme.gap

            TabBar {
                id: filterTabs
                Layout.preferredWidth: 330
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

            ActionButton {
                id: cardSelectorButton
                objectName: "advancedCardSelectorButton"
                visible: root.selectedTabIndex === 1
                secondary: true
                text: "Campos..."
                ToolTip.visible: hovered
                ToolTip.text: "Escolher os filtros avancados exibidos"
                ToolTip.delay: 0
                onClicked: cardSelectorPopup.open()
            }

            Item {
                Layout.fillWidth: true
            }

            AppCheckBox {
                text: "Excluir " + root.filterViewModel.excludedStatusCodesText
                checked: root.filterViewModel.excludeScaSesSte
                onToggled: {
                    root.filterViewModel.excludeScaSesSte = checked;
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
