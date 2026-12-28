// Filtros avancados tab of Preferencias: which cards the advanced filter panel shows and which
// lines the per-column filters show, one sub-tab each, in the order of the filter panel (owner
// 2026-12-08, item 16). A draft like the other tabs: "Aplicar" saves it.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import SsaConsultaRapida

Rectangle {
    id: root
    required property var viewModel
    // Cards of the advanced filter panel ([{key, label}]) and the keys it shows now.
    required property var cards
    required property var shownKeys
    // Lines of the per-column filters ([{key, label}]) and the keys the panel shows now.
    required property var columnChoices
    required property var columnShownKeys

    color: Theme.surface
    border.color: Theme.border
    radius: Theme.radius

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.cardPadding
        spacing: Theme.gap

        // Assumed reading of owner rule 2026-12-08 (questionnaire item 10, standard tabs, asked for
        // the Analyses window); applying it to Preferences is a design choice, not asked to the
        // owner: the tabs of the details panel.
        BrowserTabBar {
            id: filterKind
            objectName: "preferencesFilterKind"
            Layout.fillWidth: true
            // Owner 2026-12-09: keep the sub-tab bar the exact same height as the main tab bar.
            Layout.preferredHeight: Theme.tabHeight
            Layout.minimumHeight: Theme.tabHeight
            Layout.maximumHeight: Theme.tabHeight
            // "Avancados" is the one on screen at the opening, as in the filter panel.
            currentIndex: 1
            titles: ["Por coluna", "Avançados"]
        }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: filterKind.currentIndex

            AdvancedCardChoiceList {
                objectName: "preferencesColumnFilterChoices"
                allAsCheckBox: true
                orderable: true
                // Owner 2026-12-09: "em filtros por coluna em settings somente ali pode ser 3
                // colunas"; "Avancados" below keeps its two.
                // Owner 2026-12-16 (P181 (3)): changed to 2 columns ("adotar o layout de duas
                // colunas") so each row fits the Tabela handle and order arrows.
                columnCount: 2
                columnFilters: true
                ui: root.viewModel.ui
                cards: root.columnChoices
                shownKeys: root.columnShownKeys
            }

            AdvancedCardChoiceList {
                objectName: "preferencesAdvancedCardChoices"
                // Owner 2026-12-03 (A29): a "Todos" box at the top marks every card, no button below.
                allAsCheckBox: true
                orderable: true
                columnCount: 2
                ui: root.viewModel.ui
                cards: root.cards
                shownKeys: root.shownKeys
            }
        }
    }
}
