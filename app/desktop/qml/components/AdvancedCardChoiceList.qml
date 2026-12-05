pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

// One check box per advanced filter card and "Mostrar todos". Shared by the "Campos..." popup
// of the filter panel and the Filtros tab of Preferencias; each change is applied and saved at
// once.
ColumnLayout {
    id: root
    required property var ui
    // [{key, label}] in grid order, and the keys of the cards the grid shows now.
    required property var cards
    required property var shownKeys
    // "Todos" as the first check box of the list, in place of the "Mostrar todos" button.
    property bool allAsCheckBox: false

    spacing: 8

    ScrollView {
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true

        Column {
            spacing: 2

            AppCheckBox {
                objectName: "advancedCardChoiceAll"
                visible: root.allAsCheckBox
                height: 22
                text: "Todos"
                // Checked and locked while every card is shown; checking it shows them all.
                checked: root.ui.advancedFilterHiddenCards.length === 0
                enabled: root.ui.advancedFilterHiddenCards.length > 0
                onToggled: {
                    root.ui.showAllAdvancedFilterCards();
                    checked = Qt.binding(() => root.ui.advancedFilterHiddenCards.length === 0);
                }
            }

            Repeater {
                model: root.cards

                AppCheckBox {
                    id: cardChoice
                    required property var modelData
                    // Marked hidden but still on screen: its filter is active.
                    readonly property bool keptByFilter: !checked && root.shownKeys.indexOf(modelData.key) >= 0
                    objectName: "advancedCardChoice-" + modelData.key
                    height: 22
                    text: modelData.label + (keptByFilter ? " (filtro ativo)" : "")
                    checked: root.ui.advancedFilterHiddenCards.indexOf(modelData.key) < 0
                    onToggled: {
                        root.ui.setAdvancedFilterCardShown(modelData.key, checked);
                        checked = Qt.binding(() => root.ui.advancedFilterHiddenCards.indexOf(cardChoice.modelData.key) < 0);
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
        objectName: "advancedCardShowAllButton"
        Layout.alignment: Qt.AlignRight
        visible: !root.allAsCheckBox
        text: "Mostrar todos"
        enabled: root.ui.advancedFilterHiddenCards.length > 0
        onClicked: root.ui.showAllAdvancedFilterCards()
    }
}
