// Qt Quick Test of the search bar (owner 2026-12-03): "+ Aba" right of the theme button, the
// same gap on both sides of the SSA count, the applied filter chips in the chip font with a scroll
// bar only while they do not fit, the "Filtros" button centered in its box, and the saved filters
// switched apart from Preferencias.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtTest
import SsaConsultaRapida
import "../components" as Components

// The bar sits beside the TestCase, not inside it: a TestCase is invisible and its children get
// no mouse events. The stand-ins below hold only what SearchAndPager and its parts read.
Item {
    id: scene
    width: 1100
    height: 200

    QtObject {
        id: sectorStub
        property var selectorValues: [""]
        property int selectorIndex: 0
        property bool hasMultipleSectorSelections: false
        property string quickSector: ""
        property string optionsError: ""
    }

    QtObject {
        id: filterStub
        property var activeFilterEntries: []
        property bool excludeScaSesSte: false
        property bool hasExclusionFilter: false
        property string excludedStatusCodesText: ""
        property var statusShortcutValues: []
        property string activeFilterSummary: ""
        property var sector: sectorStub
        function removeActiveFilter(entry) {
        }
        function resetFilters() {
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
        }
    }

    QtObject {
        id: searchStub
        property string text: ""
        property var termLabels: []
        function edit(value) {
        }
        function apply() {
        }
        function clear() {
        }
        function removeTerm(index) {
        }
    }

    QtObject {
        id: browseStub
        property var filters: filterStub
        property var search: searchStub
        property bool canUndoFilters: false
        property int pageNumber: 1
        property int pageCount: 1
        property int pageSize: 100
        function undoFilters() {
        }
        function previousPage() {
        }
        function nextPage() {
        }
        function apply() {
        }
    }

    QtObject {
        id: preferenceFlowStub
        property var savedFilters: []
    }

    // In a column, as in Main.qml, so the bar takes the height it asks for.
    ColumnLayout {
        width: scene.width

        Components.SearchAndPager {
            id: searchBar
            Layout.fillWidth: true
            viewModel: browseStub
            preferenceFlow: preferenceFlowStub
            currentWeekText: "2026-49"
            ssaCountText: "1234/5678"
            newSearchEnabled: true
        }
    }

    SignalSpy {
        id: newSearchSpy
        target: searchBar
        signalName: "newSearchRequested"
    }

    SignalSpy {
        id: themeSpy
        target: searchBar
        signalName: "themeDialogRequested"
    }

    TestCase {
        name: "SearchBar"
        when: windowShown

        readonly property var shortTerms: ["contem TRAFO", "exclui SCA"]
        // Ten long chips: far more than the 1100 px bar holds.
        readonly property var longTerms: [...Array(10).keys()].map(index => "contem TRANSFORMADOR DE CORRENTE " + (index + 1))

        function named(name) {
            const item = findChild(searchBar, name);
            verify(item !== null, name);
            return item;
        }

        function visibleTags(item, found) {
            for (const child of item.children) {
                if (child.objectName === "searchTermTag" && child.visible)
                    found.push(child);
                visibleTags(child, found);
            }
            return found;
        }

        // Shows one chip per term and waits for the layouts to place them.
        function showTerms(terms) {
            searchStub.termLabels = terms;
            searchStub.text = terms.join(", ");
            tryVerify(() => visibleTags(searchBar, []).length === terms.length);
            verify(waitForPolish(scene.Window.window));
        }

        function boxIn(item, other) {
            return item.mapToItem(other, 0, 0, item.width, item.height);
        }

        function init() {
            showTerms([]);
            searchBar.preferencesEnabled = true;
            newSearchSpy.clear();
            themeSpy.clear();
        }

        // Room between the search row, the filter box and the pager row, and the bar height.
        function rowGaps() {
            const searchRow = boxIn(named("mainSearchGroup"), searchBar);
            const filterBox = boxIn(named("mainAppliedFilterBar"), searchBar);
            const pagerRow = boxIn(named("mainPagerRow"), searchBar);
            return {
                "above": filterBox.y - searchRow.y - searchRow.height,
                "below": pagerRow.y - filterBox.y - filterBox.height,
                "height": searchBar.height
            };
        }

        function test_two_short_chips_leave_no_band_under_them() {
            showTerms(shortTerms);
            const bar = named("mainAppliedFilterBar");
            const summary = named("mainFilterSummary");
            compare(summary.scrollBarReserve, 0);
            compare(summary.tagAreaHeight, summary.height);
            // The height the bar had before the scroll bar reserve was added to it.
            compare(bar.height, Theme.densityValue(searchBar.density, 30, 34, 38));
            for (const tag of visibleTags(searchBar, [])) {
                const box = boxIn(tag, bar);
                const above = box.y;
                const below = bar.height - box.y - box.height;
                verify(above > 0, "a chip touches the top of the bar");
                verify(Math.abs(above - below) <= 1, "room above " + above + " px, below " + below + " px");
            }
        }

        function test_chips_past_the_width_scroll_under_a_thin_bar_and_stay_whole() {
            showTerms(longTerms);
            const bar = named("mainAppliedFilterBar");
            const summary = named("mainFilterSummary");
            const scroller = named("summaryTagScroller");
            verify(scroller.contentWidth > scroller.availableWidth);
            const scrollBar = scroller.ScrollBar.horizontal;
            compare(scrollBar.policy, ScrollBar.AlwaysOn);
            verify(scrollBar.visible);
            verify(summary.scrollBarReserve > 0);
            compare(summary.scrollBarReserve, scrollBar.height);
            compare(bar.height, Theme.densityValue(searchBar.density, 30, 34, 38) + summary.scrollBarReserve);
            const scrollBarTop = scrollBar.mapToItem(bar, 0, 0).y;
            for (const tag of visibleTags(searchBar, [])) {
                const box = boxIn(tag, bar);
                verify(box.y > 0, tag.text + " is cut at the top");
                verify(box.y + box.height <= scrollBarTop, tag.text + " runs under the scroll bar");
            }
        }

        function test_chip_text_uses_the_chip_font_with_one_chip_or_many() {
            for (const terms of [shortTerms, ["contem TRAFO"]]) {
                showTerms(terms);
                for (const tag of visibleTags(searchBar, []))
                    compare(findChild(tag, "summaryTagLabel").font.pixelSize, Theme.chipFontSize);
            }
        }

        function test_filtros_button_is_centered_in_its_box() {
            const bar = named("mainAppliedFilterBar");
            const button = named("mainFiltersButton");
            for (const terms of [shortTerms, longTerms]) {
                showTerms(terms);
                const box = boxIn(button, bar);
                const offset = box.y + box.height / 2 - bar.height / 2;
                verify(Math.abs(offset) <= 1, "Filtros is " + offset + " px off center with " + terms.length + " chips");
            }
        }

        function test_ssa_count_has_the_same_gap_on_both_sides() {
            const week = boxIn(named("mainWeekLabel"), searchBar);
            const count = boxIn(named("mainSsaCountLabel"), searchBar);
            const suffix = boxIn(named("mainSsaCountSuffixLabel"), searchBar);
            const importButton = boxIn(named("mainImportXlsxButton"), searchBar);
            const left = count.x - week.x - week.width;
            const right = importButton.x - suffix.x - suffix.width;
            verify(left > 0, "the count touches the week");
            verify(Math.abs(left - right) <= 1, "gap left " + left + " px, right " + right + " px");
        }

        function test_new_tab_button_sits_right_of_the_theme_button() {
            const plus = named("mainNewSearchTabButton");
            const theme = named("mainThemeButton");
            compare(plus.text, "+ Aba");
            const plusBox = boxIn(plus, searchBar);
            const themeBox = boxIn(theme, searchBar);
            verify(plusBox.x > themeBox.x + themeBox.width, "+ Aba is not right of the theme button");
            verify(plusBox.x + plusBox.width < searchBar.width, "+ Aba touches the right border");
            // As tall as the text buttons of the row; the theme button is the smaller icon box.
            compare(plus.height, named("mainPreferencesButton").height);
            verify(Math.abs(plusBox.y + plusBox.height / 2 - themeBox.y - themeBox.height / 2) <= 1);
            verify(plus.enabled);
            mouseClick(plus);
            compare(newSearchSpy.count, 1);
        }

        // Section 4 of tests/smoke/ControlsLab.qml, the look the owner approved.
        function test_preferences_theme_and_new_tab_look_as_the_approved_gallery() {
            const preferences = named("mainPreferencesButton");
            const theme = named("mainThemeButton");
            const plus = named("mainNewSearchTabButton");
            // Owner 2026-12-04: Preferencias and Importar are icons with a hint (was:
            // preferences.secondary, a text button).
            compare(preferences.symbol, "settings");
            compare(preferences.ToolTip.text, "Preferências");
            // Owner 2026-12-09: the import arrow points up (was "download", pointing down).
            compare(named("mainImportXlsxButton").symbol, "upload");
            compare(named("mainImportXlsxButton").ToolTip.text, "Importar XLSX");
            verify(plus.secondary);
            compare(plus.ToolTip.text, "Nova aba");
            compare(plus.Accessible.name, "Abrir pesquisa em nova aba");
            compare(theme.hint, "Tema");
            compare(theme.ToolTip.text, "Tema");
            compare(theme.width, Theme.iconBox);
            compare(theme.height, Theme.iconBox);
            const sample = findChild(theme, "mainThemeColorSample");
            verify(sample !== null);
            verify(Qt.colorEqual(sample.color, Theme.accent));
            compare(sample.width, Theme.iconSize);
            compare(sample.x + sample.width / 2, theme.width / 2);
            compare(sample.y + sample.height / 2, theme.height / 2);
            mouseClick(theme);
            compare(themeSpy.count, 1);
        }

        function test_scroll_bar_room_goes_to_the_table_while_the_chips_fit() {
            const summary = named("mainFilterSummary");
            const bar = named("mainAppliedFilterBar");
            // With the chips past the width the bar is laid out as before 2026-12-03: the fixed
            // height that counts the scroll bar room. Its row spacing is the one to keep.
            showTerms(longTerms);
            const withScrollBar = rowGaps();
            // Owner 2026-12-04: 6 px more, the search as tall as the applied filters bar (was 126,
            // 142, 158).
            compare(withScrollBar.height, Theme.densityValue(searchBar.density, 132, 148, 164));
            compare(named("mainSearchGroup").height, Theme.densityValue(searchBar.density, 30, 34, 38));
            showTerms(shortTerms);
            const withoutScrollBar = rowGaps();
            compare(withoutScrollBar.height, withScrollBar.height - summary.scrollBarHeight);
            verify(Math.abs(withoutScrollBar.above - withScrollBar.above) <= 1, "search row to filter box " + withoutScrollBar.above + " px, before " + withScrollBar.above + " px");
            verify(Math.abs(withoutScrollBar.below - withScrollBar.below) <= 1, "filter box to pager row " + withoutScrollBar.below + " px, before " + withScrollBar.below + " px");
            for (const tag of visibleTags(searchBar, [])) {
                const box = boxIn(tag, bar);
                const above = box.y;
                const below = bar.height - box.y - box.height;
                verify(Math.abs(above - below) <= 1, "room above " + above + " px, below " + below + " px");
            }
        }

        function test_saved_filters_switch_apart_from_preferences() {
            const filtros = named("mainFiltersButton");
            const preferences = named("mainPreferencesButton");
            const theme = named("mainThemeButton");
            searchBar.savedFiltersEnabled = false;
            searchBar.preferencesEnabled = true;
            verify(!filtros.enabled);
            verify(preferences.enabled);
            verify(theme.enabled);
            searchBar.savedFiltersEnabled = true;
            searchBar.preferencesEnabled = false;
            verify(filtros.enabled);
            verify(!preferences.enabled);
            verify(!theme.enabled);
        }
    }
}
