// Qt Quick Test of the Preferences window (owner 2026-12-03, lot P1, items A22-A34): the seven
// tabs, the default buttons of each section, the global restore behind a confirmation, the field
// order of the standard and the compact fields in the Detalhes tab, the font size choice, and
// every opening centered on the work area of the main window's screen.
import QtQuick
import QtTest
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
        property bool detailsVisible: true
        property bool detailsRelationsShown: true
        property bool detailsRelationsBelow: false
        property bool detailsCompactFields: false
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
        property var detailsCompactFieldOrder: compactFieldOrderStub
        function setAdvancedFilterCardShown(key, shown) {
        }
        function showAllAdvancedFilterCards() {
        }
    }

    // Records each call of the default buttons as "<kind>:<section>".
    QtObject {
        id: flowStub
        signal userDefaultsChanged
        property var savedSections: ({})
        property var calls: []
        property int restoreCount: 0
        property var importedFrom: []
        property string defaultsMessage: ""
        function saveSectionAsUserDefault(section) {
            calls = calls.concat(["save:" + section]);
        }
        function restoreSectionUserDefault(section) {
            calls = calls.concat(["user:" + section]);
        }
        function restoreSectionFactoryDefault(section) {
            calls = calls.concat(["factory:" + section]);
        }
        function hasUserDefault(section) {
            return savedSections[section] === true;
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
        function applyColumnSettings() {
        }
        function discardColumnSettings() {
            discardCount += 1;
        }
        function resetColumnSettings() {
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
        function availableWindowGeometry(window) {
            askedWindow = window;
            return area;
        }
        function refreshSamNow() {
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

        function init() {
            flowStub.calls = [];
            flowStub.restoreCount = 0;
            flowStub.importedFrom = [];
            flowStub.savedSections = ({});
            flowStub.userDefaultsChanged();
            uiStub.fontSize = "normal";
            dialog.open();
            tryVerify(() => dialog.visible);
        }

        function cleanup() {
            dialog.close();
            tryVerify(() => !dialog.visible);
        }

        function test_seven_tabs_in_order() {
            const tabs = named("preferencesTabs");
            let titles = [];
            for (let index = 0; index < tabs.count; ++index)
                titles.push(tabs.itemAt(index).text);
            compare(titles, ["Aparencia", "Detalhes", "Tabela", "Filtros avancados", "Importar planilhas", "Atualizacao SAM", "Padroes globais"]);
        }

        function test_advanced_filters_sentence_is_gone() {
            const texts = descendants(dialog.contentItem).filter(item => typeof item.text === "string").map(item => item.text);
            verify(texts.indexOf("Aparencia") >= 0);
            verify(!texts.some(text => text.indexOf("o mesmo que o botao Campos") >= 0));
        }

        function test_advanced_filters_mark_every_card_with_a_check_box() {
            showTab(3);
            const list = named("preferencesAdvancedCardChoices");
            compare(list.allAsCheckBox, true);
            tryVerify(() => list.visible && list.height > 0);
            verify(!descendants(list).some(item => item.visible && item.text === "Mostrar todos"));
        }

        function test_each_section_row_calls_its_own_section() {
            let expected = [];
            for (const section of sections) {
                for (const kind of ["Save", "User", "Factory"])
                    named(section + "Defaults" + kind).clicked();
                expected = expected.concat(["save:" + section, "user:" + section, "factory:" + section]);
            }
            compare(flowStub.calls, expected);
        }

        function test_user_default_button_follows_the_saved_default() {
            for (const section of sections)
                verify(!named(section + "DefaultsUser").enabled, section);
            flowStub.savedSections = {
                "details": true
            };
            flowStub.userDefaultsChanged();
            for (const section of sections)
                compare(named(section + "DefaultsUser").enabled, section === "details", section);
            flowStub.savedSections = ({});
            flowStub.userDefaultsChanged();
            verify(!named("detailsDefaultsUser").enabled);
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
            compare(kind.itemAt(0).text, "Campos padrao");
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
    }
}
