// Qt Quick Test of the Preferences window (owner 2026-12-03, lot P1, items A22-A34): the seven
// tabs, the default buttons of each section, the global restore behind a confirmation, the field
// order of the standard and the compact fields in the Detalhes tab, the font size choice, and
// every opening centered on the work area of the main window's screen. Owner 2026-12-07
// (questionnaire 4): user default, Aplicar, Descartar; one footer for them that replaced the
// buttons of each section is a design choice 2026-12-07, not asked to the owner. Owner 2026-12-08
// (items 16, 17 and 21): an eighth tab, "Navegador do SAM", the two sub-tabs of "Filtros
// avancados" and the question before "Restaurar padrao" of the Tabela tab. Owner 2026-12-09: six
// tabs of one width ("SAM" holds the browser and the refresh, "Outros" the import and the global
// defaults) and the window as wide as their bar; then seven, with "Analises" (item 18).
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtTest
import SsaConsultaRapida
import "../components" as Components

Item {
    id: scene
    width: 200
    height: 120

    // Empty orders: the rows of the field order list are not under test here.
    ListModel {
        id: fieldOrderStub
        property int orderedCount: 0
    }

    ListModel {
        id: compactFieldOrderStub
        property int orderedCount: 0
    }

    QtObject {
        id: uiStub
        property string theme: "ssa-dark"
        property string density: "normal"
        property string fontSize: "normal"
        property string mainLayout: "a"
        property bool filtersVisible: true
        property bool detailsVisible: true
        property bool detailsRelationsShown: true
        property bool detailsRelationsBelow: false
        property bool detailsCompactFields: false
        property int detailsCompactColumns: 0
        property var detailsHiddenFields: []
        property var detailsCompactHiddenFields: []
        property bool detailsWidthFollowsWindow: false
        property int detailsPreferredWidth: 560
        property int detailsPanelWidth: 560
        property int detailsMinimumWidth: 300
        property int detailsMaximumWidth: 900
        property int detailsMaximumWidthPercent: 50
        property int detailsWidthShare: 40
        property int detailsPanelWidthPercent: 0
        property var advancedFilterHiddenCards: []
        property var detailsFieldOrder: fieldOrderStub
        property var advancedFilterCardOrder: []
        property var advancedFilterMoveCalls: []
        property int advancedFilterResetCount: 0
        property var detailsCompactFieldOrder: compactFieldOrderStub
        function setAdvancedFilterCardShown(key, shown) {
        }
        function showAllAdvancedFilterCards() {
        }
        function moveAdvancedFilterCard(fromKey, toKey) {
            advancedFilterMoveCalls = advancedFilterMoveCalls.concat([fromKey + "->" + toKey]);
        }
        function resetAdvancedFilterCards() {
            advancedFilterResetCount += 1;
        }
        // The lines of the per-column filters, each change recorded as "<key>:<shown>".
        property var columnFilterHiddenColumns: []
        property var columnFilterOrder: []
        property var columnFilterCalls: []
        property var columnFilterMoveCalls: []
        property int columnFilterResetCount: 0
        function setColumnFilterShown(key, shown) {
            columnFilterCalls = columnFilterCalls.concat([key + ":" + shown]);
        }
        function showAllColumnFilters() {
        }
        function moveColumnFilter(fromKey, toKey) {
            columnFilterMoveCalls = columnFilterMoveCalls.concat([fromKey + "->" + toKey]);
        }
        function resetColumnFilters() {
            columnFilterResetCount += 1;
        }
        // The SAM browser options; the limits are constants of the real model.
        property string samPageMode: "theme"
        property int samZoomPercent: 100
        property int samColumnPercent: 50
        readonly property int samMinimumZoomPercent: 25
        readonly property int samMaximumZoomPercent: 500
        readonly property int samMinimumColumnPercent: 30
        readonly property int samMaximumColumnPercent: 70
        // The Analises choices (owner 2026-12-08, item 18), each change recorded as "<key>:<value>".
        property var analyticsOptions: ({
                "tab": 0,
                "dashboard_period": 0,
                "custom_period": 0,
                "calendar_visible": 0,
                "metric": 1,
                "grain": 0,
                "breakdown_division": 1,
                "breakdown_sector": 0,
                "breakdown_person": 0,
                "person_role": 2,
                "category_sort": 0,
                "legend": 0,
                "quick_reports": 0,
                "hide_zero_categories": 0,
                "hide_zero_series": 0,
                "include_empty_people": 0,
                "list_zero_values": 0,
                "chart_table": 0
            })
        property var analyticsCalls: []
        function setAnalyticsOption(key, value) {
            analyticsCalls = analyticsCalls.concat([key + ":" + value]);
            const next = Object.assign({}, analyticsOptions);
            next[key] = value;
            analyticsOptions = next;
        }
        // The bottom band of Aparencia (P157 (9)); not under test here.
        property int bottomPaneHeight: 0
        readonly property int minimumBottomPaneHeight: 200
    }

    // Records each call of the footer buttons as "<kind>". Owner 2026-12-08 (item 25): the calls
    // for one section alone are gone from the real flow, and from this stand-in.
    QtObject {
        id: flowStub
        signal userDefaultsChanged
        property var savedSections: ({})
        property var calls: []
        property int restoreCount: 0
        property var importedFrom: []
        property string defaultsMessage: ""
        // The footer calls, recorded as "<kind>" (one footer: design choice 2026-12-07, not
        // asked to the owner).
        function hasAnyUserDefault() {
            return Object.keys(savedSections).length > 0;
        }
        function saveAllAsUserDefault() {
            calls = calls.concat(["saveAll"]);
        }
        function restoreAllUserDefaults() {
            calls = calls.concat(["loadAll"]);
        }
        function beginOptionsEdit() {
            calls = calls.concat(["begin"]);
        }
        function applyOptionsEdit() {
            calls = calls.concat(["apply"]);
        }
        function discardOptionsEdit() {
            calls = calls.concat(["discard"]);
        }
        function restoreEverything() {
            restoreCount += 1;
        }
        function importFrom(fileUrl) {
            importedFrom = importedFrom.concat([String(fileUrl)]);
        }
    }

    // No rows: the column list is not under test here.
    ListModel {
        id: columnsStub
        property int minColumnWidth: 40
        property int maxColumnWidth: 1000
        function setFilterText(text) {
        }
        function selectAll() {
        }
    }

    // Column flow of the tab in front, the one the Tabela tab edits.
    QtObject {
        id: columnFlowStub
        property int discardCount: 0
        property int applyCount: 0
        property int resetCount: 0
        function applyColumnSettings() {
            applyCount += 1;
        }
        function discardColumnSettings() {
            discardCount += 1;
        }
        function resetColumnSettings() {
            resetCount += 1;
        }
    }

    // Column flow of the live search: differs from the one in front when a frozen tab is shown.
    QtObject {
        id: liveColumnFlowStub
        property int discardCount: 0
        function discardColumnSettings() {
            discardCount += 1;
        }
    }

    QtObject {
        id: workflowsStub
        signal derivationsReplacementPreviewed(int kept, int added, int removed, var removedSample, int reportsRetired, var removedByType)
        // Work area of the main window's screen, away from the main window itself.
        property rect area: Qt.rect(100, 50, 1600, 1000)
        property var askedWindow: null
        property int importRowsPerChunk: 1000
        property int importSqliteBusyWaitMs: 3000
        property bool samRefreshEnabled: false
        property bool samAutoRefreshEnabled: false
        property string samScrapReportRoot: ""
        property string samCaFile: ""
        property string samBaseUrl: ""
        property string samExecutorSectors: ""
        property string samScope: ""
        property int samIntervalMinutes: 30
        property bool running: false
        property var previewReplaceCalls: []
        property var replaceDerivationsCalls: []
        property int rescanFullCount: 0
        property int compactDatabaseCount: 0
        property int checkWriteLockCount: 0
        property var nextReplacementPreview: null
        function availableWindowGeometry(window) {
            askedWindow = window;
            return area;
        }
        function refreshSamNow() {
        }
        function previewReplaceDerivations(files) {
            previewReplaceCalls = previewReplaceCalls.concat([files.slice()]);
            if (nextReplacementPreview !== null) {
                const preview = nextReplacementPreview;
                derivationsReplacementPreviewed(preview.kept, preview.added, preview.removed, preview.removedSample, preview.reportsRetired, preview.removedByType);
            }
        }
        function replaceDerivations(files) {
            replaceDerivationsCalls = replaceDerivationsCalls.concat([files.slice()]);
        }
        function rescanFull() {
            rescanFullCount += 1;
        }
        function compactDatabase() {
            compactDatabaseCount += 1;
        }
        function checkWriteLock() {
            checkWriteLockCount += 1;
        }
    }

    QtObject {
        id: viewModelStub
        property var ui: uiStub
        property var preferenceFlow: flowStub
        property var columns: columnsStub
        property var columnFlow: liveColumnFlowStub
        property var actions: ({
                "workflows": workflowsStub
            })
    }

    QtObject {
        id: browseStub
        property int pageSize: 50
        // The sort boxes of Tabela (P157 (9)); not under test here.
        property string sortColumnKey: ""
        property bool sortAscending: false
        readonly property var sortColumnChoices: [
            {
                "key": "numero_ssa",
                "label": "Número da SSA"
            }
        ]
        function setSort(key, ascending) {
        }
    }

    Component {
        id: columnSelectorComponent

        Components.ColumnSelectorPopup {}
    }

    Window {
        id: mainWindow
        x: 900
        y: 600
        width: 900
        height: 700
        visible: true
    }

    Components.PreferencesDialog {
        id: dialog
        viewModel: viewModelStub
        browse: browseStub
        columns: columnsStub
        columnFlow: columnFlowStub
        transientParent: mainWindow
        advancedCardChoices: [
            {
                "key": "anomalia",
                "label": "Anomalia"
            }
        ]
        advancedShownKeys: ["anomalia"]
        columnFilterChoices: [
            {
                "key": "numero_ssa",
                "label": "Numero da SSA"
            }
        ]
        columnFilterShownKeys: ["numero_ssa"]
    }

    TestCase {
        name: "PreferencesWindow"
        when: windowShown

        readonly property var sections: ["appearance", "details", "table", "advanced_filters", "import"]

        function descendants(item) {
            let found = [];
            for (const child of item.children)
                found = found.concat([child], descendants(child));
            return found;
        }

        // From the window: the confirmation and the file dialog are not items, only children.
        function named(name) {
            const found = findChild(dialog, name);
            verify(found !== null, name);
            return found;
        }

        function showTab(index) {
            named("preferencesTabs").currentIndex = index;
        }

        // The width the window takes for the width it wants (audit 2026-12-10, items 7 and 8):
        // the screen less Theme.windowEdgeMargin on each side caps it, never under 800 px or the
        // screen.
        function expectedWidth(wanted) {
            const screenWidth = dialog.availableScreenWidth;
            return Math.max(Math.min(screenWidth, 800), Math.min(wanted, screenWidth - 2 * Theme.windowEdgeMargin));
        }

        function init() {
            flowStub.calls = [];
            flowStub.restoreCount = 0;
            flowStub.importedFrom = [];
            flowStub.savedSections = ({});
            flowStub.userDefaultsChanged();
            workflowsStub.running = false;
            workflowsStub.previewReplaceCalls = [];
            workflowsStub.replaceDerivationsCalls = [];
            workflowsStub.rescanFullCount = 0;
            workflowsStub.compactDatabaseCount = 0;
            workflowsStub.checkWriteLockCount = 0;
            workflowsStub.nextReplacementPreview = null;
            uiStub.fontSize = "normal";
            dialog.open();
            tryVerify(() => dialog.visible);
        }

        function cleanup() {
            dialog.close();
            tryVerify(() => !dialog.visible);
        }

        // Owner 2026-12-08 (item 17): eight then, with "Navegador do SAM". Owner 2026-12-09: six,
        // "SAM" and "Outros" in place of the four last ones; the function keeps its name. Seven
        // again since 2026-12-09 noon: "Analises" (owner item 18) before "Outros" (design choice).
        function test_seven_tabs_in_order() {
            const tabs = named("preferencesTabs");
            let titles = [];
            for (let index = 0; index < tabs.count; ++index)
                titles.push(tabs.itemAt(index).text);
            compare(titles, ["Aparência", "Detalhes", "Tabela", "Filtros avançados", "SAM", "Análises", "Outros"]);
        }

        // Owner 2026-12-08 (items 18, 19): the Analises tab shows the kept choices and changes
        // them; the window reads the same ones (tst_CustomAnalysisForm.qml).
        function test_analytics_tab_shows_and_changes_the_kept_choices() {
            showTab(5);
            const metric = named("preferencesAnalyticsMetric");
            const role = named("preferencesAnalyticsPersonRole");
            const division = named("preferencesAnalyticsBreakdownDivision");
            const table = named("preferencesAnalyticsChartTable");
            tryVerify(() => metric.visible && metric.width > 0);
            compare(metric.displayText, "Executadas");
            // With their accents since 2026-12-09 (owner: accents in every text on screen).
            compare(role.displayText, "Execução");
            compare(named("preferencesAnalyticsCustomPeriod").displayText, "Último mês");
            compare(named("preferencesAnalyticsDashboardPeriod").displayText, "Último mês civil completo");
            // Owner 2026-12-09: every choice of Analises is a selection box; yes/no uses Nao/Sim
            // so the index matches the stored 0/1 value.
            compare(division.currentIndex, 1);
            compare(division.displayText, "Sim");
            compare(table.currentIndex, 0);
            compare(table.displayText, "Não");
            uiStub.analyticsCalls = [];
            metric.activated(8);
            division.activated(0);
            table.activated(1);
            compare(uiStub.analyticsCalls, ["metric:8", "breakdown_division:0", "chart_table:1"]);
            compare(metric.displayText, "Prazo das pendentes");
            compare(division.displayText, "Não");
            compare(table.displayText, "Sim");
            // A change made in the window shows here.
            uiStub.setAnalyticsOption("person_role", 0);
            compare(role.displayText, "Solicitante");
            uiStub.setAnalyticsOption("metric", 1);
            uiStub.setAnalyticsOption("person_role", 2);
            uiStub.setAnalyticsOption("breakdown_division", 1);
            uiStub.setAnalyticsOption("chart_table", 0);
            compare(division.currentIndex, 1);
            compare(division.displayText, "Sim");
            compare(table.currentIndex, 0);
            compare(table.displayText, "Não");
            showTab(0);
        }

        // The tabs of the bar have one width (owner 2026-12-10, P158 i: the tab of the longest
        // title takes the rounding rest; it was the last one) and the bar ends at the end of the
        // area.
        function verifyOneTabWidth(tabs, label) {
            const first = tabs.itemAt(0).width;
            for (let index = 1; index < tabs.count; ++index) {
                if (index !== dialog.roomiestTab)
                    compare(tabs.itemAt(index).width, first, label + " " + tabs.itemAt(index).text);
            }
            const roomiest = tabs.itemAt(dialog.roomiestTab);
            verify(roomiest.width >= first && roomiest.width - first < tabs.count, label + " " + roomiest.text + " " + roomiest.width + " first " + first);
            const last = tabs.itemAt(tabs.count - 1);
            // On screen: the list of the bar may hold its tabs left of its start after a resize.
            compare(tabs.itemAt(0).mapToItem(tabs, 0, 0).x, 0, label);
            compare(last.mapToItem(tabs, last.width, 0).x, tabs.width, label);
            return first;
        }

        // Owner 2026-12-09: "devem ter sempre o mesmo tamanho" and "porque a janela tao larga?".
        // Every tab of one width on every tab in front and at every font size; a wider window
        // shares its width. Owner 2026-12-10 (P158 i): the window is 800 px wide at the normal
        // letter and scaled with it, or the screen when that is narrower (was: as wide as a bar of
        // tabs of the widest title), and the tabs share its bar. Audit 2026-12-10 (items 7 and 8):
        // the screen less Theme.windowEdgeMargin on each side caps it, never under 800 px or the
        // screen (expectedWidth).
        function test_tabs_share_one_width_and_set_the_window_width() {
            const tabs = named("preferencesTabs");
            const chrome = tabs.leftPadding + tabs.rightPadding + 2 * (Theme.cardGap + Theme.cardPadding);
            compare(dialog.tabTitles[dialog.roomiestTab], "Filtros avançados");
            for (const size of ["normal", "larger", "normal"]) {
                Theme.fontSize = size;
                const expected = expectedWidth(Math.round(800 * Math.max(1, Theme.fontScale)));
                // The content and the tabs follow the new width on the resize event.
                tryVerify(() => dialog.width === expected && dialog.contentItem.width === dialog.width && !isPolishScheduled(tabs), 5000, size + " width " + dialog.width + " content " + dialog.contentItem.width);
                compare(dialog.minimumWidth, dialog.width, size);
                for (let page = 0; page < tabs.count; ++page) {
                    showTab(page);
                    const width = verifyOneTabWidth(tabs, size + " on tab " + page);
                    compare(width, Math.floor((dialog.width - chrome - tabs.spacing * (tabs.count - 1)) / tabs.count), size + " on tab " + page);
                }
            }
            // Wider by hand. Since the seventh tab (2026-12-09, item 18) the window already takes
            // the 800 px of the offscreen screen and its tabs are narrower than the widest title:
            // wider, they widen from where they were.
            const startWidth = dialog.width;
            const startTab = tabs.itemAt(0).width;
            dialog.width = startWidth + 31;
            // The resize reaches the window content as an event, after the width reads the new value.
            tryVerify(() => tabs.itemAt(0).width > startTab && !isPolishScheduled(tabs), 5000, "tab " + tabs.itemAt(0).width + " of " + startTab + " in " + dialog.width);
            verifyOneTabWidth(tabs, "wider");
            dialog.width = Qt.binding(() => dialog.minimumWidth);
            tryCompare(dialog, "width", startWidth);
            showTab(0);
        }

        // Owner 2026-12-10 (P158 i approved: "certificar que existem limites, e eles sao
        // razoaveis"): at the four letter sizes the window is 800, 800, 920 or 1040 px and never
        // wider or taller than the screen; where the screen leaves the whole width no title is cut.
        // Design choice 2026-12-10 (owner informed, audit item 8): never narrower than 800 px, so
        // the small letter keeps 800 (it was 736, and "Filtros avancados" had 7 px each side).
        // Audit 2026-12-10 (item 7): the window leaves Theme.windowEdgeMargin on each side for its
        // frame and title bar (the 800 px floor wins on a work area narrower than 848 px).
        function test_window_size_stays_within_its_limits_at_every_letter_size() {
            const tabs = named("preferencesTabs");
            for (const size of ["small", "normal", "large", "larger"]) {
                Theme.fontSize = size;
                const wanted = Math.round(800 * Math.max(1, Theme.fontScale));
                const room = dialog.availableScreenWidth - 2 * Theme.windowEdgeMargin;
                // The window width reads the new value at once; its content, and the tabs shared
                // from it, follow only on the resize event (until then they keep the last size).
                tryVerify(() => dialog.width === expectedWidth(wanted) && dialog.contentItem.width === dialog.width && !isPolishScheduled(tabs), 5000, size + " width " + dialog.width + " content " + dialog.contentItem.width);
                verify(wanted >= 800 && wanted <= 1040, size + " wanted " + wanted);
                verify(dialog.height <= dialog.availableScreenHeight, size + " height " + dialog.height);
                verify(dialog.height <= dialog.availableScreenHeight - 2 * Theme.windowEdgeMargin, size + " height " + dialog.height + " leaves no room for the frame on " + dialog.availableScreenHeight);
                if (room >= 800)
                    verify(dialog.width <= room, size + " width " + dialog.width + " leaves no room for the frame on " + dialog.availableScreenWidth);
                let widestTitle = 0;
                for (let index = 0; index < tabs.count; ++index) {
                    const tab = tabs.itemAt(index);
                    widestTitle = Math.max(widestTitle, tab.contentItem.implicitWidth + tab.leftPadding + tab.rightPadding);
                    // Windows letter only, as tst_PreferencesLook.qml: the Linux DejaVu titles
                    // need more than 800 px (CI note 2026-12-10).
                    if (wanted <= room && Qt.platform.os === "windows")
                        verify(!tab.contentItem.truncated, size + " cuts " + tab.text + " in " + tab.width);
                }
                console.info("P158 i limits", size, "window", dialog.width + "x" + dialog.height, "tab", tabs.itemAt(0).width, "widest title", Math.ceil(widestTitle), "screen", dialog.availableScreenWidth + "x" + dialog.availableScreenHeight);
            }
            Theme.fontSize = "normal";
            tryVerify(() => dialog.width === expectedWidth(800) && dialog.contentItem.width === dialog.width && !isPolishScheduled(tabs), 5000);
        }

        // Owner 2026-12-20 (P157 (13)): the step above "Maior" (1.45) keeps the limits of the
        // test above: the window 1160 px where the screen has room, never wider or taller than
        // the screen less the frame margin, every tab of one width.
        function test_largest_letter_keeps_the_window_limits_and_one_tab_width() {
            const tabs = named("preferencesTabs");
            const chrome = tabs.leftPadding + tabs.rightPadding + 2 * (Theme.cardGap + Theme.cardPadding);
            try {
                Theme.fontSize = "largest";
                const wanted = Math.round(800 * Math.max(1, Theme.fontScale));
                compare(wanted, 1160);
                tryVerify(() => dialog.width === expectedWidth(wanted) && dialog.contentItem.width === dialog.width && !isPolishScheduled(tabs), 5000, "width " + dialog.width + " content " + dialog.contentItem.width);
                verify(dialog.height <= dialog.availableScreenHeight - 2 * Theme.windowEdgeMargin, "height " + dialog.height + " on " + dialog.availableScreenHeight);
                const room = dialog.availableScreenWidth - 2 * Theme.windowEdgeMargin;
                if (room >= 800)
                    verify(dialog.width <= room, "width " + dialog.width + " on " + dialog.availableScreenWidth);
                for (let page = 0; page < tabs.count; ++page) {
                    showTab(page);
                    const width = verifyOneTabWidth(tabs, "largest on tab " + page);
                    compare(width, Math.floor((dialog.width - chrome - tabs.spacing * (tabs.count - 1)) / tabs.count), "largest on tab " + page);
                }
                console.info("P157 (13) largest", "window", dialog.width + "x" + dialog.height, "tab", tabs.itemAt(0).width, "screen", dialog.availableScreenWidth + "x" + dialog.availableScreenHeight);
            } finally {
                Theme.fontSize = "normal";
                tryVerify(() => dialog.width === expectedWidth(800) && dialog.contentItem.width === dialog.width && !isPolishScheduled(tabs), 5000);
                showTab(0);
            }
        }

        // Owner 2026-12-09: "Navegador do SAM" above "Atualizacao do SAM" in "SAM"; "Importar
        // planilhas" above "Padroes globais" in "Outros"; their boxes line up across the parts.
        function test_sam_and_other_tabs_hold_both_parts() {
            // "Outros" 6 since 2026-12-09 noon, after "Analises" (owner item 18).
            const parts = [[4, ["preferencesSamPageMode", "preferencesSamZoom", "preferencesSamRefreshSettings", "preferencesSamRefreshNowButton"]], [6, ["preferencesImportRowsPerChunk", "preferencesImportBusyWait", "preferencesRestoreEverything", "preferencesImportFrom"]]];
            for (const [page, names] of parts) {
                showTab(page);
                for (const name of names) {
                    const item = named(name);
                    tryVerify(() => item.visible && item.width > 0, 5000, name);
                }
            }
            showTab(4);
            const zoom = named("preferencesSamZoom");
            const interval = named("samIntervalSpinBox");
            tryVerify(() => !isPolishScheduled(interval.parent));
            compare(zoom.mapToItem(null, 0, 0).x, interval.mapToItem(null, 0, 0).x);
            const zoomTop = zoom.mapToItem(null, 0, 0).y;
            verify(zoomTop < named("preferencesSamRefreshSettings").mapToItem(null, 0, 0).y);
            showTab(0);
        }

        function test_advanced_filters_sentence_is_gone() {
            const texts = descendants(dialog.contentItem).filter(item => typeof item.text === "string").map(item => item.text);
            verify(texts.indexOf("Aparência") >= 0);
            verify(!texts.some(text => text.indexOf("o mesmo que o botao Campos") >= 0));
        }

        function test_advanced_filters_mark_every_card_with_a_check_box() {
            showTab(3);
            const list = named("preferencesAdvancedCardChoices");
            compare(list.allAsCheckBox, true);
            tryVerify(() => list.visible && list.height > 0);
            verify(!descendants(list).some(item => item.visible && item.text === "Mostrar todos"));
        }

        // Owner 2026-12-08 (item 16): "Filtros avancados" has the two sub-tabs of the filter panel.
        // Design recommendation (report X6, no owner answer on it): "Avancados" in front; "Por
        // coluna" has "Todos" and one box per line.
        function test_filters_tab_has_the_two_sub_tabs_of_the_filter_panel() {
            showTab(3);
            const kind = named("preferencesFilterKind");
            compare(kind.count, 2);
            compare(kind.itemAt(0).text, "Por coluna");
            compare(kind.itemAt(1).text, "Avançados");
            compare(kind.currentIndex, 1);
            const columnList = named("preferencesColumnFilterChoices");
            verify(!columnList.visible);
            kind.currentIndex = 0;
            tryVerify(() => columnList.visible && columnList.height > 0);
            verify(!named("preferencesAdvancedCardChoices").visible);
            compare(columnList.columnFilters, true);
            const all = findChild(columnList, "columnFilterChoiceAll");
            verify(all !== null && all.visible);
            compare(all.text, "Todos");
            const line = findChild(columnList, "columnFilterChoice-numero_ssa");
            verify(line !== null && line.visible, "one box per line");
            compare(line.text, "Numero da SSA");
            verify(line.checked);
            uiStub.columnFilterCalls = [];
            line.toggle();
            line.toggled();
            compare(uiStub.columnFilterCalls, ["numero_ssa:false"]);
            kind.currentIndex = 1;
        }

        // Owner 2026-12-08 (item 17): the "Navegador do SAM" tab writes the page mode, the zoom and
        // the width of the SAM column.
        function test_sam_browser_tab_writes_the_three_options() {
            // 4 since 2026-12-09: the browser options are the top part of "SAM".
            showTab(4);
            const mode = named("preferencesSamPageMode");
            tryVerify(() => mode.visible && mode.width > 0);
            compare(mode.count, 3);
            compare(mode.displayText, "Seguir o tema");
            mode.activated(2);
            compare(uiStub.samPageMode, "dark");
            compare(mode.displayText, "Sempre escura");
            mode.activated(1);
            compare(uiStub.samPageMode, "light");
            compare(mode.displayText, "Sempre clara");

            const zoom = named("preferencesSamZoom");
            compare(zoom.from, uiStub.samMinimumZoomPercent);
            compare(zoom.to, uiStub.samMaximumZoomPercent);
            compare(zoom.value, 100);
            zoom.increase();
            zoom.valueModified();
            // Owner 2026-12-09: one step is 5% (was 10%).
            compare(uiStub.samZoomPercent, 105);

            // Owner 2026-12-10: the share of the window, 30 to 70 in steps of 5 (was px, 0 for
            // half).
            const share = named("preferencesSamColumnPercent");
            compare(share.from, uiStub.samMinimumColumnPercent);
            compare(share.to, uiStub.samMaximumColumnPercent);
            compare(share.value, 50);
            share.increase();
            share.valueModified();
            compare(uiStub.samColumnPercent, 55);

            uiStub.samPageMode = "theme";
            uiStub.samZoomPercent = 100;
            uiStub.samColumnPercent = 50;
        }

        // Owner 2026-12-08 (item 21): "Restaurar padrao" of the Tabela tab asks first; "Cancelar"
        // changes nothing.
        function test_table_restore_default_asks_first() {
            showTab(2);
            const button = named("preferencesColumnsRestoreDefault");
            const confirm = named("preferencesColumnsRestoreConfirm");
            tryVerify(() => button.visible && button.width > 0);
            const resets = columnFlowStub.resetCount;
            button.clicked();
            tryVerify(() => confirm.opened);
            compare(columnFlowStub.resetCount, resets);
            verify(descendants(confirm.contentItem).some(item => item.text === "Restaurar o padrão desta lista?"));
            findChild(confirm, "restoreListCancel").clicked();
            tryVerify(() => !confirm.visible);
            compare(columnFlowStub.resetCount, resets);

            button.clicked();
            tryVerify(() => confirm.opened);
            findChild(confirm, "restoreListAccept").clicked();
            tryVerify(() => !confirm.visible);
            compare(columnFlowStub.resetCount, resets + 1);
        }

        // Review R3 2026-12-09 (A11): the window closed by its title bar while the question is
        // open answers "Cancelar"; opened again it shows no question and nothing was restored.
        function test_closing_the_window_closes_the_restore_question() {
            showTab(2);
            const button = named("preferencesColumnsRestoreDefault");
            const confirm = named("preferencesColumnsRestoreConfirm");
            tryVerify(() => button.visible && button.width > 0);
            const resets = columnFlowStub.resetCount;
            button.clicked();
            tryVerify(() => confirm.opened);
            dialog.close();
            tryVerify(() => !dialog.visible);
            dialog.open();
            tryVerify(() => dialog.visible);
            showTab(2);
            wait(50);
            verify(!confirm.visible);
            compare(columnFlowStub.resetCount, resets);
        }

        // Owner 2026-12-07 (questionnaire 4): save and load the user's default. One footer for
        // every tab that replaced the three buttons of each section is a design choice 2026-12-07,
        // not asked to the owner (test_each_section_row_calls_its_own_section before).
        function test_footer_saves_and_loads_the_user_default_of_every_section() {
            for (const name of sections)
                verify(findChild(dialog, name + "DefaultsSave") === null, name);
            named("preferencesSaveUserDefault").clicked();
            named("preferencesLoadUserDefault").clicked();
            compare(flowStub.calls, ["begin", "saveAll", "loadAll"]);
            verify(!descendants(dialog.contentItem).some(item => item.visible && item.text === "Fechar"));
        }

        // The load button follows the saved default (per section before:
        // test_user_default_button_follows_the_saved_default).
        function test_load_button_follows_the_saved_default() {
            const load = named("preferencesLoadUserDefault");
            verify(!load.enabled);
            flowStub.savedSections = {
                "details": true
            };
            flowStub.userDefaultsChanged();
            verify(load.enabled);
            flowStub.savedSections = ({});
            flowStub.userDefaultsChanged();
            verify(!load.enabled);
        }

        // Owner 2026-12-07 (questionnaire 4): "Aplicar" keeps the draft and the column list;
        // "Descartar" puts the options back. That the window close does it too is a design choice
        // 2026-12-07; the owner kept it for the loaded default on 2026-12-08 (item 23).
        function test_apply_keeps_and_discard_puts_back() {
            const applied = columnFlowStub.applyCount;
            named("preferencesApply").clicked();
            tryVerify(() => !dialog.visible);
            compare(flowStub.calls, ["begin", "apply", "discard"]);
            compare(columnFlowStub.applyCount, applied + 1);

            flowStub.calls = [];
            dialog.open();
            tryVerify(() => dialog.visible);
            named("preferencesDiscard").clicked();
            tryVerify(() => !dialog.visible);
            compare(flowStub.calls, ["begin", "discard"]);
            compare(columnFlowStub.applyCount, applied + 1);
        }

        // Owner 2026-12-09: "porque filtros avancados e por coluna estao em uma coluna infinita e
        // nao ocupa pelo menos uma segunda coluna na mesma area?". Both lists in two columns,
        // filled top to bottom in the order of the filter panel.
        function test_filter_lists_take_two_columns() {
            const before = dialog.advancedCardChoices;
            const cards = [];
            for (let index = 0; index < 6; ++index)
                cards.push({
                    "key": "card" + index,
                    "label": "Cartao " + index
                });
            dialog.advancedCardChoices = cards;
            showTab(3);
            named("preferencesFilterKind").currentIndex = 1;
            // The check boxes are in the scroll view: children of its content, not of the window.
            const inList = (list, name) => descendants(named(list)).find(item => item.objectName === name);
            tryVerify(() => inList("preferencesAdvancedCardChoices", "advancedCardChoice-card3") !== undefined, 5000);
            const first = inList("preferencesAdvancedCardChoices", "advancedCardChoice-card0");
            const fourth = inList("preferencesAdvancedCardChoices", "advancedCardChoice-card3");
            tryVerify(() => first.visible && fourth.visible && fourth.x > 0, 5000);
            compare(fourth.y, first.y);
            verify(fourth.x >= first.x + first.width);
            verify(inList("preferencesAdvancedCardChoices", "advancedCardChoice-card1").y > first.y);
            compare(inList("preferencesAdvancedCardChoices", "advancedCardChoiceGrid").columns, 2);
            // Owner 2026-12-09 23h53: "Por coluna", and only it, has three columns (it was 2 here).
            // P181 (3), owner 2026-12-16: duas colunas
            compare(inList("preferencesColumnFilterChoices", "columnFilterChoiceGrid").columns, 2);
            dialog.advancedCardChoices = before;
            showTab(0);
        }

        // Owner 2026-12-10 (P158 i): in the 800 px window the tab of the longest title,
        // "Filtros avancados", keeps visible room from both of its borders (it had the 4 px of
        // the tab padding): at least Theme.gap each side with the Windows letter.
        function test_longest_title_has_room_from_both_borders() {
            const tabs = named("preferencesTabs");
            Theme.fontSize = "normal";
            tryVerify(() => tabs.width > 0 && !isPolishScheduled(tabs), 5000);
            const tab = tabs.itemAt(dialog.roomiestTab);
            compare(tab.text, "Filtros avançados");
            const room = (tab.width - tab.contentItem.implicitWidth) / 2;
            if (Qt.platform.os === "windows")
                verify(room >= Theme.gap, "room " + room + " in a tab of " + tab.width);
            verify(!tab.contentItem.truncated || Qt.platform.os !== "windows", "cut in a tab of " + tab.width);
        }

        // Owner 2026-12-07 (questionnaire 3): the tabs reach the end of the bar, whole titles.
        // Since the seventh tab (2026-12-09, item 18) the bar needs more than the 800 px of the
        // offscreen screen: whole titles where the screen holds the bar, and a title cut with
        // "..." inside its own tab where it does not.
        function test_tabs_fill_the_bar() {
            const tabs = named("preferencesTabs");
            tryVerify(() => tabs.width > 0);
            const last = tabs.itemAt(tabs.count - 1);
            tryCompare(last, "x", tabs.availableWidth - last.width);
            verify(tabs.itemAt(0).width > tabs.itemAt(0).implicitWidth);
            // Owner 2026-12-10 (P158 i): the window is 800 px (was a bar of whole titles). Audit
            // 2026-12-10 (item 6): where the screen leaves the window its whole width, with the
            // Windows letter (the Linux DejaVu one is wider), every tab is as wide as its title and
            // no title is cut; "..." only where the screen caps the window or on other systems.
            const whole = dialog.width >= dialog.windowWidth && Qt.platform.os === "windows";
            for (let index = 0; index < tabs.count; ++index) {
                const tab = tabs.itemAt(index);
                if (whole) {
                    verify(tab.width >= tab.implicitWidth, tab.text + ": tab " + tab.width + ", title " + tab.implicitWidth);
                    verify(!tab.contentItem.truncated, tab.text + " cut in " + tab.width);
                } else {
                    verify(tab.contentItem.elide === Text.ElideRight && tab.contentItem.width <= tab.width, index);
                }
            }
        }

        // Owner 2026-12-07 (questionnaires 3 and 4): the split and the filters are in Aparencia;
        // the theme is chosen in its box only.
        function test_appearance_has_the_split_and_the_filters_and_one_theme_choice() {
            const split = named("preferencesMainLayout");
            compare(split.count, 4);
            compare(split.currentIndex, 1);
            split.activated(2);
            compare(uiStub.mainLayout, "b");
            // Owner 2026-12-09: "Filtros" is a box like the others (was a check box "Exibir").
            const filters = named("preferencesFiltersVisible");
            compare(filters.currentIndex, 0);
            compare(filters.currentText, "Exibir");
            filters.activated(1);
            verify(!uiStub.filtersVisible);
            compare(filters.currentText, "Ocultar");
            uiStub.mainLayout = "a";
            uiStub.filtersVisible = true;
            // "classico" is a theme of the list, never a label of this tab.
            verify(!descendants(dialog.contentItem).some(item => item.visible && item.text === "classico"));
        }

        function test_defaults_message_shows_under_the_buttons() {
            showTab(4);
            const shown = () => descendants(dialog.contentItem).some(item => item.visible && item.text === "Padrao salvo");
            flowStub.defaultsMessage = "Padrao salvo";
            tryVerify(shown);
            flowStub.defaultsMessage = "";
            tryVerify(() => !shown());
        }

        function test_restore_everything_asks_first() {
            // 7 since 2026-12-08: "Navegador do SAM" came in before "Padroes globais". 5 since
            // 2026-12-09: the global defaults are the bottom part of "Outros". 6 since 2026-12-09
            // noon: "Analises" (owner item 18) came in before "Outros".
            showTab(6);
            const button = named("preferencesRestoreEverything");
            const confirm = named("preferencesRestoreConfirm");
            tryVerify(() => button.visible && button.width > 0);
            button.clicked();
            tryVerify(() => confirm.opened);
            compare(flowStub.restoreCount, 0);
            // Anchored under the button and inside the window.
            verify(confirm.x >= 0 && confirm.x + confirm.width <= dialog.width, "x " + confirm.x);
            verify(confirm.y >= 0 && confirm.y + confirm.height <= dialog.height, "y " + confirm.y);
            findChild(confirm, "preferencesRestoreCancel").clicked();
            tryVerify(() => !confirm.visible);
            compare(flowStub.restoreCount, 0);

            button.clicked();
            tryVerify(() => confirm.opened);
            findChild(confirm, "preferencesRestoreAccept").clicked();
            tryVerify(() => !confirm.visible);
            compare(flowStub.restoreCount, 1);
        }

        function test_import_from_file_passes_the_chosen_file() {
            const fileDialog = named("preferencesImportFromFileDialog");
            compare(fileDialog.nameFilters.length, 1);
            compare(fileDialog.nameFilters[0], "JSON (*.json)");
            fileDialog.accepted();
            compare(flowStub.importedFrom, [String(fileDialog.selectedFile)]);
        }

        // 2026-12-04 (P148 d): the order list opened on "Campos padrao" also with the compact
        // fields in use.
        function test_field_order_opens_on_the_kind_in_use() {
            const kind = named("preferencesFieldOrderKind");
            const list = named("preferencesFieldOrderList");
            uiStub.detailsCompactFields = true;
            compare(kind.currentIndex, 1);
            compare(list.compact, true);
            uiStub.detailsCompactFields = false;
            compare(kind.currentIndex, 0);
            compare(list.compact, false);
        }

        function test_field_order_switch_picks_the_compact_list() {
            const kind = named("preferencesFieldOrderKind");
            const list = named("preferencesFieldOrderList");
            compare(kind.count, 2);
            compare(kind.itemAt(0).text, "Campos padrão");
            compare(kind.itemAt(1).text, "Campos compactos");
            compare(list.compact, false);
            kind.currentIndex = 1;
            compare(list.compact, true);
            kind.currentIndex = 0;
            compare(list.compact, false);
            // The old button and its window are gone.
            verify(!descendants(dialog.contentItem).some(item => item.text === "Ordem dos campos..."));
        }

        function test_font_size_choice_writes_the_stored_value() {
            const combo = named("preferencesFontSize");
            compare(combo.displayText, "Normal");
            combo.activated(2);
            compare(uiStub.fontSize, "large");
            compare(combo.displayText, "Grande");
        }

        // Owner 2026-12-08 (questionnaire 11): the columns of the compact fields, automatic, 2 or
        // 3, only for the compact fields. Owner 2026-12-10 (P158 h, H3): one box "Campos" with
        // the standard fields and the three compact choices (was a switch and a box of columns
        // open only while the switch was on); the stored values stay.
        // P181 (4), owner rule 99 2026-12-16: shorter choice texts inside the box.
        function test_compact_columns_choice_writes_the_stored_value() {
            showTab(1);
            const combo = named("detailsFieldsCombo");
            uiStub.detailsCompactFields = false;
            uiStub.detailsCompactColumns = 0;
            compare(combo.count, 4);
            compare(combo.textAt(0), "Padrão");
            compare(combo.textAt(1), "Compacto (auto)");
            compare(combo.textAt(2), "Compacto (2 colunas)");
            compare(combo.textAt(3), "Compacto (3 colunas)");
            compare(combo.displayText, "Padrão");
            verify(combo.enabled);
            tryVerify(() => combo.width > 0);
            const width = combo.width;
            combo.activated(3);
            verify(uiStub.detailsCompactFields);
            compare(uiStub.detailsCompactColumns, 3);
            compare(combo.displayText, "Compacto (3 colunas)");
            combo.activated(2);
            compare(uiStub.detailsCompactColumns, 2);
            compare(combo.displayText, "Compacto (2 colunas)");
            // The box keeps its size on a new choice.
            compare(combo.width, width);
            combo.activated(1);
            compare(uiStub.detailsCompactColumns, 0);
            compare(combo.displayText, "Compacto (auto)");
            combo.activated(0);
            verify(!uiStub.detailsCompactFields);
            compare(combo.displayText, "Padrão");
            uiStub.detailsCompactFields = false;
        }

        // P150 (n): closing dropped the draft of the live search, while the Tabela tab edits the
        // tab in front; with a frozen tab in front its draft stayed pending.
        function test_closing_discards_the_columns_of_the_tab_in_front() {
            const front = columnFlowStub.discardCount;
            const live = liveColumnFlowStub.discardCount;
            dialog.close();
            tryVerify(() => !dialog.visible);
            compare(columnFlowStub.discardCount, front + 1);
            compare(liveColumnFlowStub.discardCount, live);
        }

        // Owner 2026-12-09 (rule 87, "Esc sai de qualquer caixa sem escolher nada"): Esc closes
        // the window as "Descartar" does.
        function test_escape_closes_the_window_and_discards() {
            tryVerify(() => dialog.active, 5000, "window active");
            const discards = columnFlowStub.discardCount;
            keyClick(Qt.Key_Escape);
            tryVerify(() => !dialog.visible, 5000, "window closed");
            compare(flowStub.calls, ["begin", "discard"]);
            compare(columnFlowStub.discardCount, discards + 1);
        }

        // Owner 2026-12-09 (rule 87): with a question or a list open, Esc closes only that one,
        // chooses nothing and leaves the window open.
        function test_escape_closes_an_open_question_or_list_first() {
            tryVerify(() => dialog.active, 5000, "window active");
            showTab(2);
            const restoreList = named("preferencesColumnsRestoreDefault");
            const listConfirm = named("preferencesColumnsRestoreConfirm");
            tryVerify(() => restoreList.visible && restoreList.width > 0, 5000, "list button");
            const resets = columnFlowStub.resetCount;
            // Opened as the user does, by a click: the question then holds the keyboard.
            mouseClick(restoreList);
            tryVerify(() => listConfirm.opened && listConfirm.activeFocus, 5000, "list question open");
            keyClick(Qt.Key_Escape);
            tryVerify(() => !listConfirm.visible, 5000, "list question closed by Esc");
            compare(columnFlowStub.resetCount, resets);
            verify(dialog.visible);

            showTab(6);
            const restoreAll = named("preferencesRestoreEverything");
            const allConfirm = named("preferencesRestoreConfirm");
            // 2026-12-18 (P191): the tab is placed in the page stack a moment after it shows (the
            // button moves from y 74 to 225 in the window, also before P191); with the taller Outros
            // tab the click came before that. Click once the page stack and the tab are laid out.
            const otherTab = named("preferencesOtherTab");
            tryVerify(() => restoreAll.visible && restoreAll.width > 0 && !isPolishScheduled(otherTab.parent) && !isPolishScheduled(otherTab.children[0]) && !isPolishScheduled(restoreAll.parent), 5000, "restore everything button");
            mouseClick(restoreAll);
            tryVerify(() => allConfirm.opened && allConfirm.activeFocus, 5000, "restore everything question open");
            keyClick(Qt.Key_Escape);
            tryVerify(() => !allConfirm.visible, 5000, "restore everything question closed by Esc");
            compare(flowStub.restoreCount, 0);
            verify(dialog.visible);

            showTab(0);
            const split = named("preferencesMainLayout");
            tryVerify(() => split.visible && split.width > 0, 5000, "split box");
            const index = split.currentIndex;
            mouseClick(split);
            tryVerify(() => split.popup.opened, 5000, "split list open");
            keyClick(Qt.Key_Escape);
            tryVerify(() => !split.popup.visible, 5000, "split list closed by Esc");
            compare(split.currentIndex, index);
            verify(dialog.visible);
            compare(flowStub.calls, ["begin"]);
        }

        function test_every_opening_centers_on_the_main_window_screen() {
            const area = workflowsStub.area;
            const centeredX = area.x + Math.round((area.width - dialog.width) / 2);
            const centeredY = area.y + Math.round((area.height - dialog.height) / 2);
            verify(workflowsStub.askedWindow === mainWindow);
            tryCompare(dialog, "x", centeredX);
            tryCompare(dialog, "y", centeredY);

            dialog.x = centeredX + 40;
            dialog.y = centeredY + 30;
            tryCompare(dialog, "x", centeredX + 40);
            tryCompare(dialog, "y", centeredY + 30);
            dialog.close();
            tryVerify(() => !dialog.visible);
            dialog.open();
            tryVerify(() => dialog.visible);
            tryCompare(dialog, "x", centeredX);
            tryCompare(dialog, "y", centeredY);
        }

        // P181 (3), owner 2026-12-16: both filter lists in Preferencias are orderable with the
        // Tabela row height, no separator lines, up/down arrows calling move by key (hidden rows
        // included), and "Restaurar padrao" behind RestoreListConfirm.
        function test_filter_lists_orderable_arrows_restore_and_no_row_lines() {
            const beforeCards = dialog.advancedCardChoices;
            const beforeColumns = dialog.columnFilterChoices;
            const beforeCardOrder = uiStub.advancedFilterCardOrder;
            const beforeColumnOrder = uiStub.columnFilterOrder;
            const beforeHiddenCards = uiStub.advancedFilterHiddenCards;
            try {
                dialog.advancedCardChoices = [
                    {
                        "key": "c0",
                        "label": "Cartão 0"
                    },
                    {
                        "key": "c1",
                        "label": "Cartão 1"
                    },
                    {
                        "key": "c2",
                        "label": "Cartão 2"
                    }
                ];
                dialog.columnFilterChoices = [
                    {
                        "key": "f0",
                        "label": "Coluna 0"
                    },
                    {
                        "key": "f1",
                        "label": "Coluna 1"
                    },
                    {
                        "key": "f2",
                        "label": "Coluna 2"
                    }
                ];
                uiStub.advancedFilterCardOrder = ["c0", "c1", "c2"];
                uiStub.columnFilterOrder = ["f0", "f1", "f2"];
                // Hidden entry stays movable because the order includes every card.
                uiStub.advancedFilterHiddenCards = ["c1"];
                uiStub.advancedFilterMoveCalls = [];
                uiStub.columnFilterMoveCalls = [];

                showTab(3);
                const kind = named("preferencesFilterKind");
                const inList = (listName, objectName) => descendants(named(listName)).find(item => item.objectName === objectName);

                kind.currentIndex = 1;
                tryVerify(() => inList("preferencesAdvancedCardChoices", "advancedCardChoice-c2") !== undefined, 5000);
                const row0 = inList("preferencesAdvancedCardChoices", "advancedCardChoice-c0");
                const row1 = inList("preferencesAdvancedCardChoices", "advancedCardChoice-c1");
                const row2 = inList("preferencesAdvancedCardChoices", "advancedCardChoice-c2");
                tryVerify(() => row0.visible && row1.visible && row2.visible, 5000);
                compare(row0.height, Theme.listRowHeight);
                compare(row1.height, Theme.listRowHeight);
                compare(findChild(row0, "columnRowLine"), null);
                compare(findChild(row0, "fieldOrderRowLine"), null);
                verify(!inList("preferencesAdvancedCardChoices", "advancedCardUpButton-c0").enabled);
                verify(!inList("preferencesAdvancedCardChoices", "advancedCardDownButton-c2").enabled);
                const up1 = inList("preferencesAdvancedCardChoices", "advancedCardUpButton-c1");
                verify(up1.enabled);
                up1.clicked();
                compare(uiStub.advancedFilterMoveCalls, ["c1->c0"]);

                const advRestore = named("advancedCardRestoreDefaultButton");
                const advConfirm = named("advancedCardRestoreDefaultConfirm");
                const advResets = uiStub.advancedFilterResetCount;
                advRestore.clicked();
                tryVerify(() => advConfirm.opened, 5000);
                compare(uiStub.advancedFilterResetCount, advResets);
                findChild(advConfirm, "restoreListCancel").clicked();
                tryVerify(() => !advConfirm.visible, 5000);
                compare(uiStub.advancedFilterResetCount, advResets);
                advRestore.clicked();
                tryVerify(() => advConfirm.opened, 5000);
                findChild(advConfirm, "restoreListAccept").clicked();
                tryVerify(() => !advConfirm.visible, 5000);
                compare(uiStub.advancedFilterResetCount, advResets + 1);

                kind.currentIndex = 0;
                tryVerify(() => inList("preferencesColumnFilterChoices", "columnFilterChoice-f2") !== undefined, 5000);
                const colRow0 = inList("preferencesColumnFilterChoices", "columnFilterChoice-f0");
                const colUp1 = inList("preferencesColumnFilterChoices", "columnFilterUpButton-f1");
                tryVerify(() => colRow0.visible && colUp1.visible, 5000);
                compare(colRow0.height, Theme.listRowHeight);
                compare(findChild(colRow0, "columnRowLine"), null);
                colUp1.clicked();
                compare(uiStub.columnFilterMoveCalls, ["f1->f0"]);

                const colRestore = named("columnFilterRestoreDefaultButton");
                const colConfirm = named("columnFilterRestoreDefaultConfirm");
                const colResets = uiStub.columnFilterResetCount;
                colRestore.clicked();
                tryVerify(() => colConfirm.opened, 5000);
                compare(uiStub.columnFilterResetCount, colResets);
                findChild(colConfirm, "restoreListAccept").clicked();
                tryVerify(() => !colConfirm.visible, 5000);
                compare(uiStub.columnFilterResetCount, colResets + 1);
            } finally {
                dialog.advancedCardChoices = beforeCards;
                dialog.columnFilterChoices = beforeColumns;
                uiStub.advancedFilterCardOrder = beforeCardOrder;
                uiStub.columnFilterOrder = beforeColumnOrder;
                uiStub.advancedFilterHiddenCards = beforeHiddenCards;
                named("preferencesFilterKind").currentIndex = 1;
                showTab(0);
            }
        }

        // P181 (2), owner 2026-12-16: in Tabela the column filter field sits on the left and
        // "Linhas por pagina" + reduced spin box sit on the right of the same row, with at least
        // Theme.gap between them and both inside the tab; ColumnSelectorPopup keeps no trailing
        // item on the right of its filter field.
        function test_table_top_row_places_filter_left_and_page_size_right() {
            const savedFontSize = Theme.fontSize;
            const tabs = named("preferencesTabs");
            showTab(2);
            const tab = named("preferencesTableTab");
            const filterField = named("columnFilterField");
            const pageSizeLabel = named("preferencesPageSizeLabel");
            const pageSize = named("preferencesPageSize");
            try {
                for (const size of ["small", "normal", "large", "larger"]) {
                    Theme.fontSize = size;
                    const wanted = Math.round(800 * Math.max(1, Theme.fontScale));
                    tryVerify(() => dialog.width === expectedWidth(wanted) && dialog.contentItem.width === dialog.width && !isPolishScheduled(tabs), 5000, size + " window");
                    tryVerify(() => filterField.visible && pageSize.visible && filterField.width > 0 && pageSize.width > 0 && Math.abs(filterField.parent.width - (tab.width - 2 * Theme.cardPadding)) <= 0.5 && !isPolishScheduled(tab) && !isPolishScheduled(filterField.parent.parent) && !isPolishScheduled(filterField.parent) && !isPolishScheduled(pageSize.parent), 5000, size + " table row");

                    const filterTop = filterField.mapToItem(tab, 0, 0).y;
                    const pageSizeTop = pageSize.mapToItem(tab, 0, 0).y;
                    verify(Math.abs(filterTop - pageSizeTop) <= 1, size + ": filter y " + filterTop + ", pageSize y " + pageSizeTop);

                    const filterLeft = filterField.mapToItem(tab, 0, 0).x;
                    const filterRight = filterField.mapToItem(tab, filterField.width, 0).x;
                    const labelLeft = pageSizeLabel.mapToItem(tab, 0, 0).x;
                    const labelRight = pageSizeLabel.mapToItem(tab, pageSizeLabel.width, 0).x;
                    const pageSizeLeft = pageSize.mapToItem(tab, 0, 0).x;
                    const pageSizeRight = pageSize.mapToItem(tab, pageSize.width, 0).x;

                    verify(labelLeft - filterRight >= Theme.gap, size + ": gap between filter and label " + (labelLeft - filterRight));
                    verify(pageSizeLeft - labelRight >= Theme.gap, size + ": gap between label and spin box " + (pageSizeLeft - labelRight));
                    verify(pageSizeLeft - filterRight >= Theme.gap, size + ": spin box left " + pageSizeLeft + ", filter right " + filterRight);
                    verify(filterLeft >= Theme.cardPadding - 0.5, size + ": filter left " + filterLeft);
                    verify(pageSizeRight <= tab.width - Theme.cardPadding + 0.5, size + ": pageSize right " + pageSizeRight + " > " + (tab.width - Theme.cardPadding));
                    verify(pageSize.width < Theme.settingsNumberWidth, size + ": spin box width " + pageSize.width + " not reduced below " + Theme.settingsNumberWidth);
                    verify(pageSize.width >= pageSize.implicitWidth, size + ": spin box width " + pageSize.width + " narrower than implicit " + pageSize.implicitWidth);
                    compare(pageSizeLabel.lineCount, 1, size + ": label wrapped");
                    verify(!pageSizeLabel.truncated, size + ": label truncated");
                }
            } finally {
                Theme.fontSize = savedFontSize;
                tryVerify(() => dialog.width === expectedWidth(800) && dialog.contentItem.width === dialog.width && !isPolishScheduled(tabs), 5000);
                showTab(0);
            }

            dialog.close();
            tryVerify(() => !dialog.visible, 5000);
            const popup = createTemporaryObject(columnSelectorComponent, scene, {
                "viewModel": viewModelStub,
                "columnFlow": columnFlowStub,
                "transientParent": mainWindow
            });
            verify(popup !== null);
            try {
                popup.open();
                tryVerify(() => popup.visible, 5000, "column selector popup visible");
                const popupList = findChild(popup, "columnSelectorList");
                const popupFilter = findChild(popup, "columnFilterField");
                const popupLoader = findChild(popup, "columnFilterTrailingLoader");
                verify(popupList !== null && popupFilter !== null && popupLoader !== null);
                tryVerify(() => popupFilter.visible && popupFilter.width > 0 && !isPolishScheduled(popupFilter.parent), 5000, "popup filter laid out");
                compare(popupList.filterTrailing, null);
                verify(!popupLoader.active && !popupLoader.visible && popupLoader.item === null);
                compare(popupFilter.parent.children.filter(child => child.visible).length, 1);
                compare(popupFilter.mapToItem(popupList, popupFilter.width, 0).x, popupList.width);
            } finally {
                popup.close();
                tryVerify(() => !popup.visible, 5000);
            }
        }

        // Owner 2026-12-17/18 (P191): "Resolucao de problemas" in Preferencias > Outros holds four
        // shared-width action buttons, tooltips for help, no "Contar" entry, and fits all font sizes.
        function test_troubleshooting_part_has_four_shared_width_buttons_and_no_contar() {
            const savedFontSize = Theme.fontSize;
            const tabs = named("preferencesTabs");
            showTab(6);
            const tab = named("preferencesOtherTab");
            const title = named("preferencesTroubleshootingTitle");
            const expectedButtons = [["preferencesReplaceDerivations", "Substituir relações..."], ["preferencesRescanFull", "Reimportar tudo..."], ["preferencesCompactDatabase", "Compactar banco..."], ["preferencesCheckWriteLock", "Verificar trava do banco"]];
            const buttons = expectedButtons.map(entry => named(entry[0]));
            try {
                tryVerify(() => title.visible && buttons.every(button => button.visible && button.width > 0) && !isPolishScheduled(buttons[0].parent), 5000);
                compare(title.text, "Resolução de problemas");
                verify(title.font.bold);
                compare(title.font.pixelSize, Theme.fontSizeBody);

                // The attached ToolTip is not readable through an item reference in JavaScript, so
                // only the texts are checked here.
                for (let index = 0; index < expectedButtons.length; ++index)
                    compare(buttons[index].text, expectedButtons[index][1]);

                // "Contar referencias orfas" stays only in the Importacao menu.
                const tabTexts = descendants(tab).filter(item => typeof item.text === "string").map(item => item.text);
                verify(!tabTexts.some(text => text.indexOf("Contar") >= 0), "Contar must not appear in Outros");

                // All four buttons disable while a workflow runs.
                workflowsStub.running = true;
                for (const button of buttons)
                    verify(!button.enabled, button.objectName + " should disable while running");
                workflowsStub.running = false;
                for (const button of buttons)
                    verify(button.enabled, button.objectName + " should re-enable when idle");

                // Replacement FileDialog allows only the SAM relation report filter.
                const replaceFileDialog = named("preferencesReplaceDerivationsFileDialog");
                compare(replaceFileDialog.fileMode, FileDialog.OpenFiles);
                compare(replaceFileDialog.nameFilters.length, 1);
                compare(replaceFileDialog.nameFilters[0], "Relatório de relações do SAM (SSAs Derivadas e Relacionadas*.xlsx)");

                for (const size of ["small", "normal", "large", "larger"]) {
                    Theme.fontSize = size;
                    const wanted = Math.round(800 * Math.max(1, Theme.fontScale));
                    tryVerify(() => {
                        const expectedShared = Math.ceil(Math.max(...buttons.map(button => button.implicitWidth)));
                        return dialog.width === expectedWidth(wanted) && dialog.contentItem.width === dialog.width && !isPolishScheduled(tabs) && !isPolishScheduled(buttons[0].parent) && buttons.every(button => button.width === expectedShared);
                    }, 5000, size);
                    const sharedWidth = Math.ceil(Math.max(...buttons.map(button => button.implicitWidth)));
                    for (const button of buttons) {
                        compare(button.width, sharedWidth, size + " " + button.objectName);
                        verify(!button.contentItem.truncated, size + " truncated " + button.objectName);
                        const right = button.mapToItem(tab, button.width, 0).x;
                        verify(right <= tab.width - Theme.cardPadding + 0.5, size + " " + button.objectName + " right " + right + " > " + (tab.width - Theme.cardPadding));
                    }
                }
            } finally {
                Theme.fontSize = savedFontSize;
                workflowsStub.running = false;
                tryVerify(() => dialog.width === expectedWidth(800) && dialog.contentItem.width === dialog.width && !isPolishScheduled(tabs), 5000);
                showTab(0);
            }
        }

        // External review 2026-12-28: a change of tab while the preview ran dropped the files and
        // the answer without a word.
        function test_replace_question_comes_up_over_another_tab() {
            showTab(6);
            const tab = named("preferencesOtherTab");
            const confirm = named("preferencesReplaceDerivationsConfirm");
            tryVerify(() => tab.visible && tab.width > 0);
            tab.requestDerivationsReplacementPreview(["file:///tmp/relations.xlsx"]);
            showTab(0);
            tryVerify(() => !tab.visible);
            workflowsStub.derivationsReplacementPreviewed(1, 1, 1, [], 0, []);
            tryVerify(() => confirm.opened);
            findChild(confirm, "preferencesReplaceDerivationsCancel").clicked();
            tryVerify(() => !confirm.visible);
            compare(tab.pendingReplacementFiles.length, 0);
        }

        // External review 2026-12-28: "Restaurar tudo?" waited, still open, for the next opening.
        function test_closing_the_window_closes_the_restore_everything_question() {
            showTab(6);
            const confirm = named("preferencesRestoreConfirm");
            const button = named("preferencesRestoreEverything");
            tryVerify(() => button.visible && button.width > 0);
            button.clicked();
            tryVerify(() => confirm.opened);
            dialog.close();
            tryVerify(() => !dialog.visible);
            dialog.open();
            tryVerify(() => dialog.visible);
            showTab(6);
            wait(50);
            verify(!confirm.visible);
            compare(flowStub.restoreCount, 0);
        }

        // Owner 2026-12-17/18 (P191): previewReplaceDerivations opens the confirmation with counts,
        // removed-by-type rows in order, 20 scrolling pair rows (numbers only), "e mais N" and retired
        // report notice; Cancelar calls nothing, Substituir calls replaceDerivations with the same files.
        function test_replace_derivations_preview_confirmation_accept_and_cancel() {
            showTab(6);
            const tab = named("preferencesOtherTab");
            const confirm = named("preferencesReplaceDerivationsConfirm");
            const selectedFiles = ["file:///tmp/SSAs Derivadas e Relacionadas - 2026.xlsx"];
            const samplePairs = [];
            for (let index = 0; index < 20; ++index) {
                samplePairs.push({
                    "parent": String(202600001 + index),
                    "child": String(202600101 + index)
                });
            }
            const byType = [
                {
                    "type": "Derivada da",
                    "count": 20
                },
                {
                    "type": "Complementa a",
                    "count": 4
                },
                {
                    "type": "Sem tipo",
                    "count": 1
                }
            ];
            workflowsStub.nextReplacementPreview = {
                "kept": 4978,
                "added": 12,
                "removed": 25,
                "removedSample": samplePairs,
                "reportsRetired": 2,
                "removedByType": byType
            };

            try {
                tryVerify(() => tab.visible && tab.width > 0, 5000);
                tab.requestDerivationsReplacementPreview(selectedFiles);
                compare(workflowsStub.previewReplaceCalls.length, 1);
                compare(workflowsStub.previewReplaceCalls[0], selectedFiles);

                tryVerify(() => confirm.opened && confirm.width > 0 && confirm.height > 0 && !isPolishScheduled(confirm.contentItem), 5000);
                verify(confirm.x >= 0 && confirm.x + confirm.width <= dialog.width, "x " + confirm.x + " w " + confirm.width + " in " + dialog.width);
                verify(confirm.y >= 0 && confirm.y + confirm.height <= dialog.height, "y " + confirm.y + " h " + confirm.height + " in " + dialog.height);

                compare(findChild(confirm, "replaceDerivationsTitle").text, "Substituir relações?");
                compare(findChild(confirm, "replaceDerivationsRemovedLine").text, "Saem 25");
                compare(findChild(confirm, "replaceDerivationsAddedLine").text, "Entram 12");
                compare(findChild(confirm, "replaceDerivationsKeptLine").text, "Ficam 4.978");

                const byTypeHeading = findChild(confirm, "replaceDerivationsByTypeHeading");
                verify(byTypeHeading !== null && byTypeHeading.visible);
                compare(byTypeHeading.text, "Saem por tipo");
                const typeRows = descendants(confirm.contentItem).filter(item => item.objectName === "replaceDerivationsTypeRow");
                compare(typeRows.length, 3);
                compare(findChild(typeRows[0], "replaceDerivationsTypeName").text, "Derivada da");
                compare(findChild(typeRows[0], "replaceDerivationsTypeCount").text, "20");
                compare(findChild(typeRows[1], "replaceDerivationsTypeName").text, "Complementa a");
                compare(findChild(typeRows[1], "replaceDerivationsTypeCount").text, "4");
                compare(findChild(typeRows[2], "replaceDerivationsTypeName").text, "Sem tipo");
                compare(findChild(typeRows[2], "replaceDerivationsTypeCount").text, "1");

                compare(findChild(confirm, "replaceDerivationsParentHeader").text, "SSA mãe");
                compare(findChild(confirm, "replaceDerivationsChildHeader").text, "SSA filha");
                const pairRows = descendants(confirm.contentItem).filter(item => item.objectName === "replaceDerivationsPairRow");
                compare(pairRows.length, 20);
                for (let index = 0; index < 20; ++index) {
                    const parentText = findChild(pairRows[index], "replaceDerivationsPairParent").text;
                    const childText = findChild(pairRows[index], "replaceDerivationsPairChild").text;
                    compare(parentText, samplePairs[index].parent);
                    compare(childText, samplePairs[index].child);
                    verify(parentText.indexOf("->") < 0 && parentText.indexOf("\u2192") < 0);
                    verify(childText.indexOf("->") < 0 && childText.indexOf("\u2192") < 0);
                }
                const flickable = findChild(confirm, "replaceDerivationsPairsFlickable");
                tryVerify(() => flickable !== null && flickable.clip && flickable.height > 0 && flickable.contentHeight > flickable.height, 5000);

                const morePairs = findChild(confirm, "replaceDerivationsMorePairs");
                verify(morePairs !== null && morePairs.visible);
                compare(morePairs.text, "e mais 5");

                const retired = findChild(confirm, "replaceDerivationsReportsRetired");
                verify(retired !== null && retired.visible);
                verify(retired.text.indexOf("2 relatórios antigos") >= 0, retired.text);
                verify(retired.text.indexOf("docs_entrada\\derivadas\\substituidos") >= 0, retired.text);

                const cancelButton = findChild(confirm, "preferencesReplaceDerivationsCancel");
                const acceptButton = findChild(confirm, "preferencesReplaceDerivationsAccept");
                verify(cancelButton !== null && acceptButton !== null);
                compare(cancelButton.text, "Cancelar");
                compare(acceptButton.text, "Substituir");
                verify(acceptButton.danger);
                compare(cancelButton.width, acceptButton.width);

                // Cancelar closes and forgets the files without calling replaceDerivations.
                cancelButton.clicked();
                tryVerify(() => !confirm.visible, 5000);
                compare(workflowsStub.replaceDerivationsCalls.length, 0);

                // Accepting calls replaceDerivations with the exact same selected files.
                tab.requestDerivationsReplacementPreview(selectedFiles);
                tryVerify(() => confirm.opened, 5000);
                acceptButton.clicked();
                tryVerify(() => !confirm.visible, 5000);
                compare(workflowsStub.replaceDerivationsCalls.length, 1);
                compare(workflowsStub.replaceDerivationsCalls[0], selectedFiles);

                // With zero removed and zero retired reports, optional sections stay hidden.
                workflowsStub.nextReplacementPreview = {
                    "kept": 10,
                    "added": 3,
                    "removed": 0,
                    "removedSample": [],
                    "reportsRetired": 0,
                    "removedByType": []
                };
                tab.requestDerivationsReplacementPreview(selectedFiles);
                tryVerify(() => confirm.opened, 5000);
                compare(findChild(confirm, "replaceDerivationsRemovedLine").text, "Saem 0");
                compare(findChild(confirm, "replaceDerivationsAddedLine").text, "Entram 3");
                compare(findChild(confirm, "replaceDerivationsKeptLine").text, "Ficam 10");
                verify(!findChild(confirm, "replaceDerivationsByTypeSection").visible);
                verify(!findChild(confirm, "replaceDerivationsPairsSection").visible);
                verify(!findChild(confirm, "replaceDerivationsReportsRetired").visible);
                cancelButton.clicked();
                tryVerify(() => !confirm.visible, 5000);
                compare(workflowsStub.replaceDerivationsCalls.length, 1);
            } finally {
                if (confirm.opened)
                    confirm.close();
                showTab(0);
            }
        }

        // P206: a scroll bar is on screen only while its content does not fit; it faded for 0.65 s
        // over the content after that.
        function test_scroll_bars_show_only_when_needed() {
            showTab(5);
            const scroll = named("preferencesAnalyticsScroll");
            const bar = scroll.ScrollBar.vertical;
            tryVerify(() => scroll.visible && scroll.height > 0 && scroll.contentHeight > 0);
            for (const share of [0.5, 1.5]) {
                scroll.anchors.bottomMargin += scroll.height - scroll.contentHeight * share;
                tryCompare(bar, "visible", share < 1);
            }
            scroll.anchors.bottomMargin = undefined;

            showTab(6);
            const confirm = named("preferencesReplaceDerivationsConfirm");
            const pairs = findChild(confirm, "replaceDerivationsPairsFlickable");
            tryVerify(() => named("preferencesOtherTab").visible && named("preferencesOtherTab").width > 0, 5000);
            for (const count of [20, 1]) {
                const sample = [];
                for (let index = 0; index < count; ++index)
                    sample.push({
                        "parent": String(202600001 + index),
                        "child": String(202600101 + index)
                    });
                workflowsStub.nextReplacementPreview = {
                    "kept": 1,
                    "added": 1,
                    "removed": count,
                    "removedSample": sample,
                    "reportsRetired": 0,
                    "removedByType": []
                };
                named("preferencesOtherTab").requestDerivationsReplacementPreview(["file:///tmp/a.xlsx"]);
                tryVerify(() => confirm.opened && !isPolishScheduled(confirm.contentItem), 5000);
                tryCompare(pairs.ScrollBar.vertical, "visible", count === 20);
                confirm.reject();
                tryVerify(() => !confirm.visible, 5000);
            }
            showTab(0);
        }

        // Seen in the real window on 2026-12-26: the confirmation asked for by the preview took the
        // button as its host and opened 200 x 200, with its content outside its border.
        function test_replace_confirmation_of_the_preview_holds_its_content() {
            showTab(6);
            const confirm = named("preferencesReplaceDerivationsConfirm");
            workflowsStub.nextReplacementPreview = {
                "kept": 1,
                "added": 1,
                "removed": 20,
                "removedSample": Array.from({
                    "length": 20
                }, (_, index) => ({
                            "parent": String(202600001 + index),
                            "child": String(202600101 + index)
                        })),
                "reportsRetired": 0,
                "removedByType": ["Derivada da", "Complementa a", "Afeta a"].map(type => ({
                            "type": type,
                            "count": 5
                        }))
            };
            try {
                named("preferencesOtherTab").requestDerivationsReplacementPreview(["file:///tmp/a.xlsx"]);
                tryVerify(() => confirm.opened && !isPolishScheduled(confirm.contentItem), 5000);
                compare(confirm.width, confirm.preferredDialogWidth);
                tryVerify(() => confirm.contentItem.implicitHeight <= confirm.availableHeight + 1, 5000);
            } finally {
                confirm.reject();
                tryVerify(() => !confirm.visible, 5000);
                showTab(0);
            }
        }

        // Found on 2026-12-26: where the list of pairs has to shrink (low window, large font, many
        // relation types) the heights of the dialog and of the list chased each other forever.
        function test_replace_confirmation_settles_when_its_list_has_to_shrink() {
            const confirm = named("preferencesReplaceDerivationsConfirm");
            const pairs = findChild(confirm, "replaceDerivationsPairsFlickable");
            const host = createTemporaryQmlObject("import QtQuick; Item { width: 700 }", dialog.contentItem);
            const sample = [];
            for (let index = 0; index < 20; ++index)
                sample.push({
                    "parent": String(202600001 + index),
                    "child": String(202600101 + index)
                });
            const types = ["Derivada da", "Complementa a", "Afeta a", "Sem tipo"].map(type => ({
                        "type": type,
                        "count": 5
                    }));
            const wholeList = confirm.maxVisiblePairRows * confirm.pairRowHeight;
            const settles = shown => {
                tryVerify(() => confirm.opened && !isPolishScheduled(confirm.contentItem), 5000);
                verify(confirm.height <= host.height - 2 * Theme.popupMargin, host.height + " " + confirm.height);
                tryVerify(() => Math.abs(confirm.contentItem.implicitHeight - confirm.availableHeight) <= 1, 5000, shown);
            };
            try {
                host.height = 420;
                confirm.openPreview(host, null, 1, 1, 20, sample, 0, types);
                settles("opened in a low window");
                verify(pairs.height >= confirm.pairRowHeight && pairs.height < wholeList);
                host.height = 900;
                tryCompare(pairs, "height", wholeList);
                settles("the window grew");
                host.height = 420;
                tryVerify(() => pairs.height < wholeList);
                settles("the window shrank");
                confirm.openPreview(host, null, 1, 1, 0, [], 0, []);
                tryVerify(() => !findChild(confirm, "replaceDerivationsPairsSection").visible);
                settles("no list");
            } finally {
                confirm.reject();
                tryVerify(() => !confirm.visible, 5000);
            }
        }

        // Owner 2026-12-17/18 (P191): lock check calls checkWriteLock once with no confirmation;
        // Reimportar tudo and Compactar banco confirm before calling rescanFull and compactDatabase.
        function test_troubleshooting_rescan_compact_and_check_write_lock() {
            showTab(6);
            const lockButton = named("preferencesCheckWriteLock");
            const rescanButton = named("preferencesRescanFull");
            const rescanConfirm = named("preferencesRescanFullConfirmDialog");
            const compactButton = named("preferencesCompactDatabase");
            const compactConfirm = named("preferencesCompactDatabaseConfirmDialog");
            try {
                tryVerify(() => lockButton.visible && lockButton.width > 0, 5000);

                lockButton.clicked();
                compare(workflowsStub.checkWriteLockCount, 1);
                verify(!rescanConfirm.visible && !compactConfirm.visible);

                rescanButton.clicked();
                tryVerify(() => rescanConfirm.opened, 5000);
                compare(workflowsStub.rescanFullCount, 0);
                findChild(rescanConfirm, "preferencesRescanFullConfirmCancel").clicked();
                tryVerify(() => !rescanConfirm.visible, 5000);
                compare(workflowsStub.rescanFullCount, 0);

                rescanButton.clicked();
                tryVerify(() => rescanConfirm.opened, 5000);
                findChild(rescanConfirm, "preferencesRescanFullConfirmAccept").clicked();
                tryVerify(() => !rescanConfirm.visible, 5000);
                compare(workflowsStub.rescanFullCount, 1);

                compactButton.clicked();
                tryVerify(() => compactConfirm.opened, 5000);
                compare(workflowsStub.compactDatabaseCount, 0);
                findChild(compactConfirm, "preferencesCompactDatabaseConfirmCancel").clicked();
                tryVerify(() => !compactConfirm.visible, 5000);
                compare(workflowsStub.compactDatabaseCount, 0);

                compactButton.clicked();
                tryVerify(() => compactConfirm.opened, 5000);
                findChild(compactConfirm, "preferencesCompactDatabaseConfirmAccept").clicked();
                tryVerify(() => !compactConfirm.visible, 5000);
                compare(workflowsStub.compactDatabaseCount, 1);
            } finally {
                if (rescanConfirm.opened)
                    rescanConfirm.close();
                if (compactConfirm.opened)
                    compactConfirm.close();
                showTab(0);
            }
        }
    }
}
