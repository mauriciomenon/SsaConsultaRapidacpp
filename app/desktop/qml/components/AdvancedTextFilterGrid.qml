// Grid of the advanced filter cards (text columns, macro, reprogramming, weeks, derivation):
// reflows with the width and leaves out the cards the user chose to hide.
pragma ComponentBehavior: Bound

import QtQuick
import SsaConsultaRapida

// Only the row containing an inline macro report grows; other rows stay compact.
Item {
    id: root
    required property var filterViewModel
    required property var textFilters
    required property var advanced
    // Card keys the user chose not to show (UiSettingsViewModel.advancedFilterHiddenCards).
    required property var hiddenCards
    // The cards in display order. Collected as the Repeaters create them: the order of
    // gridFlow.children changes without a signal while they are being stacked.
    property var cardItems: []
    // Every card, as the card selector lists them: [{key, label}].
    readonly property var cardChoices: root.cardItems.map(card => ({
                key: card.key,
                label: card.label
            }))
    // Keys of the cards on screen, in display order.
    readonly property var shownKeys: root.cardItems.filter(card => card.shown).map(card => card.key)
    signal applyRequested

    // The Grid measures only the cards it positions; childrenRect also counts hidden ones.
    implicitHeight: gridFlow.implicitHeight
    height: implicitHeight
    // Owner mockup (AreasLab section 9): one line per card. Owner 2026-12-04: no label column, each
    // box shows its field name inside it; the widest name in its short form, the room every box
    // keeps for it.
    // Only cards on screen count, as in cardFloor below (Codex review 2026-12-16).
    readonly property real nameWidth: Math.ceil(root.cardItems.filter(card => card.shown).reduce((widest, card) => Math.max(widest, card.nameImplicitWidth), 0))
    // The narrowest card: that name room plus the controls floor less the clear button, or more for
    // a card whose controls cannot shrink that far and say so in minimumCardWidth (the week cards).
    // Only cards on screen count: a hidden week card does not narrow the columns (OpenCode, 2026-12-16).
    readonly property real cardFloor: Math.ceil(root.cardItems.filter(card => card.shown).reduce((widest, card) => Math.max(widest, card.minimumCardWidth ?? 0), root.nameWidth + Theme.filterCardMinWidth - Theme.iconBoxSmall))
    function columnsForWidth(availableWidth) {
        return Math.max(1, Math.min(Theme.filterCardMaxColumns, Math.floor((availableWidth + Theme.cardPadding) / (root.cardFloor + Theme.cardPadding))));
    }

    function contentHeightForWidth(availableWidth) {
        const count = root.shownKeys.length;
        if (count === 0)
            return 0;
        const cols = root.columnsForWidth(availableWidth);
        const rows = Math.ceil(count / cols);
        let total = rows * Theme.filterRowHeight + (rows - 1) * Theme.gap;
        if (root.macroReportShown && root.shownKeys.indexOf("macro") >= 0)
            total += root.macroCellHeight - Theme.filterRowHeight;
        return total;
    }

    // A card holds at least cardFloor (the clear button of a text card shows only while the card has
    // a value and squeezes its value box); the cards fill the row with no trailing empty space.
    readonly property int columns: root.columnsForWidth(root.width)
    readonly property int cardWidth: Math.floor((root.width - (root.columns - 1) * Theme.cardPadding) / root.columns)
    // The macro row grows whenever its report section is shown: rows, or the loading and error
    // lines before any row. Every other row is one line high.
    readonly property int macroCellHeight: 132
    readonly property var macro: root.advanced.macro
    readonly property bool macroReportShown: !root.macro.reportGraphOnly && (root.macro.reportRows.length > 0 || root.macro.reportLoading || root.macro.reportError.length > 0)

    function collectCards() {
        const cards = [];
        for (const repeater of [textRepeater, macroRepeater, reprogrammingRepeater, weekEmissionRepeater, weekExecutionRepeater, derivationRepeater]) {
            for (let index = 0; index < repeater.count; ++index) {
                const card = repeater.itemAt(index);
                if (card !== null)
                    cards.push(card);
            }
        }
        root.cardItems = cards;
    }

    // A card with an active filter stays on screen: a hidden card must never filter unseen.
    function cardShown(key, filterActive) {
        return filterActive || root.hiddenCards.indexOf(key) < 0;
    }

    // Rows are counted among the cards on screen, so the macro row grows wherever it lands. A line
    // is the filter row inside the card's padding.
    function heightForCard(card) {
        const row = cardKey => Math.floor(root.shownKeys.indexOf(cardKey) / root.columns);
        return root.macroReportShown && row(card.key) === row("macro") ? root.macroCellHeight : Theme.filterRowHeight + 2 * card.padding;
    }

    function prepareSmokeValues(columnKey, values) {
        for (let index = 0; index < gridFlow.children.length; ++index) {
            const child = gridFlow.children[index];
            if (child.key === columnKey)
                return child.prepareSmokeValues(values);
        }
        return null;
    }

    function smokeGeometry() {
        return {
            height: root.height,
            contentHeight: gridFlow.childrenRect.height
        };
    }

    Grid {
        id: gridFlow
        anchors.fill: parent
        columns: root.columns
        columnSpacing: Theme.cardPadding
        rowSpacing: Theme.gap

        // Text filter cards (14 cells: Setor emissor, ..., Situacao parcial).
        Repeater {
            id: textRepeater
            model: root.textFilters
            onItemAdded: root.collectCards()

            AdvancedTextFilterCard {
                id: textDelegate
                required property int index
                // The short form of the name comes from the model role of the same name.
                required labelShort
                property var loadedValueOptions: []
                property bool valueOptionsLoading: false
                property int loadedMaxValueLength: 0
                property string valueOptionsError: ""
                readonly property bool shown: root.cardShown(textDelegate.key, textDelegate.filterActive)

                function reloadOptionState() {
                    loadedValueOptions = root.filterViewModel.columnValueOptionsFor(textDelegate.key);
                    valueOptionsLoading = root.filterViewModel.columnValueOptionsLoadingFor(textDelegate.key);
                    loadedMaxValueLength = root.filterViewModel.columnValueMaxLengthFor(textDelegate.key);
                    valueOptionsError = root.filterViewModel.columnValueOptionsErrorFor(textDelegate.key);
                }

                // A reset empties the open list; ask again so it does not stay empty until reopened.
                function refreshOpenValueList() {
                    if (textDelegate.valueListOpen)
                        root.filterViewModel.refreshColumnValueOptionsFor(textDelegate.key);
                }

                visible: shown
                cardWidth: root.cardWidth
                cardHeight: root.heightForCard(textDelegate)
                contentHeight: Theme.filterRowHeight
                operatorModes: root.textFilters.operatorModes
                allValues: loadedValueOptions
                visibleValues: loadedValueOptions
                valuesLoading: valueOptionsLoading
                maxValueLength: loadedMaxValueLength
                valuesError: valueOptionsError

                Component.onCompleted: reloadOptionState()

                Connections {
                    target: root.filterViewModel
                    function onColumnValueOptionsChangedFor(key) {
                        if (key === textDelegate.key)
                            textDelegate.reloadOptionState();
                    }
                    function onColumnValueOptionsReset() {
                        textDelegate.reloadOptionState();
                        Qt.callLater(textDelegate.refreshOpenValueList);
                    }
                }

                onOptionsRequested: {
                    if (loadedValueOptions.length === 0 && !valueOptionsLoading)
                        root.filterViewModel.refreshColumnValueOptionsFor(textDelegate.key);
                }
                onOperatorModeRequested: function (mode) {
                    root.textFilters.setOperatorMode(textDelegate.key, mode);
                }
                onSelectedValueRequested: function (value) {
                    root.textFilters.updateFilterWithSelectedValue(textDelegate.key, value);
                }
                onMixedValuesReplacementRequested: function (includeValues, excludeValues) {
                    root.textFilters.replaceWithOperatorValueLists(textDelegate.key, includeValues, excludeValues);
                }
                onTextFilterClearRequested: root.textFilters.clearTextFilterAndApply(textDelegate.key)
            }
        }

        // Macro card (single cell, after Situacao parcial).
        Repeater {
            id: macroRepeater
            model: 1
            onItemAdded: root.collectCards()

            AdvancedMacroFilterCard {
                id: macroCard
                required property int index
                readonly property bool shown: root.cardShown(macroCard.key, macroCard.filterActive)
                visible: shown
                cardWidth: root.cardWidth
                cardHeight: root.heightForCard(macroCard)
                macro: root.advanced.macro
                onApplyRequested: root.applyRequested()
            }
        }

        // Reprogramming card (single cell, after Macro).
        Repeater {
            id: reprogrammingRepeater
            model: 1
            onItemAdded: root.collectCards()

            AdvancedReprogrammingFilterCard {
                id: reprogrammingCard
                required property int index
                readonly property bool shown: root.cardShown(reprogrammingCard.key, reprogrammingCard.filterActive)
                visible: shown
                cardWidth: root.cardWidth
                cardHeight: root.heightForCard(reprogrammingCard)
                contentHeight: Theme.filterRowHeight
                filterViewModel: root.filterViewModel
                derivation: root.advanced.derivation
                onApplyRequested: root.applyRequested()
            }
        }

        // Emission week card (single cell). YYYYWW range on semana_cadastro.
        Repeater {
            id: weekEmissionRepeater
            model: 1
            onItemAdded: root.collectCards()

            AdvancedWeekEmissionCard {
                id: weekEmissionCard
                required property int index
                readonly property bool shown: root.cardShown(weekEmissionCard.key, weekEmissionCard.filterActive)
                visible: shown
                cardWidth: root.cardWidth
                cardHeight: root.heightForCard(weekEmissionCard)
                contentHeight: Theme.filterRowHeight
                week: root.advanced.week
                onApplyRequested: root.applyRequested()
            }
        }

        // Execution week card (single cell). YYYYWW range on semana_executada.
        Repeater {
            id: weekExecutionRepeater
            model: 1
            onItemAdded: root.collectCards()

            AdvancedWeekExecutionCard {
                id: weekExecutionCard
                required property int index
                readonly property bool shown: root.cardShown(weekExecutionCard.key, weekExecutionCard.filterActive)
                visible: shown
                cardWidth: root.cardWidth
                cardHeight: root.heightForCard(weekExecutionCard)
                contentHeight: Theme.filterRowHeight
                week: root.advanced.week
                onApplyRequested: root.applyRequested()
            }
        }

        // Derivation card (single cell, last). all / root / derived / has / closed.
        Repeater {
            id: derivationRepeater
            model: 1
            onItemAdded: root.collectCards()

            AdvancedDerivationFilterCard {
                id: derivationCard
                required property int index
                readonly property bool shown: root.cardShown(derivationCard.key, derivationCard.filterActive)
                visible: shown
                cardWidth: root.cardWidth
                cardHeight: root.heightForCard(derivationCard)
                contentHeight: Theme.filterRowHeight
                derivation: root.advanced.derivation
                onApplyRequested: root.applyRequested()
            }
        }
    }
}
