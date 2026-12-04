// Qt Quick Test of the advanced filter cards on one line (owner 2026-12-03, AreasLab section 9):
// the label and the controls share one line inside the card padding, the applied filter shows in
// the value box, the clear button shows only while the card has a value, and cards given one label
// width line up their controls. The grid and the panel are not built here: the macro card they
// hold needs AnalyticsChartCard, which this runner does not register.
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
    // Wider than "Responsavel programacao", as the grid hands one width to every card.
    readonly property real sharedLabelWidth: 170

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

    Components.AdvancedTextFilterCard {
        id: shortCard
        x: 10
        y: 260
        key: "anomalia"
        label: "Anomalia"
        labelWidth: scene.sharedLabelWidth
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
        labelWidth: scene.sharedLabelWidth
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

    TestCase {
        name: "AdvancedFilterLines"
        when: windowShown

        function init() {
            textCard.textFilter = "";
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

        // The label and the first control share one line, and every part given lies inside the
        // card padding of a card one filter row high: nothing is left for a second line.
        function verifyOneLine(card, labelName, firstControlName, parts) {
            const label = findChild(card, labelName);
            const first = findChild(card, firstControlName);
            verify(label !== null, labelName);
            verify(first !== null, firstControlName);
            tryVerify(() => Math.abs(centerY(label, card) - centerY(first, card)) <= 1, 5000, labelName + " and " + firstControlName + " on one line");
            for (const part of [label, first].concat(parts)) {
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
            const label = findChild(textCard, "advancedFilterLabel_situacao");
            const value = findChild(textCard, "advancedValueSelector_situacao");
            const more = findChild(textCard, "advancedValuesButton_situacao");
            verify(label !== null && value !== null && more !== null);
            compare(more.small, true);
            compare(more.width, Theme.iconBoxSmall);
            // A card on its own, without a shared width, takes its label's width. The layout gives
            // whole pixels: 51 for a text 50.70 wide (macOS and Linux CI, 2026-12-04).
            fuzzyCompare(label.width, label.implicitWidth, 1);

            compare(value.displayText, "Valor");
            const clear = verifyClearFollowsTheValue(textCard, "advancedClearButton_situacao", () => textCard.textFilter = "", () => textCard.textFilter = "=APV");
            compare(value.displayText, "=APV");
            compare(value.ToolTip.text, "=APV");
            verifyOneLine(textCard, "advancedFilterLabel_situacao", "advancedOperator_situacao", [value, more, clear]);
        }

        function test_reprogramming_card_is_one_line_and_clear_follows_the_values() {
            const clear = verifyClearFollowsTheValue(reprogrammingCard, "reprogrammingClearButton", () => {
                derivationModel.onlyReprogrammed = false;
                derivationModel.reprogrammingValues = [];
            }, () => derivationModel.reprogrammingValues = ["2"]);
            verifyOneLine(reprogrammingCard, "advancedFilterLabel_reprogramming", "reprogrammingOperatorSelector", [clear]);
        }

        function test_derivation_card_is_one_line_and_clear_follows_the_mode() {
            const clear = verifyClearFollowsTheValue(derivationCard, "derivationClearButton", () => derivationModel.derivationMode = "all", () => derivationModel.derivationMode = "has");
            verifyOneLine(derivationCard, "advancedFilterLabel_derivation", "derivationModeSelector", [clear]);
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

        function test_cards_given_one_label_width_line_up_their_controls() {
            const shortLabel = findChild(shortCard, "advancedFilterLabel_anomalia");
            const longLabel = findChild(longCard, "advancedFilterLabel_responsavel_programacao");
            const shortOperator = findChild(shortCard, "advancedOperator_anomalia");
            const longOperator = findChild(longCard, "advancedOperator_responsavel_programacao");
            verify(shortLabel !== null && longLabel !== null && shortOperator !== null && longOperator !== null);
            verify(shortLabel.implicitWidth < longLabel.implicitWidth);
            tryVerify(() => shortLabel.width === scene.sharedLabelWidth && longLabel.width === scene.sharedLabelWidth);
            compare(shortOperator.mapToItem(scene, 0, 0).x, longOperator.mapToItem(scene, 0, 0).x);
        }
    }
}
