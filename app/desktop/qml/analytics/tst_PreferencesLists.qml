// Qt Quick Test of the two lists of the Preferences window (owner 2026-12-03, A24, A26, A29):
// the order of the details fields, standard or compact, with icon buttons on each row, and the
// advanced card choices with a "Todos" check box in place of the "Mostrar todos" button. Owner
// 2026-12-08 (questionnaire 15 and 21): a check box per field and "Todos" in the two field
// lists, and "Restaurar padrao" asks first.
import QtQuick
import QtTest
import SsaConsultaRapida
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
            fieldWholeLabel: "Número da SSA"
            fieldOrdered: true
        }
        ListElement {
            fieldKey: "situacao"
            fieldLabel: "Situacao"
            fieldWholeLabel: "Situação"
            fieldOrdered: true
        }
        ListElement {
            fieldKey: "anomalia"
            fieldLabel: "Anomalia"
            fieldWholeLabel: "Anomalia (código e descrição)"
            fieldOrdered: false
        }
    }

    ListModel {
        id: compactOrder
        property int orderedCount: 2
        ListElement {
            fieldKey: "descricao_ssa"
            fieldLabel: "Descricao"
            fieldWholeLabel: "Descrição da SSA"
            fieldOrdered: true
        }
        ListElement {
            fieldKey: "setor"
            fieldLabel: "Setor"
            fieldWholeLabel: "Setor executor"
            fieldOrdered: true
        }
        ListElement {
            fieldKey: "numero_ssa"
            fieldLabel: "No SSA"
            fieldWholeLabel: "Número da SSA"
            fieldOrdered: false
        }
    }

    ListModel {
        id: columnListModel
        property int minColumnWidth: 40
        property int maxColumnWidth: 1000
        function setFilterText(text) {
        }
        function setColumnVisibleByKey(key, visible) {
        }
        function setColumnWidth(key, width) {
        }
        function moveColumn(from, to) {
        }
        ListElement {
            columnKey: "numero_ssa"
            columnLabel: "No SSA"
            columnWholeLabel: "Número da SSA"
            columnVisible: true
            columnVisibilityChangeEnabled: false
            columnWidth: 110
            columnDefaultWidth: 132
        }
        ListElement {
            columnKey: "setor_executor"
            columnLabel: "Setor exec."
            columnWholeLabel: "Setor executor"
            columnVisible: true
            columnVisibilityChangeEnabled: true
            columnWidth: 120
            columnDefaultWidth: 132
        }
    }

    // P157 (13), rule 40: one column at its default width, one the user set.
    ListModel {
        id: defaultWidthListModel
        property int minColumnWidth: 40
        property int maxColumnWidth: 1000
        function setFilterText(text) {
        }
        function setColumnVisibleByKey(key, visible) {
        }
        function setColumnWidth(key, width) {
        }
        function moveColumn(from, to) {
        }
        ListElement {
            columnKey: "numero_ssa"
            columnLabel: "No SSA"
            columnWholeLabel: "Número da SSA"
            columnVisible: true
            columnVisibilityChangeEnabled: false
            columnWidth: 98
            columnDefaultWidth: 98
        }
        ListElement {
            columnKey: "setor_executor"
            columnLabel: "Setor exec."
            columnWholeLabel: "Setor executor"
            columnVisible: true
            columnVisibilityChangeEnabled: true
            columnWidth: 120
            columnDefaultWidth: 132
        }
    }

    Component {
        id: defaultWidthConfigComponent

        Components.ColumnConfigList {
            width: 560
            height: 240
            viewModel: defaultWidthListModel
        }
    }

    Component {
        id: columnConfigComponent

        Components.ColumnConfigList {
            width: 560
            height: 240
            viewModel: columnListModel
        }
    }

    // Records each call by its name and arguments.
    QtObject {
        id: orderUi
        property var detailsFieldOrder: standardOrder
        property var detailsCompactFieldOrder: compactOrder
        // The hidden fields of each list, kept as the view model keeps them.
        property var detailsHiddenFields: []
        property var detailsCompactHiddenFields: []
        property var calls: []
        function setDetailsFieldShown(key, shown) {
            calls = calls.concat(["setDetailsFieldShown " + key + " " + shown]);
            const others = detailsHiddenFields.filter(hidden => hidden !== key);
            detailsHiddenFields = shown ? others : others.concat([key]);
        }
        function showAllDetailsFields() {
            calls = calls.concat(["showAllDetailsFields"]);
            detailsHiddenFields = [];
        }
        function setDetailsCompactFieldShown(key, shown) {
            calls = calls.concat(["setDetailsCompactFieldShown " + key + " " + shown]);
            const others = detailsCompactHiddenFields.filter(hidden => hidden !== key);
            detailsCompactHiddenFields = shown ? others : others.concat([key]);
        }
        function showAllDetailsCompactFields() {
            calls = calls.concat(["showAllDetailsCompactFields"]);
            detailsCompactHiddenFields = [];
        }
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

        // The confirmation of "Restaurar padrao" of a list, once the click on the button opened it.
        function openResetConfirm(list) {
            const confirm = findChild(list, "detailsFieldOrderResetConfirm");
            verify(confirm !== null);
            tryVerify(() => confirm.opened);
            return confirm;
        }

        function acceptReset(list) {
            const confirm = openResetConfirm(list);
            findChild(confirm, "restoreListAccept").clicked();
            tryVerify(() => !confirm.visible);
        }

        function init() {
            orderUi.calls = [];
            orderUi.detailsHiddenFields = [];
            orderUi.detailsCompactHiddenFields = [];
            cardsUi.advancedFilterHiddenCards = [];
            cardsUi.showAllCalls = 0;
        }

        function test_standard_list_calls_the_standard_names() {
            compare(findChild(standardList, "detailsFieldOrderList").model, standardOrder);
            mouseClick(findChild(row(standardList, 2), "detailsFieldIncludeButton"));
            mouseClick(findChild(row(standardList, 1), "detailsFieldUpButton"));
            mouseClick(findChild(row(standardList, 0), "detailsFieldDownButton"));
            mouseClick(findChild(standardList, "detailsFieldOrderResetButton"));
            // Owner 2026-12-08 (questionnaire 21): the reset asks first; "Restaurar" does it.
            acceptReset(standardList);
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
            // Owner 2026-12-08 (questionnaire 21): the reset asks first; "Restaurar" does it.
            acceptReset(compactList);
            compare(orderUi.calls, ["includeDetailsCompactField 2", "moveDetailsCompactField 1 0", "moveDetailsCompactField 0 1", "resetDetailsCompactFieldOrder"]);
        }

        // Owner 2026-12-08 (questionnaire 21): "Restaurar padrao" asks "Restaurar o padrao desta
        // lista?" with Restaurar and Cancelar; Cancelar changes nothing.
        function test_reset_asks_first_and_cancel_keeps_the_list() {
            for (const [list, call] of [[standardList, "resetDetailsFieldOrder"], [compactList, "resetDetailsCompactFieldOrder"]]) {
                orderUi.calls = [];
                mouseClick(findChild(list, "detailsFieldOrderResetButton"));
                const confirm = openResetConfirm(list);
                compare(orderUi.calls, []);
                // The question is the first line of the confirmation.
                compare(confirm.contentItem.children[0].text, "Restaurar o padrão desta lista?");
                compare(findChild(confirm, "restoreListAccept").text, "Restaurar");
                compare(findChild(confirm, "restoreListCancel").text, "Cancelar");
                verify(confirm.x >= 0 && confirm.x + confirm.width <= scene.width, "x " + confirm.x);
                verify(confirm.y >= 0 && confirm.y + confirm.height <= scene.height, "y " + confirm.y);
                findChild(confirm, "restoreListCancel").clicked();
                tryVerify(() => !confirm.visible);
                compare(orderUi.calls, []);

                mouseClick(findChild(list, "detailsFieldOrderResetButton"));
                acceptReset(list);
                compare(orderUi.calls, [call]);
            }
        }

        // Owner 2026-12-08 (questionnaire 15): every row, the gray ones too, has a check box that
        // hides or shows its field in the list it belongs to; the row buttons stay.
        // Review R4 2026-12-09 (finding 9): orderUi.detailsHiddenFields and
        // detailsCompactHiddenFields are the stand-in's own state, compared only to set up the
        // next step; the program is checked by box.checked and orderUi.calls. The real rule (catalog
        // order, unknown keys) is in PresentationSmokeTest and JsonPreferencesStoreTests.
        function test_each_row_has_a_box_that_hides_or_shows_its_field() {
            for (let index = 0; index < 3; ++index) {
                const shown = findChild(row(standardList, index), "detailsFieldShownBox");
                verify(shown !== null && shown.visible, "row " + index);
                verify(shown.checked, "row " + index);
                compare(shown.text, "");
            }
            const box = findChild(row(standardList, 1), "detailsFieldShownBox");
            compare(box.Accessible.name, "Mostrar o campo Situacao");
            mouseClick(box);
            compare(orderUi.calls, ["setDetailsFieldShown situacao false"]);
            compare(orderUi.detailsHiddenFields, ["situacao"]);
            verify(!box.checked);
            verify(findChild(row(standardList, 0), "detailsFieldShownBox").checked);
            // The compact list keeps its own marks.
            compare(orderUi.detailsCompactHiddenFields, []);
            verify(findChild(row(compactList, 2), "detailsFieldShownBox").checked);
            // The hidden field keeps its place and its buttons.
            compare(row(standardList, 1).fieldKey, "situacao");
            verify(findChild(row(standardList, 1), "detailsFieldUpButton").visible);

            mouseClick(box);
            compare(orderUi.calls, ["setDetailsFieldShown situacao false", "setDetailsFieldShown situacao true"]);
            compare(orderUi.detailsHiddenFields, []);
            verify(box.checked);

            orderUi.calls = [];
            mouseClick(findChild(row(standardList, 2), "detailsFieldShownBox"));
            mouseClick(findChild(row(compactList, 0), "detailsFieldShownBox"));
            compare(orderUi.calls, ["setDetailsFieldShown anomalia false", "setDetailsCompactFieldShown descricao_ssa false"]);
            compare(orderUi.detailsHiddenFields, ["anomalia"]);
            compare(orderUi.detailsCompactHiddenFields, ["descricao_ssa"]);
            verify(findChild(row(standardList, 2), "detailsFieldIncludeButton").visible);
        }

        // Owner 2026-12-08 (questionnaire 15): a check box per field. Assumed reading: "Todos" sits
        // above each field list, checked and locked while every field is shown; checking it shows
        // them all.
        function test_todos_box_of_a_field_list_shows_every_field() {
            const all = findChild(standardList, "detailsFieldShowAll");
            const compactAll = findChild(compactList, "detailsFieldShowAll");
            const view = findChild(standardList, "detailsFieldOrderList");
            compare(all.text, "Todos");
            verify(all.mapToItem(standardList, 0, all.height).y <= view.mapToItem(standardList, 0, 0).y);
            verify(all.checked);
            verify(!all.enabled);
            mouseClick(all);
            compare(orderUi.calls, []);

            orderUi.detailsHiddenFields = ["situacao", "anomalia"];
            verify(!all.checked);
            verify(all.enabled);
            verify(compactAll.checked);
            verify(!compactAll.enabled);
            verify(!findChild(row(standardList, 1), "detailsFieldShownBox").checked);
            mouseClick(all);
            compare(orderUi.calls, ["showAllDetailsFields"]);
            compare(orderUi.detailsHiddenFields, []);
            verify(all.checked);
            verify(!all.enabled);
            verify(findChild(row(standardList, 1), "detailsFieldShownBox").checked);

            orderUi.detailsCompactHiddenFields = ["setor"];
            verify(compactAll.enabled);
            mouseClick(compactAll);
            compare(orderUi.calls, ["showAllDetailsFields", "showAllDetailsCompactFields"]);
            compare(orderUi.detailsCompactHiddenFields, []);
        }

        // Pixel check of 2026-12-09 (verifier D1): "Todos" began 5 to 6 px right of the field names.
        // Its box sits over the boxes of the rows and its text where the names of the rows begin.
        function test_todos_lines_up_with_the_boxes_and_names_of_the_rows() {
            const all = findChild(standardList, "detailsFieldShowAll");
            const rowBox = findChild(row(standardList, 0), "detailsFieldShownBox");
            const boxX = rowBox.mapToItem(standardList, rowBox.indicator.x, 0).x;
            compare(all.mapToItem(standardList, all.indicator.x, 0).x, boxX);
            const textX = all.mapToItem(standardList, all.contentItem.x + all.contentItem.leftPadding, 0).x;
            compare(textX, rowBox.mapToItem(standardList, rowBox.width + rowBox.parent.spacing, 0).x);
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
            // 2026-12-09: the boxes are in a grid of columns under "Todos"; one frame for both.
            verify(anomalia.mapToItem(boxChoices, 0, 0).y > all.mapToItem(boxChoices, 0, 0).y);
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

        function visibleTextsOf(item, found) {
            if (item.visible && typeof item.text === "string" && item.text.length > 0)
                found.push(item.text);
            for (const child of item.children)
                visibleTextsOf(child, found);
            return found;
        }

        // Owner 2026-12-16 (P179 (7)): both Preferences lists show the displayed name and the
        // whole human label; the internal database column key never appears on screen.
        function test_lists_show_whole_label_and_never_show_database_key() {
            compare(findChild(row(standardList, 0), "detailsFieldName").text, "No SSA");
            compare(findChild(row(standardList, 0), "detailsFieldWholeLabel").text, "Número da SSA");
            compare(findChild(row(compactList, 0), "detailsFieldName").text, "Descricao");
            compare(findChild(row(compactList, 0), "detailsFieldWholeLabel").text, "Descrição da SSA");

            const standardTexts = visibleTextsOf(standardList, []);
            for (const key of ["numero_ssa", "situacao", "anomalia"])
                verify(standardTexts.indexOf(key) < 0, "database key shown in standard list: " + key);
            const compactTexts = visibleTextsOf(compactList, []);
            for (const key of ["descricao_ssa", "setor", "numero_ssa"])
                verify(compactTexts.indexOf(key) < 0, "database key shown in compact list: " + key);

            const columns = createTemporaryObject(columnConfigComponent, scene);
            verify(columns !== null);
            const view = findChild(columns, "columnConfigRows");
            tryVerify(() => view !== null && view.itemAtIndex(1) !== null, 5000);
            compare(findChild(view.itemAtIndex(0), "columnDisplayLabel").text, "No SSA");
            compare(findChild(view.itemAtIndex(0), "columnWholeLabel").text, "Número da SSA");
            compare(findChild(view.itemAtIndex(1), "columnDisplayLabel").text, "Setor exec.");
            compare(findChild(view.itemAtIndex(1), "columnWholeLabel").text, "Setor executor");
            const columnTexts = visibleTextsOf(columns, []);
            for (const key of ["numero_ssa", "setor_executor"])
                verify(columnTexts.indexOf(key) < 0, "database key shown in column list: " + key);
        }

        // P157 (13), rule 40: the width box shows the width the table shows; a default width grows
        // with the font, a width the user set does not.
        // Owner rule 40: the names kept the size of the system under every letter option.
        function test_names_follow_the_letter_option() {
            const columns = createTemporaryObject(columnConfigComponent, scene);
            verify(columns !== null);
            const names = () => [findChild(columns, "columnDisplayLabel"), findChild(columns, "columnWholeLabel"), findChild(standardList, "detailsFieldName"), findChild(standardList, "detailsFieldWholeLabel")];
            tryVerify(() => names().every(name => name !== null));
            Theme.fontSize = "largest";
            const sizes = names().map(name => name.font.pixelSize);
            const body = Theme.fontSizeBody;
            Theme.fontSize = "normal";
            verify(body > Theme.fontSizeBody);
            compare(sizes, [body, body, body, body]);
        }

        function test_width_box_shows_the_width_the_table_shows() {
            const savedFontSize = Theme.fontSize;
            const columns = createTemporaryObject(defaultWidthConfigComponent, scene);
            verify(columns !== null);
            const view = findChild(columns, "columnConfigRows");
            tryVerify(() => view !== null && view.itemAtIndex(1) !== null, 5000);
            const defaultSpin = findChild(view.itemAtIndex(0), "columnWidthSpin");
            const userSpin = findChild(view.itemAtIndex(1), "columnWidthSpin");
            try {
                for (const size of ["normal", "larger"]) {
                    Theme.fontSize = size;
                    tryCompare(defaultSpin, "value", Math.round(98 * Math.max(1, Theme.fontScale)), 5000, size);
                    compare(userSpin.value, 120, size);
                }
                compare(Theme.columnDisplayWidth(98, 98), Math.round(98 * 1.3));
                compare(Theme.columnDisplayWidth(120, 132), 120);
                compare(Theme.columnDisplayWidth(120, undefined), 120);
            } finally {
                Theme.fontSize = savedFontSize;
            }
        }
    }
}
