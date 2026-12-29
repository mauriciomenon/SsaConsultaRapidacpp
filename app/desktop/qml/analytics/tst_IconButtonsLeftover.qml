// Qt Quick Test of the buttons that showed a glyph or a short word (owner 2026-12-03, A16 and A17):
// each one is now an IconButton with its drawing and hint, in the square box of the theme, and a
// click still does what the old button did.
import QtQuick
import QtTest
import SsaConsultaRapida
import "../components" as Components

// The controls sit beside the TestCase, not inside it: a TestCase is invisible and its children
// get no mouse events.
Item {
    id: scene
    width: 800
    height: 540

    // Stand-in for the filter panel view model, as the reprogramming card and the pager read it.
    QtObject {
        id: filterModel
        property var statusShortcutValues: []
        property string activeFilterSummary: ""
        property int retries: 0
        property QtObject sector: QtObject {
            property var selectorValues: [""]
            property int selectorIndex: 0
            property bool hasMultipleSectorSelections: false
            property string quickSector: ""
            property string optionsError: "Falha ao carregar setores"
        }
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
        function statusShortcutState(code) {
            return 0;
        }
        function statusDescription(code) {
            return "";
        }
        function toggleStatusShortcut(code) {
        }
        function retryQuickSectorOptions() {
            retries += 1;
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

    QtObject {
        id: browseModel
        property int pageNumber: 2
        property int pageCount: 3
        property int pageSize: 50
        property int previousCount: 0
        property int nextCount: 0
        function previousPage() {
            previousCount += 1;
        }
        function nextPage() {
            nextCount += 1;
        }
        function apply() {
        }
    }

    QtObject {
        id: preferenceModel
        property var savedFilters: [
            {
                "name": "Alfa"
            }
        ]
        property string applied: ""
        property string removed: ""
        function applySavedFilter(name) {
            applied = name;
        }
        function removeSavedFilter(name) {
            removed = name;
        }
    }

    QtObject {
        id: timelineModel
        property var transitions: [
            {
                "fromCode": "APG",
                "fromName": "Aguardando",
                "fromWhen": "23/07/2026",
                "toCode": "SPG",
                "toName": "Programada",
                "toWhen": "28/07/2026",
                "elapsed": "5 d"
            }
        ]
        property bool loading: false
        property string error: ""
        property string transitionsSvg: "<svg/>"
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
        textFilter: "=APL"
        includeValues: []
        excludeValues: []
        operatorIndex: 0
        operatorLabel: "="
        cardWidth: 360
        cardHeight: 52
    }

    Components.AdvancedReprogrammingFilterCard {
        id: reprogrammingCard
        x: 400
        y: 10
        filterViewModel: filterModel
        derivation: derivationModel
        cardWidth: 360
        cardHeight: 52
    }

    Components.AdvancedDerivationFilterCard {
        id: derivationCard
        x: 10
        y: 80
        derivation: derivationModel
        cardWidth: 360
        cardHeight: 52
    }

    Components.AdvancedWeekEmissionCard {
        id: emissionCard
        x: 400
        y: 80
        week: weekModel
        cardWidth: 360
        cardHeight: 52
    }

    Components.AdvancedWeekExecutionCard {
        id: executionCard
        x: 10
        y: 150
        week: weekModel
        cardWidth: 360
        cardHeight: 52
    }

    Components.PagerQuickFilters {
        id: pager
        x: 10
        y: 220
        width: 700
        viewModel: browseModel
        filterViewModel: filterModel
    }

    Components.SavedFilterControls {
        id: savedFilters
        x: 10
        y: 270
        width: 420
        height: 32
        viewModel: null
        filterViewModel: filterModel
        preferenceFlow: preferenceModel
        savedFiltersMaximumWidth: 300
    }

    Components.SsaTransitionsDiagram {
        id: transitions
        x: 10
        y: 320
        width: 600
        height: 200
        viewModel: timelineModel
    }

    SignalSpy {
        id: textClearSpy
        target: textCard
        signalName: "textFilterClearRequested"
    }

    SignalSpy {
        id: reprogrammingApplySpy
        target: reprogrammingCard
        signalName: "applyRequested"
    }

    SignalSpy {
        id: derivationApplySpy
        target: derivationCard
        signalName: "applyRequested"
    }

    SignalSpy {
        id: emissionApplySpy
        target: emissionCard
        signalName: "applyRequested"
    }

    SignalSpy {
        id: executionApplySpy
        target: executionCard
        signalName: "applyRequested"
    }

    SignalSpy {
        id: copySpy
        target: transitions
        signalName: "copyTextRequested"
    }

    TestCase {
        name: "IconButtonsLeftover"
        when: windowShown

        // The button found by its objectName is an IconButton with this drawing and hint, in the
        // square box of the theme.
        function iconButton(owner, objectName, symbol, hint, box) {
            const button = findChild(owner, objectName);
            verify(button !== null, objectName);
            compare(button.symbol, symbol);
            compare(button.hint, hint);
            compare(button.width, box);
            compare(button.height, box);
            return button;
        }

        // The hint stays short; the name read by a screen reader keeps the card or filter name.
        // 2026-12-03 (owner, one line per card): the card icons are the small ones.
        function test_text_card_more_opens_the_values_and_close_clears() {
            const more = iconButton(textCard, "advancedValuesButton_situacao", "more", "Selecionar valores", Theme.iconBoxSmall);
            compare(more.Accessible.name, "Selecionar valores de Situacao");
            mouseClick(more);
            tryCompare(textCard, "valueListOpen", true);
            findChild(textCard, "advancedTextValuePopup_situacao").close();
            tryCompare(textCard, "valueListOpen", false);

            const clear = iconButton(textCard, "advancedClearButton_situacao", "close", "Limpar filtro", Theme.iconBoxSmall);
            compare(clear.Accessible.name, "Limpar filtro Situacao");
            mouseClick(clear);
            compare(textClearSpy.count, 1);
        }

        function test_reprogramming_card_close_clears_the_values() {
            const clear = iconButton(reprogrammingCard, "reprogrammingClearButton", "close", "Limpar filtro", Theme.iconBoxSmall);
            compare(clear.Accessible.name, "Limpar filtro de reprogramação");
            mouseClick(clear);
            compare(derivationModel.onlyReprogrammed, false);
            compare(derivationModel.reprogrammingValues.length, 0);
            compare(reprogrammingApplySpy.count, 1);
        }

        function test_derivation_card_close_shows_all() {
            const clear = iconButton(derivationCard, "derivationClearButton", "close", "Limpar Derivação", Theme.iconBoxSmall);
            compare(clear.Accessible.name, "Limpar filtro de derivação");
            mouseClick(clear);
            compare(derivationModel.derivationMode, "all");
            compare(derivationApplySpy.count, 1);
        }

        function test_week_cards_close_clears_only_their_range() {
            const emissionClear = iconButton(emissionCard, "issueWeekClearButton", "close", "Limpar Emissão", Theme.iconBoxSmall);
            compare(emissionClear.Accessible.name, "Limpar filtro de semana de emissão");
            mouseClick(emissionClear);
            compare(weekModel.issueWeekStartFilter, "");
            compare(weekModel.issueWeekEndFilter, "");
            compare(weekModel.executionWeekStartFilter, "202603");
            compare(emissionApplySpy.count, 1);

            const executionClear = iconButton(executionCard, "executionWeekClearButton", "close", "Limpar Execução", Theme.iconBoxSmall);
            compare(executionClear.Accessible.name, "Limpar filtro de semana de execução");
            mouseClick(executionClear);
            compare(weekModel.executionWeekStartFilter, "");
            compare(weekModel.executionWeekEndFilter, "");
            compare(executionApplySpy.count, 1);
        }

        function test_pager_chevrons_turn_the_page_and_reload_retries_the_sectors() {
            mouseClick(iconButton(pager, "pagerPreviousButton", "chevron-left", "Página anterior", Theme.iconBox));
            compare(browseModel.previousCount, 1);
            mouseClick(iconButton(pager, "pagerNextButton", "chevron-right", "Próxima página", Theme.iconBox));
            compare(browseModel.nextCount, 1);

            const retry = iconButton(pager, "quickSectorRetryButton", "reload", "Recarregar", Theme.iconBox);
            compare(retry.Accessible.name, "Tentar carregar setores novamente");
            verify(retry.visible);
            mouseClick(retry);
            compare(filterModel.retries, 1);
        }

        // Seen in the pictures of 2026-12-28: at the larger letters the box cut the first digit.
        function test_page_size_box_holds_its_widest_value_at_every_letter_size() {
            const box = findChild(pager, "pagerPageSize");
            const saved = Theme.fontSize;
            try {
                for (const size of ["normal", "large", "largest"]) {
                    Theme.fontSize = size;
                    tryVerify(() => box.width >= box.implicitWidth, 1000, size + " " + box.width + " of " + box.implicitWidth);
                }
            } finally {
                Theme.fontSize = saved;
            }
        }

        function test_saved_filter_close_keeps_the_margin_and_removes_that_filter() {
            const tag = findChild(savedFilters, "savedFilterTag-0");
            verify(tag !== null);
            const remove = iconButton(savedFilters, "savedFilterRemove-0", "close", "Remover filtro", Theme.iconBoxSmall);
            compare(remove.Accessible.name, "Remover filtro salvo Alfa");
            // Owner rule: a corner button keeps the theme margin from the edge of its chip.
            verify(tag.width - remove.mapToItem(tag, remove.width, 0).x >= Theme.spacingSm);
            // Its left edge removes too: the apply area of the chip stops before the button.
            mouseClick(remove, 1, remove.height / 2);
            compare(preferenceModel.removed, "Alfa");
            compare(preferenceModel.applied, "");
        }

        function test_transitions_copy_sends_the_svg_and_save_png_asks_the_background() {
            mouseClick(iconButton(transitions, "transitionsCopyButton", "copy", "Copiar SVG", Theme.iconBox));
            compare(copySpy.count, 1);
            compare(copySpy.signalArguments[0][0], "<svg/>");

            mouseClick(iconButton(transitions, "transitionsPngButton", "download", "Salvar PNG", Theme.iconBox));
            const menu = findChild(transitions, "exportBackgroundMenu");
            verify(menu !== null);
            tryCompare(menu, "opened", true);
            menu.close();
            tryCompare(menu, "visible", false);
        }
    }
}
