// Qt Quick Test of the advanced filter cards on one line (owner 2026-12-03, AreasLab section 9):
// the controls share one line inside the card padding, the clear button shows only while the card
// has a value, and cards of one width line up their controls. Owner 2026-12-04: no label column;
// the field name sits inside the first box (short form when the whole one does not fit, the whole
// name and the applied value in the tooltip) and an applied filter changes the fill and the border
// of the box, not its text. The grid is built inside its own test function, so a failure to build
// it (its macro card holds a chart window) stays in that function; its Component is declared below
// (2026-12-04, semgrep rule against dynamic component paths).
import QtQuick
import QtQuick.Controls
import QtTest
import SsaConsultaRapida
import "../components" as Components

// The cards sit beside the TestCase, not inside it: a TestCase is invisible and its children get
// no mouse events.
Item {
    id: scene
    width: 420
    height: 360

    // Stand-in for the filter panel view model, as the reprogramming card reads it.
    QtObject {
        id: filterModel
        signal columnValueOptionsChangedFor(string key)
        signal columnValueOptionsReset
        function columnValueOptionsFor(key) {
            return [];
        }
        function columnValueOptionsLoadingFor(key) {
            return false;
        }
        function columnValueOptionsErrorFor(key) {
            return "";
        }
        function columnValueMaxLengthFor(key) {
            return 0;
        }
        function refreshColumnValueOptionsFor(key) {
        }
    }

    // Declared, not Qt.createComponent with a path (semgrep qml-no-dynamic-component-url); still
    // built only inside its own test function.
    Component {
        id: gridComponent

        Components.AdvancedTextFilterGrid {}
    }

    QtObject {
        id: derivationModel
        property string derivationMode: "root"
        property var derivationModeOptions: ["all", "root", "derived", "has", "closed"]
        property bool onlyReprogrammed: true
        property var reprogrammingValues: ["1"]
        property var reprogrammingModeOptions: ["eq", "lte", "gte"]
        property string reprogrammingMode: "eq"
    }

    QtObject {
        id: weekModel
        property string issueWeekStartFilter: "202601"
        property string issueWeekEndFilter: "202602"
        property string executionWeekStartFilter: "202603"
        property string executionWeekEndFilter: "202604"
        signal changed
        function isYearWeekValid(text) {
            return true;
        }
        function currentYearWeek() {
            return 202650;
        }
    }

    // Stand-in for the macro view model, as the macro card of the grid reads it.
    QtObject {
        id: macroModel
        property string selectedMacro: ""
        property var options: []
        property bool reportGraphOnly: false
        property var reportRows: []
        property bool reportLoading: false
        property string reportError: ""
        property string reportTitle: ""
        property string reportText: ""
        property var reportChart: ({})
        // As the view model: a report macro starts its report and clears the selection.
        onSelectedMacroChanged: {
            if (selectedMacro === "ssas_executadas_setor")
                selectedMacro = "";
        }
    }

    QtObject {
        id: advancedModel
        property var text: []
        property var macro: macroModel
        property var derivation: derivationModel
        property var week: weekModel
    }

    Component {
        id: panelComponent

        Components.AdvancedFilterPanel {}
    }

    Components.AdvancedTextFilterCard {
        id: textCard
        x: 10
        y: 10
        key: "situacao"
        label: "Situacao"
        operatorModes: [
            {
                "label": "=",
                "mode": "equals"
            }
        ]
        allValues: []
        visibleValues: []
        valuesLoading: false
        maxValueLength: 0
        textFilter: ""
        includeValues: []
        excludeValues: []
        operatorIndex: 0
        operatorLabel: "="
        cardWidth: 400
        cardHeight: Theme.filterRowHeight + 2 * textCard.padding
    }

    Components.AdvancedReprogrammingFilterCard {
        id: reprogrammingCard
        x: 10
        y: 60
        filterViewModel: filterModel
        derivation: derivationModel
        cardWidth: 400
        cardHeight: Theme.filterRowHeight + 2 * reprogrammingCard.padding
    }

    Components.AdvancedDerivationFilterCard {
        id: derivationCard
        x: 10
        y: 110
        derivation: derivationModel
        cardWidth: 400
        cardHeight: Theme.filterRowHeight + 2 * derivationCard.padding
    }

    Components.AdvancedWeekEmissionCard {
        id: emissionCard
        x: 10
        y: 160
        week: weekModel
        cardWidth: 400
        cardHeight: Theme.filterRowHeight + 2 * emissionCard.padding
    }

    Components.AdvancedWeekExecutionCard {
        id: executionCard
        x: 10
        y: 210
        week: weekModel
        cardWidth: 400
        cardHeight: Theme.filterRowHeight + 2 * executionCard.padding
    }

    // No short form here: the whole name stays and elides only as the last resort.
    Components.AdvancedTextFilterCard {
        id: shortCard
        x: 10
        y: 260
        key: "anomalia"
        label: "Anomalia"
        operatorModes: textCard.operatorModes
        allValues: []
        visibleValues: []
        valuesLoading: false
        maxValueLength: 0
        textFilter: ""
        includeValues: []
        excludeValues: []
        operatorIndex: 0
        operatorLabel: "="
        cardWidth: 400
        cardHeight: Theme.filterRowHeight + 2 * shortCard.padding
    }

    Components.AdvancedTextFilterCard {
        id: longCard
        x: 10
        y: 310
        key: "responsavel_programacao"
        label: "Responsavel programacao"
        // The short form of SsaColumnDisplayCatalog.cpp.
        labelShort: "Resp. Plan."
        operatorModes: textCard.operatorModes
        allValues: []
        visibleValues: []
        valuesLoading: false
        maxValueLength: 0
        textFilter: ""
        includeValues: []
        excludeValues: []
        operatorIndex: 0
        operatorLabel: "="
        cardWidth: 400
        cardHeight: Theme.filterRowHeight + 2 * longCard.padding
    }

    // P155: a name box sized at the edge of the old measure (TextMetrics), and that measure. Below
    // the scene, so it never covers a card another test clicks.
    Components.FilterNameBox {
        id: edgeBox
        x: 10
        y: scene.height + 10
        height: Theme.filterRowHeight
        fieldName: "Situacao"
        fieldShortName: "X"
        applied: false
        model: []
    }

    TextMetrics {
        id: oldNameMetrics
        font: edgeBox.font
        text: edgeBox.fieldName
    }

    Text {
        id: drawnNameMeasure
        visible: false
        textFormat: Text.PlainText
        font: edgeBox.font
        text: edgeBox.fieldName
    }

    TestCase {
        name: "AdvancedFilterLines"
        when: windowShown

        function init() {
            textCard.textFilter = "";
            textCard.valuesLoading = false;
            shortCard.cardWidth = 400;
            shortCard.label = "Anomalia";
            longCard.cardWidth = 400;
            derivationModel.derivationMode = "root";
            derivationModel.onlyReprogrammed = true;
            derivationModel.reprogrammingValues = ["1"];
            weekModel.issueWeekStartFilter = "202601";
            weekModel.issueWeekEndFilter = "202602";
            weekModel.executionWeekStartFilter = "202603";
            weekModel.executionWeekEndFilter = "202604";
        }

        function centerY(item, card) {
            return item.mapToItem(card, 0, item.height / 2).y;
        }

        // The two named parts share one line, and every part given lies inside the card padding of
        // a card one filter row high: nothing is left for a second line. 2026-12-04: the cards
        // with no label any more name two of their controls.
        function verifyOneLine(card, leftName, rightName, parts) {
            const left = findChild(card, leftName);
            const right = findChild(card, rightName);
            verify(left !== null, leftName);
            verify(right !== null, rightName);
            tryVerify(() => Math.abs(centerY(left, card) - centerY(right, card)) <= 1, 5000, leftName + " and " + rightName + " on one line");
            for (const part of [left, right].concat(parts)) {
                const top = part.mapToItem(card, 0, 0).y;
                verify(top >= card.padding - 0.5 && top + part.height <= card.height - card.padding + 0.5, card.label + ": a part at y " + top + " height " + part.height + " is out of the line");
            }
        }

        // The clear button is a small icon shown only while the card has a value.
        function verifyClearFollowsTheValue(card, clearName, clearValue, setValue) {
            const clear = findChild(card, clearName);
            verify(clear !== null, clearName);
            compare(clear.small, true);
            clearValue();
            tryVerify(() => !card.filterActive && !clear.visible, 5000, clearName + " hidden without a value");
            setValue();
            tryVerify(() => card.filterActive && clear.visible, 5000, clearName + " shown with a value");
            compare(clear.width, Theme.iconBoxSmall);
            return clear;
        }

        function test_text_card_is_one_line_with_the_applied_filter_in_the_value_box() {
            const value = findChild(textCard, "advancedValueSelector_situacao");
            const more = findChild(textCard, "advancedValuesButton_situacao");
            verify(value !== null && more !== null);
            compare(more.small, true);
            compare(more.width, Theme.iconBoxSmall);
            // 2026-12-04 (owner): no label column; the field name, not "Valor" nor the applied
            // value, is the text of the value box, and the applied value goes to its tooltip.
            compare(findChild(textCard, "advancedFilterLabel_situacao"), null);

            compare(value.displayText, "Situacao");
            const clear = verifyClearFollowsTheValue(textCard, "advancedClearButton_situacao", () => textCard.textFilter = "", () => textCard.textFilter = "=APV");
            compare(value.displayText, "Situacao");
            compare(value.ToolTip.text, "Situacao\n=APV");
            verifyOneLine(textCard, "advancedOperator_situacao", "advancedValueSelector_situacao", [more, clear]);
        }

        function test_reprogramming_card_is_one_line_and_clear_follows_the_values() {
            const clear = verifyClearFollowsTheValue(reprogrammingCard, "reprogrammingClearButton", () => {
                derivationModel.onlyReprogrammed = false;
                derivationModel.reprogrammingValues = [];
            }, () => derivationModel.reprogrammingValues = ["2"]);
            verifyOneLine(reprogrammingCard, "reprogrammingOperatorSelector", "reprogrammingValueSelector", [clear]);
        }

        function test_derivation_card_is_one_line_and_clear_follows_the_mode() {
            verifyClearFollowsTheValue(derivationCard, "derivationClearButton", () => derivationModel.derivationMode = "all", () => derivationModel.derivationMode = "has");
            verifyOneLine(derivationCard, "derivationModeSelector", "derivationClearButton", []);
        }

        function test_week_cards_are_one_line_and_clear_follows_their_range() {
            const emissionClear = verifyClearFollowsTheValue(emissionCard, "issueWeekClearButton", () => {
                weekModel.issueWeekStartFilter = "";
                weekModel.issueWeekEndFilter = "";
            }, () => weekModel.issueWeekStartFilter = "202610");
            verifyOneLine(emissionCard, "advancedFilterLabel_week_emission", "issueWeekStartField", [findChild(emissionCard, "issueWeekEndField"), emissionClear]);

            const executionClear = verifyClearFollowsTheValue(executionCard, "executionWeekClearButton", () => {
                weekModel.executionWeekStartFilter = "";
                weekModel.executionWeekEndFilter = "";
            }, () => weekModel.executionWeekStartFilter = "202610");
            verifyOneLine(executionCard, "advancedFilterLabel_week_execution", "executionWeekStartField", [findChild(executionCard, "executionWeekEndField"), executionClear]);
        }

        // 2026-12-04 (owner): the label column is gone, so cards of one width line up their
        // controls whatever the length of the names inside their boxes.
        function test_cards_given_one_label_width_line_up_their_controls() {
            const shortValue = findChild(shortCard, "advancedValueSelector_anomalia");
            const longValue = findChild(longCard, "advancedValueSelector_responsavel_programacao");
            const shortOperator = findChild(shortCard, "advancedOperator_anomalia");
            const longOperator = findChild(longCard, "advancedOperator_responsavel_programacao");
            verify(shortValue !== null && longValue !== null && shortOperator !== null && longOperator !== null);
            tryVerify(() => shortValue.displayText.length < longValue.displayText.length, 5000, "names of different lengths");
            tryVerify(() => shortValue.width > 0 && shortValue.width === longValue.width, 5000, "value boxes of one width");
            compare(shortOperator.mapToItem(scene, 0, 0).x, longOperator.mapToItem(scene, 0, 0).x);
            compare(shortValue.mapToItem(scene, 0, 0).x, longValue.mapToItem(scene, 0, 0).x);
        }

        // Owner 2026-12-04: no card keeps a label column; the field name is the text of the first
        // box, in the muted placeholder color while nothing is applied, and that box takes the
        // room the label had. The week cards keep the short name in front of their fields.
        function test_field_name_sits_inside_the_first_box_of_each_card() {
            for (const [card, key] of [[textCard, "situacao"], [reprogrammingCard, "reprogramming"], [derivationCard, "derivation"]])
                compare(findChild(card, "advancedFilterLabel_" + key), null, key);

            const textBox = findChild(textCard, "advancedValueSelector_situacao");
            const operator = findChild(textCard, "advancedOperator_situacao");
            const more = findChild(textCard, "advancedValuesButton_situacao");
            verify(textBox !== null && operator !== null && more !== null);
            compare(textBox.displayText, "Situacao");
            compare(textBox.Accessible.name, "Situacao");
            verify(Qt.colorEqual(textBox.contentItem.color, Theme.mutedText));
            tryVerify(() => Math.abs(textBox.width - (textCard.width - 2 * textCard.padding - operator.width - more.width - 2 * Theme.spacingSm)) <= 1, 5000, "the value box takes the room of the label");

            const reprogrammingBox = findChild(reprogrammingCard, "reprogrammingValueSelector");
            verify(reprogrammingBox !== null);
            compare(reprogrammingBox.displayText, "Reprogramações");
            compare(reprogrammingBox.Accessible.name, "Reprogramações");

            derivationModel.derivationMode = "all";
            const derivationBox = findChild(derivationCard, "derivationModeSelector");
            verify(derivationBox !== null);
            compare(derivationBox.displayText, "Derivação");
            verify(Qt.colorEqual(derivationBox.contentItem.color, Theme.mutedText));

            // A placeholder would vanish with the typed weeks, so the name stays in front.
            compare(findChild(emissionCard, "advancedFilterLabel_week_emission").text, "Emissão");
            compare(findChild(executionCard, "advancedFilterLabel_week_execution").text, "Execução");
        }

        // The whole name when it fits unelided, else the short form; a name with no short form
        // stays whole and elides only as the last resort.
        function test_long_name_shows_its_short_form_when_the_whole_one_does_not_fit() {
            const box = findChild(longCard, "advancedValueSelector_responsavel_programacao");
            verify(box !== null);
            tryVerify(() => box.displayText === "Responsavel programacao" && !box.contentItem.truncated, 5000, "whole name in a wide box");

            longCard.cardWidth = 200;
            tryVerify(() => box.displayText === "Resp. Plan.", 5000, "short form in a narrow box");
            // The rule of the smoke fit probe: the text with its paddings fits the box.
            tryVerify(() => !box.contentItem.truncated && box.contentItem.implicitWidth <= box.availableWidth + 0.5, 5000, "short form unelided");
            compare(box.ToolTip.text, "Responsavel programacao");

            const plain = findChild(shortCard, "advancedValueSelector_anomalia");
            verify(plain !== null);
            shortCard.cardWidth = 150;
            // Item 7 (owner answer 2026-12-08): the text has no padding of its own, so "Anomalia"
            // fits the narrowest box now; a longer name with no short form still elides only when
            // nothing else fits.
            shortCard.label = "Responsavel execucao";
            tryVerify(() => plain.contentItem.truncated, 5000, "a name with no short form elides when nothing else fits");
            compare(plain.displayText, "Responsavel execucao");
            shortCard.label = "Anomalia";
        }

        function test_tooltip_carries_the_whole_name_and_the_applied_value() {
            const textBox = findChild(textCard, "advancedValueSelector_situacao");
            verify(textBox !== null);
            compare(textBox.ToolTip.text, "Situacao");
            textCard.textFilter = "=APV;=APG";
            compare(textBox.ToolTip.text, "Situacao\n=APV;=APG");
            textCard.valuesLoading = true;
            compare(textBox.ToolTip.text, "Carregando valores");

            compare(findChild(reprogrammingCard, "reprogrammingValueSelector").ToolTip.text, "Reprogramações\nTodas com Reprog.");
            compare(findChild(derivationCard, "derivationModeSelector").ToolTip.text, "Derivação\nSó raiz");

            const emissionStart = findChild(emissionCard, "issueWeekStartField");
            compare(emissionStart.ToolTip.text, "Emissão (AnoSemana)\n202601..202602");
            compare(findChild(executionCard, "executionWeekEndField").ToolTip.text, "Execução (AnoSemana)\n202603..202604");
            weekModel.issueWeekStartFilter = "";
            weekModel.issueWeekEndFilter = "";
            compare(emissionStart.ToolTip.text, "Emissão (AnoSemana)");
        }

        // P193, owner decision 2026-12-17: only the highlight border marks an applied filter;
        // fill and text stay the same as a free box, and border.width becomes Theme.appliedBorderWidth.
        function verifyLook(box, applied, plainText) {
            const fill = Theme.panelRaised;
            const border = applied ? Theme.accentStrong : Theme.border;
            const borderWidth = applied ? Theme.appliedBorderWidth : Theme.borderWidth;
            const text = plainText;
            verify(Qt.colorEqual(box.background.color, fill), box.objectName + " fill " + box.background.color);
            verify(Qt.colorEqual(box.background.border.color, border), box.objectName + " border " + box.background.border.color);
            compare(box.background.border.width, borderWidth, box.objectName + " border width");
            verify(Qt.colorEqual(box.contentItem.color, text), box.objectName + " text " + box.contentItem.color);
        }

        function test_applied_filter_changes_the_fill_and_the_border_not_the_name() {
            const textBox = findChild(textCard, "advancedValueSelector_situacao");
            verifyLook(textBox, false, Theme.mutedText);
            textCard.textFilter = "=APV";
            verifyLook(textBox, true, Theme.mutedText);
            compare(textBox.displayText, "Situacao");

            const reprogrammingBox = findChild(reprogrammingCard, "reprogrammingValueSelector");
            verifyLook(reprogrammingBox, true, Theme.mutedText);
            derivationModel.onlyReprogrammed = false;
            derivationModel.reprogrammingValues = [];
            verifyLook(reprogrammingBox, false, Theme.mutedText);

            const derivationBox = findChild(derivationCard, "derivationModeSelector");
            verifyLook(derivationBox, true, Theme.mutedText);
            derivationModel.derivationMode = "all";
            verifyLook(derivationBox, false, Theme.mutedText);

            // P193, owner decision 2026-12-17: a week field takes only the highlight border while
            // its own bound is applied, keeping the free fill and text color.
            const start = findChild(emissionCard, "issueWeekStartField");
            const end = findChild(emissionCard, "issueWeekEndField");
            verify(Qt.colorEqual(start.background.color, Theme.panelRaised));
            verify(Qt.colorEqual(start.background.border.color, Theme.accentStrong));
            compare(start.background.border.width, Theme.appliedBorderWidth);
            verify(Qt.colorEqual(start.color, Theme.text));
            weekModel.issueWeekStartFilter = "";
            verify(Qt.colorEqual(start.background.color, Theme.panelRaised));
            verify(Qt.colorEqual(start.background.border.color, Theme.border));
            compare(start.background.border.width, Theme.borderWidth);
            verify(Qt.colorEqual(start.color, Theme.text));
            verify(Qt.colorEqual(end.background.color, Theme.panelRaised));
            verify(Qt.colorEqual(end.background.border.color, Theme.accentStrong));
            compare(end.background.border.width, Theme.appliedBorderWidth);
        }

        // P193, owner decision 2026-12-17: applied wins over focus (2 px accentStrong), focused
        // free keeps 1 px accent, and toggling applied never moves the text inside the box.
        function test_applied_border_wins_over_focus_and_text_does_not_move() {
            const textBox = findChild(textCard, "advancedValueSelector_situacao");
            const weekStart = findChild(emissionCard, "issueWeekStartField");
            verify(textBox !== null && weekStart !== null);
            try {
                const freeBoxRect = Qt.rect(textBox.contentItem.x, textBox.contentItem.y, textBox.contentItem.width, textBox.contentItem.height);
                textBox.forceActiveFocus();
                tryVerify(() => textBox.activeFocus, 5000, "text box focused");
                verify(Qt.colorEqual(textBox.background.color, Theme.panelRaised));
                verify(Qt.colorEqual(textBox.background.border.color, Theme.accent));
                compare(textBox.background.border.width, Theme.borderWidth);
                verify(Qt.colorEqual(textBox.contentItem.color, Theme.mutedText));

                textCard.textFilter = "=APV";
                verify(textBox.activeFocus);
                verify(Qt.colorEqual(textBox.background.color, Theme.panelRaised));
                verify(Qt.colorEqual(textBox.background.border.color, Theme.accentStrong));
                compare(textBox.background.border.width, Theme.appliedBorderWidth);
                verify(Qt.colorEqual(textBox.contentItem.color, Theme.mutedText));
                compare(textBox.contentItem.x, freeBoxRect.x);
                compare(textBox.contentItem.y, freeBoxRect.y);
                compare(textBox.contentItem.width, freeBoxRect.width);
                compare(textBox.contentItem.height, freeBoxRect.height);

                weekModel.issueWeekStartFilter = "";
                weekStart.forceActiveFocus();
                tryVerify(() => weekStart.activeFocus, 5000, "week start focused");
                const freeWeekPadding = [weekStart.leftPadding, weekStart.rightPadding, weekStart.topPadding, weekStart.bottomPadding];
                verify(Qt.colorEqual(weekStart.background.color, Theme.panelRaised));
                verify(Qt.colorEqual(weekStart.background.border.color, Theme.accent));
                compare(weekStart.background.border.width, Theme.borderWidth);
                verify(Qt.colorEqual(weekStart.color, Theme.text));

                weekModel.issueWeekStartFilter = "202601";
                verify(weekStart.activeFocus);
                verify(Qt.colorEqual(weekStart.background.color, Theme.panelRaised));
                verify(Qt.colorEqual(weekStart.background.border.color, Theme.accentStrong));
                compare(weekStart.background.border.width, Theme.appliedBorderWidth);
                verify(Qt.colorEqual(weekStart.color, Theme.text));
                compare([weekStart.leftPadding, weekStart.rightPadding, weekStart.topPadding, weekStart.bottomPadding], freeWeekPadding);
            } finally {
                textBox.focus = false;
                weekStart.focus = false;
                scene.forceActiveFocus();
            }
        }

        // The grid has no label column: a card holds the controls floor plus the widest name in
        // its short form, so every box shows its name unelided and no card runs into the next
        // one. The first problem found, or "" (read again until the layouts settle).
        function cardsWholeProblem(grid) {
            const outside = (card, item) => {
                for (const child of item.children) {
                    if (!child.visible || child.width <= 0)
                        continue;
                    const right = child.mapToItem(card, child.width, 0).x;
                    if (right > card.width - card.padding + 0.5)
                        return card.key + ": a part ends at " + right + " of " + card.width;
                    const inner = outside(card, child);
                    if (inner.length > 0)
                        return inner;
                }
                return "";
            };
            for (const card of grid.cardItems) {
                const problem = outside(card, card);
                if (problem.length > 0)
                    return problem;
            }
            for (const name of ["advancedValueSelector_responsavel_execucao", "macroSelector", "reprogrammingValueSelector", "derivationModeSelector"]) {
                const box = findChild(grid, name);
                if (box === null)
                    return name + " not found";
                if (box.contentItem.truncated || box.contentItem.implicitWidth > box.availableWidth + 0.5)
                    return name + " shows " + box.displayText + " elided";
            }
            return "";
        }

        function test_grid_columns_have_no_label_column_and_cards_never_overlap() {
            const component = gridComponent;
            // A JS array model gives the delegates their required properties by name.
            const rows = [
                {
                    "key": "responsavel_execucao",
                    "label": "Responsavel execucao",
                    "labelShort": "Resp. Exec.",
                    "textFilter": "",
                    "includeValues": [],
                    "excludeValues": [],
                    "operatorIndex": 0,
                    "operatorLabel": "="
                }
            ];
            rows.operatorModes = textCard.operatorModes;
            const grid = createTemporaryObject(component, scene, {
                "width": 900,
                "filterViewModel": filterModel,
                "textFilters": rows,
                "advanced": advancedModel,
                "hiddenCards": []
            });
            verify(grid !== null);
            compare(grid.labelWidth, undefined);
            tryVerify(() => grid.cardItems.length === 6 && grid.cardItems[1].x > 0, 5000, "cards laid out");
            compare(findChild(grid, "advancedValueSelector_responsavel_execucao").fieldShortName, "Resp. Exec.");
            // The room for the names comes from the names: the widest one in its short form.
            compare(grid.nameWidth, Math.ceil(Math.max(...grid.cardItems.map(card => card.nameImplicitWidth))));
            const wideColumns = grid.columns;
            verify(wideColumns > 1);
            tryVerify(() => cardsWholeProblem(grid) === "", 5000, "every card at 900 holds its controls and shows its name whole");

            grid.width = 500;
            tryVerify(() => grid.columns < wideColumns, 5000, "fewer columns in a narrow grid");
            tryVerify(() => grid.cardItems.every(card => Math.abs(card.width - grid.cardWidth) < 0.5), 5000, "cards resized");
            tryVerify(() => cardsWholeProblem(grid) === "", 5000, "every card at 500 holds its controls and shows its name whole");

            grid.width = 2000;
            tryCompare(grid, "columns", Theme.filterCardMaxColumns);
        }

        // 2026-12-16 (CI run 49816220338): with the "..." column reserved, a week card with a range
        // applied ran 1 to 13 px past its edge at the narrowest width of each column count (at 500 px
        // under the runners' fonts). At that width every card holds its controls; init() applies
        // both ranges, so both clear buttons show. The problem found is printed, not only "false".
        function test_week_cards_with_a_range_fit_at_the_narrowest_width_of_each_column_count() {
            // The text card that cardsWholeProblem reads, as the test above builds it.
            const oneTextCard = ["responsavel_execucao"].map(key => ({
                        "key": key,
                        "label": "Responsavel execucao",
                        "labelShort": "Resp. Exec.",
                        "textFilter": "",
                        "includeValues": [],
                        "excludeValues": [],
                        "operatorIndex": 0,
                        "operatorLabel": "="
                    }));
            oneTextCard.operatorModes = textCard.operatorModes;
            const grid = createTemporaryObject(gridComponent, scene, {
                "width": 800,
                "filterViewModel": filterModel,
                "textFilters": oneTextCard,
                "advanced": advancedModel,
                "hiddenCards": []
            });
            verify(grid !== null);
            tryVerify(() => grid.cardItems.length === 6 && grid.cardWidth > 0, 5000, "cards laid out");
            verify(findChild(grid, "issueWeekClearButton").visible && findChild(grid, "executionWeekClearButton").visible);
            for (let columns = 1; columns <= Theme.filterCardMaxColumns; ++columns) {
                grid.width = columns * (grid.cardFloor + Theme.cardPadding) - Theme.cardPadding;
                tryCompare(grid, "columns", columns);
                tryVerify(() => grid.cardItems.every(card => Math.abs(card.width - grid.cardWidth) < 0.5), 5000, "cards resized");
                let problem = cardsWholeProblem(grid);
                for (let tries = 0; problem !== "" && tries < 40; ++tries) {
                    wait(50);
                    problem = cardsWholeProblem(grid);
                }
                compare(problem, "", columns + " columns at " + grid.width + " px");
            }
        }

        // 2026-12-16 (OpenCode review): the week cards set the floor of every card only while they are
        // on screen; hidden and without a range, the floor is the one of the text cards again.
        function test_hidden_week_cards_leave_the_card_floor() {
            const grid = createTemporaryObject(gridComponent, scene, {
                "width": 800,
                "filterViewModel": filterModel,
                "textFilters": [],
                "advanced": advancedModel,
                "hiddenCards": ["week_emission", "week_execution"]
            });
            verify(grid !== null);
            tryVerify(() => grid.cardItems.length === 5 && grid.cardWidth > 0, 5000, "cards laid out");
            // The text floor of the cards on screen at the time it is read: a week name can be the
            // widest one with some fonts (macOS CI 2026-12-16: 216 with the weeks shown, 214 without).
            const textFloor = () => Math.ceil(grid.nameWidth + Theme.filterCardMinWidth - Theme.iconBoxSmall);
            const weekFloor = Math.ceil(Math.max(...grid.cardItems.map(card => card.minimumCardWidth ?? 0)));
            verify(weekFloor > textFloor(), "week floor " + weekFloor + ", text floor " + textFloor());
            compare(grid.cardFloor, weekFloor, "ranges applied: the week cards show and set the floor");
            weekModel.issueWeekStartFilter = "";
            weekModel.issueWeekEndFilter = "";
            weekModel.executionWeekStartFilter = "";
            weekModel.executionWeekEndFilter = "";
            tryVerify(() => grid.shownKeys.indexOf("week_emission") < 0 && grid.shownKeys.indexOf("week_execution") < 0, 5000, "weeks hidden");
            tryVerify(() => grid.cardFloor === textFloor(), 5000, "floor " + grid.cardFloor + ", text floor " + textFloor());
            // Codex review 2026-12-16: the name room of a hidden card does not count either. Here the
            // derivation card, the widest name of this harness on Windows, goes hidden once its filter
            // is off.
            grid.hiddenCards = ["week_emission", "week_execution", "derivation"];
            derivationModel.derivationMode = "all";
            tryVerify(() => grid.shownKeys.indexOf("derivation") < 0, 5000, "derivation hidden");
            compare(grid.nameWidth, Math.ceil(Math.max(...grid.cardItems.filter(card => card.shown).map(card => card.nameImplicitWidth))));
        }

        // P155 (2026-12-07): the whole name is shown only when it fits as drawn. TextMetrics can
        // measure a pixel or more short of the drawn Text, so a box sized at that measure showed
        // the whole name cut ("Exportar CSV" at 12 px Segoe UI: drawn 68 px, TextMetrics 67 px).
        function test_whole_name_is_never_cut_at_the_edge_of_the_measure() {
            for (const name of ["Exportar CSV", "Responsavel execucao", "Responsavel programacao", "Situacao parcial", "Setor executor", "Localizacao", "Status prazo", "Situacao espera"]) {
                edgeBox.fieldName = name;
                // Item 7: the paddings count once (the text had its own copy of them).
                const pad = edgeBox.leftPadding + edgeBox.rightPadding;
                // At the old TextMetrics width, the whole name must never appear cut.
                edgeBox.width = Math.ceil(oldNameMetrics.advanceWidth) + pad;
                tryVerify(() => edgeBox.displayText === "X" || (edgeBox.displayText === name && !edgeBox.contentItem.truncated), 5000, name + ": shown " + edgeBox.displayText + ", cut " + edgeBox.contentItem.truncated);
                // At the drawn Text width, the whole name must be shown and never cut.
                edgeBox.width = Math.ceil(drawnNameMeasure.implicitWidth) + pad;
                tryVerify(() => edgeBox.displayText === name && !edgeBox.contentItem.truncated, 5000, name + ": expected whole unelided, got " + edgeBox.displayText + ", cut " + edgeBox.contentItem.truncated);
            }
        }

        // Owner 2026-12-14: the advanced filter cards have no inner padding so their row and card
        // spacing match the per-column filters tab.
        function test_the_cards_have_no_inner_padding() {
            for (const card of [textCard, reprogrammingCard, derivationCard, emissionCard, executionCard])
                compare(card.padding, 0, card.key);
        }

        // Owner 2026-12-15 (questionnaire item 5): in Avancados the vertical scroll bar is visible
        // when rows extend past the bottom edge and hidden when all rows fit.
        function test_advanced_filter_panel_shows_scroll_bar_only_when_rows_overflow() {
            const rows = [["setor_emissor", "Setor emissor", "Setor Emis."], ["setor_executor", "Setor executor", "Setor Exec."], ["situacao", "Situacao", "Situacao"], ["solicitante", "Solicitante", "Solicitante"], ["responsavel_programacao", "Responsavel programacao", "Resp. Plan."], ["responsavel_execucao", "Responsavel execucao", "Resp. Exec."]].map(([key, label, labelShort]) => ({
                        "key": key,
                        "label": label,
                        "labelShort": labelShort,
                        "textFilter": "",
                        "includeValues": [],
                        "excludeValues": [],
                        "operatorIndex": 0,
                        "operatorLabel": "="
                    }));
            rows.operatorModes = textCard.operatorModes;
            advancedModel.text = rows;
            const panel = createTemporaryObject(panelComponent, scene, {
                "width": 520,
                "height": 120,
                "filterViewModel": filterModel,
                "advanced": advancedModel,
                "hiddenCards": []
            });
            verify(panel !== null);
            const scroll = findChild(panel, "advancedFilterScroll");
            verify(scroll !== null);
            const bar = scroll.ScrollBar.vertical;
            verify(bar !== null);

            tryVerify(() => scroll.contentHeight > scroll.availableHeight, 5000, "rows overflow the viewport");
            tryCompare(bar, "policy", ScrollBar.AlwaysOn);
            tryVerify(() => bar.visible, 5000, "vertical scroll bar visible on overflow");
            verify(scroll.rightPadding >= bar.implicitWidth);

            panel.height = Math.ceil(scroll.contentHeight) + 2 * Theme.filterPanelMargin + 40;
            tryVerify(() => scroll.contentHeight <= scroll.availableHeight, 5000, "rows fit the viewport");
            tryCompare(bar, "policy", ScrollBar.AlwaysOff);
            tryVerify(() => !bar.visible, 5000, "vertical scroll bar hidden when rows fit");
            compare(scroll.rightPadding, 0);
            advancedModel.text = [];
        }

        // Owner 2026-12-16: cards without the "..." button reserve its column so their control
        // ends at the same x as a text card's value box in the same grid column, while keeping
        // their left edge at the start of the card and the clear button in the last column.
        // A 1000 px grid of six text cards and the five fixed cards, in cardOrder when given.
        function sixTextCardGrid(cardOrder) {
            const rows = ["situacao", "status_prazo", "localizacao", "anomalia", "setor_emissor", "setor_executor"].map(key => ({
                        "key": key,
                        "label": key,
                        "labelShort": "Campo",
                        "textFilter": "",
                        "includeValues": [],
                        "excludeValues": [],
                        "operatorIndex": 0,
                        "operatorLabel": "="
                    }));
            rows.operatorModes = textCard.operatorModes;
            return createTemporaryObject(gridComponent, scene, {
                "width": 1000,
                "filterViewModel": filterModel,
                "textFilters": rows,
                "advanced": advancedModel,
                "hiddenCards": [],
                "cardOrder": cardOrder
            });
        }

        function test_cards_without_more_button_align_right_edge_with_text_card() {
            derivationModel.derivationMode = "all";
            weekModel.issueWeekStartFilter = "";
            weekModel.issueWeekEndFilter = "";
            weekModel.executionWeekStartFilter = "";
            weekModel.executionWeekEndFilter = "";
            const grid = sixTextCardGrid([]);
            verify(grid !== null);
            const rows = grid.textFilters;
            tryVerify(() => grid.cardItems.length === rows.length + 5 && grid.columns >= 2 && grid.cardItems.every(card => card.width > 0), 5000, "grid cards laid out");

            for (const [cardKey, boxName] of [["derivation", "derivationModeSelector"], ["macro", "macroSelector"], ["week_emission", "issueWeekEndField"], ["week_execution", "executionWeekEndField"]]) {
                const cardIndex = grid.cardItems.findIndex(card => card.key === cardKey);
                verify(cardIndex >= 0, cardKey + " card found");
                const card = grid.cardItems[cardIndex];
                const peerTextCard = grid.cardItems[cardIndex % grid.columns];
                verify(peerTextCard !== null && peerTextCard.key !== cardKey, "peer text card in same column");
                tryVerify(() => Math.abs(card.x - peerTextCard.x) <= 0.5 && card.y > peerTextCard.y, 5000, cardKey + " shares column with " + peerTextCard.key);

                const box = findChild(card, boxName);
                const peerTextBox = findChild(peerTextCard, "advancedValueSelector_" + peerTextCard.key);
                verify(box !== null && peerTextBox !== null, boxName + " and peer text box");
                tryVerify(() => Math.abs(box.mapToItem(grid, box.width, 0).x - peerTextBox.mapToItem(grid, peerTextBox.width, 0).x) <= 1, 5000, cardKey + " right edge matches " + peerTextCard.key);
            }

            const derivationGridCard = grid.cardItems.find(card => card.key === "derivation");
            const derivationGridBox = findChild(derivationGridCard, "derivationModeSelector");
            const derivationPeerCard = grid.cardItems[grid.cardItems.indexOf(derivationGridCard) % grid.columns];
            const derivationPeerOperator = findChild(derivationPeerCard, "advancedOperator_" + derivationPeerCard.key);
            verify(derivationGridBox !== null && derivationPeerOperator !== null);
            tryVerify(() => Math.abs(derivationGridBox.mapToItem(derivationGridCard, 0, 0).x - derivationGridCard.padding) <= 1, 5000, "derivation box starts at the left edge of its card");
            tryVerify(() => Math.abs(derivationGridBox.mapToItem(grid, 0, 0).x - derivationPeerOperator.mapToItem(grid, 0, 0).x) <= 1, 5000, "derivation box left edge aligns with text card operator");

            // Active state: both boxes end before "..." and "x", and "x" stays in the last column.
            textCard.textFilter = "=APV";
            derivationModel.derivationMode = "root";
            const activeTextBox = findChild(textCard, "advancedValueSelector_situacao");
            const activeDerivationBox = findChild(derivationCard, "derivationModeSelector");
            const activeTextClear = findChild(textCard, "advancedClearButton_situacao");
            const activeDerivationClear = findChild(derivationCard, "derivationClearButton");
            verify(activeTextBox !== null && activeDerivationBox !== null && activeTextClear !== null && activeDerivationClear !== null);
            tryVerify(() => activeTextClear.visible && activeDerivationClear.visible, 5000, "clear buttons visible when active");
            tryVerify(() => Math.abs(activeDerivationBox.mapToItem(scene, activeDerivationBox.width, 0).x - activeTextBox.mapToItem(scene, activeTextBox.width, 0).x) <= 1, 5000, "active derivation right edge matches active text card");
            tryVerify(() => Math.abs(activeDerivationClear.mapToItem(scene, 0, 0).x - activeTextClear.mapToItem(scene, 0, 0).x) <= 1, 5000, "active derivation clear button stays in the last column");
        }

        // P181 (3): cardOrder places "derivation" at (0, 0) and the macro row grows wherever
        // "macro" lands when the macro report is shown.
        function test_card_order_puts_derivation_first_and_macro_row_grows_wherever_it_lands() {
            const grid = sixTextCardGrid(["derivation", "macro"]);
            verify(grid !== null);
            const rows = grid.textFilters;
            try {
                tryVerify(() => grid.cardItems.length === rows.length + 5 && grid.columns >= 2, 5000, "cards laid out");
                compare(grid.cardItems[0].key, "derivation");
                compare(grid.shownKeys[0], "derivation");
                compare(grid.cardItems[1].key, "macro");
                const derivationInGrid = grid.cardItems[0];
                const macroInGrid = grid.cardItems[1];
                tryVerify(() => derivationInGrid.x === 0 && derivationInGrid.y === 0, 5000, "derivation at (0, 0)");

                macroModel.reportError = "falha";
                tryVerify(() => grid.macroReportShown && derivationInGrid.height === grid.macroCellHeight && macroInGrid.height === grid.macroCellHeight, 5000, "row 0 grows when macro is in row 0");
                const secondRowFirst = grid.cardItems[grid.columns];
                tryVerify(() => secondRowFirst.height === Theme.filterRowHeight && secondRowFirst.y === grid.macroCellHeight + Theme.gap, 5000, "row 1 sits below tall row 0");

                // Move macro to the start of row 1: row 0 shrinks back and row 1 grows instead.
                const rowZeroPrefix = ["derivation"].concat(["situacao", "status_prazo", "localizacao", "anomalia", "setor_emissor"].slice(0, grid.columns - 1));
                grid.cardOrder = rowZeroPrefix.concat(["macro"]);
                tryVerify(() => grid.shownKeys[grid.columns] === "macro", 5000, "macro moved to row 1");
                tryVerify(() => derivationInGrid.x === 0 && derivationInGrid.y === 0 && derivationInGrid.height === Theme.filterRowHeight, 5000, "row 0 compact again");
                tryVerify(() => macroInGrid.x === 0 && macroInGrid.y === Theme.filterRowHeight + Theme.gap && macroInGrid.height === grid.macroCellHeight, 5000, "row 1 tall with macro");
                const rowTwoFirst = grid.cardItems[2 * grid.columns];
                tryVerify(() => rowTwoFirst.y === Theme.filterRowHeight + Theme.gap + grid.macroCellHeight + Theme.gap, 5000, "row 2 sits below tall row 1");
            } finally {
                macroModel.reportError = "";
            }
        }

        // 2026-12-24: every macro that writes a filter searches at once, as the other cards do; before,
        // only "Baixar" did and "Precisa de acao" stayed selected over the old rows. A report macro
        // writes no filter, so it asks for no search.
        function test_a_macro_that_writes_a_filter_applies_at_once() {
            macroModel.options = ["ssas_executadas_setor", "ssas_para_baixar", "precisa_de_acao"].map(value => ({
                        "label": value,
                        "value": value
                    }));
            const grid = sixTextCardGrid([]);
            verify(grid !== null);
            const box = findChild(grid, "macroSelector");
            verify(box !== null);
            compare(box.count, 3);
            let searches = 0;
            grid.applyRequested.connect(() => ++searches);
            try {
                for (const [index, expected] of [[0, 0], [1, 1], [2, 1]]) {
                    macroModel.selectedMacro = "";
                    searches = 0;
                    box.currentIndex = index;
                    box.activated(index);
                    compare(searches, expected, macroModel.options[index].value);
                }
            } finally {
                macroModel.selectedMacro = "";
                macroModel.options = [];
            }
        }
    }
}
