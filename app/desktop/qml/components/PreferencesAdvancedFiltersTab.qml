// Filtros avancados tab of Preferencias: which cards the advanced filter panel shows; each change
// is applied and saved at once.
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

    color: Theme.surface
    border.color: Theme.border
    radius: Theme.radius

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.cardPadding
        spacing: Theme.gap

        AdvancedCardChoiceList {
            objectName: "preferencesAdvancedCardChoices"
            Layout.fillWidth: true
            Layout.fillHeight: true
            // Owner 2026-12-03 (A29): a "Todos" box at the top marks every card, no button below.
            allAsCheckBox: true
            ui: root.viewModel.ui
            cards: root.cards
            shownKeys: root.shownKeys
        }

        PreferencesSectionDefaults {
            Layout.fillWidth: true
            preferenceFlow: root.viewModel.preferenceFlow
            section: "advanced_filters"
        }
    }
}
