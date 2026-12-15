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
    readonly property var hiddenKeys: columnFilters ? ui.columnFilterHiddenColumns : ui.advancedFilterHiddenCards
    readonly property string namePrefix: columnFilters ? "columnFilter" : "advancedCard"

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

    // Owner 2026-12-09: spacing from Theme tokens; keep the two columns of check boxes far apart.
    spacing: Theme.gap

    ScrollView {
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true

        Column {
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
                objectName: root.namePrefix + "ChoiceGrid"
                columns: root.columnCount
                flow: Grid.TopToBottom
                // Owner 2026-12-09: keep the two columns far apart (at least Theme.spacingLg * 3).
                // Owner 2026-12-14: shared list column gap token with ColumnFilterPanel.
                columnSpacing: Theme.listColumnGap
                rowSpacing: Theme.spacingSm

                Repeater {
                    model: root.cards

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
            }
        }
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
