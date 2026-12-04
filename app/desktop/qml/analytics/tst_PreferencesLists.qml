// Qt Quick Test of the two lists of the Preferences window (owner 2026-12-03, A24, A26, A29):
// the order of the details fields, standard or compact, with icon buttons on each row, and the
// advanced card choices with a "Todos" check box in place of the "Mostrar todos" button.
import QtQuick
import QtTest
import "../components" as Components

// The lists sit beside the TestCase, not inside it: a TestCase is invisible and its children get
// no mouse events.
Item {
    id: scene
    width: 900
    height: 640

    // Two fields in order and one without a place, as DetailsFieldOrderModel gives them.
    ListModel {
        id: standardOrder
        property int orderedCount: 2
        ListElement {
            fieldKey: "numero_ssa"
            fieldLabel: "No SSA"
            fieldOrdered: true
        }
        ListElement {
            fieldKey: "situacao"
            fieldLabel: "Situacao"
            fieldOrdered: true
        }
        ListElement {
            fieldKey: "anomalia"
            fieldLabel: "Anomalia"
            fieldOrdered: false
        }
    }

    ListModel {
        id: compactOrder
        property int orderedCount: 2
        ListElement {
            fieldKey: "descricao_ssa"
            fieldLabel: "Descricao"
            fieldOrdered: true
        }
        ListElement {
            fieldKey: "setor"
            fieldLabel: "Setor"
            fieldOrdered: true
        }
        ListElement {
            fieldKey: "numero_ssa"
            fieldLabel: "No SSA"
            fieldOrdered: false
        }
    }

    // Records each call by its name and arguments.
    QtObject {
        id: orderUi
        property var detailsFieldOrder: standardOrder
        property var detailsCompactFieldOrder: compactOrder
        property var calls: []
        function includeDetailsField(index) {
            calls = calls.concat(["includeDetailsField " + index]);
        }
        function moveDetailsField(from, to) {
            calls = calls.concat(["moveDetailsField " + from + " " + to]);
        }
        function resetDetailsFieldOrder() {
            calls = calls.concat(["resetDetailsFieldOrder"]);
        }
        function includeDetailsCompactField(index) {
            calls = calls.concat(["includeDetailsCompactField " + index]);
        }
        function moveDetailsCompactField(from, to) {
            calls = calls.concat(["moveDetailsCompactField " + from + " " + to]);
        }
        function resetDetailsCompactFieldOrder() {
            calls = calls.concat(["resetDetailsCompactFieldOrder"]);
        }
    }

    QtObject {
        id: cardsUi
        property var advancedFilterHiddenCards: []
        property int showAllCalls: 0
        function setAdvancedFilterCardShown(key, shown) {
            const others = advancedFilterHiddenCards.filter(hidden => hidden !== key);
            advancedFilterHiddenCards = shown ? others : others.concat([key]);
        }
        function showAllAdvancedFilterCards() {
            showAllCalls += 1;
            advancedFilterHiddenCards = [];
        }
    }

    Components.DetailsFieldOrderList {
        id: standardList
        width: 450
        height: 320
        ui: orderUi
    }

    Components.DetailsFieldOrderList {
        id: compactList
        x: 450
        width: 450
        height: 320
        ui: orderUi
        compact: true
    }

    Components.AdvancedCardChoiceList {
        id: buttonChoices
        y: 320
        width: 450
        height: 320
        ui: cardsUi
        cards: [
            {
                "key": "anomalia",
                "label": "Anomalia"
            },
            {
                "key": "setor",
                "label": "Setor"
            }
        ]
        shownKeys: []
    }

    Components.AdvancedCardChoiceList {
        id: boxChoices
        x: 450
        y: 320
        width: 450
        height: 320
        ui: cardsUi
        cards: buttonChoices.cards
        shownKeys: []
        allAsCheckBox: true
    }

    TestCase {
        name: "PreferencesLists"
        when: windowShown

        function row(list, index) {
            const view = findChild(list, "detailsFieldOrderList");
            tryVerify(() => view.itemAtIndex(index) !== null);
            return view.itemAtIndex(index);
        }

        function init() {
            orderUi.calls = [];
            cardsUi.advancedFilterHiddenCards = [];
            cardsUi.showAllCalls = 0;
        }

        function test_standard_list_calls_the_standard_names() {
            compare(findChild(standardList, "detailsFieldOrderList").model, standardOrder);
            mouseClick(findChild(row(standardList, 2), "detailsFieldIncludeButton"));
            mouseClick(findChild(row(standardList, 1), "detailsFieldUpButton"));
            mouseClick(findChild(row(standardList, 0), "detailsFieldDownButton"));
            mouseClick(findChild(standardList, "detailsFieldOrderResetButton"));
            compare(orderUi.calls, ["includeDetailsField 2", "moveDetailsField 1 0", "moveDetailsField 0 1", "resetDetailsFieldOrder"]);
        }

        function test_compact_list_shows_and_calls_the_compact_order() {
            const view = findChild(compactList, "detailsFieldOrderList");
            compare(view.model, compactOrder);
            compare(view.count, 3);
            compare(row(compactList, 0).fieldKey, "descricao_ssa");
            mouseClick(findChild(row(compactList, 2), "detailsFieldIncludeButton"));
            mouseClick(findChild(row(compactList, 1), "detailsFieldUpButton"));
            mouseClick(findChild(row(compactList, 0), "detailsFieldDownButton"));
            mouseClick(findChild(compactList, "detailsFieldOrderResetButton"));
            compare(orderUi.calls, ["includeDetailsCompactField 2", "moveDetailsCompactField 1 0", "moveDetailsCompactField 0 1", "resetDetailsCompactFieldOrder"]);
        }

        function test_row_buttons_are_small_icon_buttons_with_symbol_and_hint() {
            const expected = [["detailsFieldIncludeButton", "plus", "Incluir"], ["detailsFieldUpButton", "chevron-up", "Subir"], ["detailsFieldDownButton", "chevron-down", "Descer"]];
            for (const [name, symbol, hint] of expected) {
                const button = findChild(row(standardList, 0), name);
                verify(button !== null, name);
                compare(button.symbol, symbol);
                compare(button.hint, hint);
                compare(button.small, true);
                compare(button.text, "");
                verify(String(button.icon.source).endsWith("/icons/" + symbol + ".svg"), name);
            }
            // Same visibility and enabled rules as the old "+", "^" and "v".
            verify(findChild(row(standardList, 2), "detailsFieldIncludeButton").visible);
            verify(!findChild(row(standardList, 2), "detailsFieldUpButton").visible);
            verify(!findChild(row(standardList, 2), "detailsFieldDownButton").visible);
            verify(!findChild(row(standardList, 0), "detailsFieldIncludeButton").visible);
            verify(!findChild(row(standardList, 0), "detailsFieldUpButton").enabled);
            verify(findChild(row(standardList, 0), "detailsFieldDownButton").enabled);
            verify(findChild(row(standardList, 1), "detailsFieldUpButton").enabled);
            verify(!findChild(row(standardList, 1), "detailsFieldDownButton").enabled);
        }

        function test_without_all_as_check_box_the_mostrar_todos_button_stays() {
            cardsUi.advancedFilterHiddenCards = ["setor"];
            const showAll = findChild(buttonChoices, "advancedCardShowAllButton");
            verify(showAll.visible);
            const all = findChild(buttonChoices, "advancedCardChoiceAll");
            verify(all === null || !all.visible);
            mouseClick(showAll);
            compare(cardsUi.showAllCalls, 1);
        }

        function test_todos_box_comes_first_and_shows_every_card() {
            cardsUi.advancedFilterHiddenCards = ["setor"];
            verify(!findChild(boxChoices, "advancedCardShowAllButton").visible);
            const all = findChild(boxChoices, "advancedCardChoiceAll");
            const anomalia = findChild(boxChoices, "advancedCardChoice-anomalia");
            const setor = findChild(boxChoices, "advancedCardChoice-setor");
            verify(all.visible);
            compare(all.text, "Todos");
            compare(all.y, 0);
            verify(anomalia.y > all.y);
            verify(!all.checked);
            verify(all.enabled);
            verify(!setor.checked);
            mouseClick(all);
            compare(cardsUi.showAllCalls, 1);
            verify(all.checked);
            verify(!all.enabled);
            verify(anomalia.checked);
            verify(setor.checked);
        }

        function test_todos_is_checked_and_disabled_while_every_card_is_shown() {
            const all = findChild(boxChoices, "advancedCardChoiceAll");
            verify(all.checked);
            verify(!all.enabled);
            mouseClick(all);
            compare(cardsUi.showAllCalls, 0);
            // Hiding one card frees the box.
            mouseClick(findChild(boxChoices, "advancedCardChoice-anomalia"));
            compare(cardsUi.advancedFilterHiddenCards, ["anomalia"]);
            verify(!all.checked);
            verify(all.enabled);
        }
    }
}
