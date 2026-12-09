// Qt Quick Test of the look of the Preferences window (review 2026-12-08, defects measured in
// pixels, F2-13 to F2-16, F2-22, N07, N08 and N11): the tabs and sub-tabs are the standard tabs
// (Claude reading of owner rule 2026-12-08, questionnaire item 10, asked for the Analyses window;
// applying it to Preferences is a Claude choice, not asked to the owner), the field and column
// lists draw one soft line between rows and end on a whole row, the field rows take the whole
// width, the number boxes take the theme width, and the import defaults use the format of their
// boxes.
import QtQuick
import QtQuick.Controls
import QtTest
import SsaConsultaRapida
import "../components" as Components

Item {
    id: scene
    width: 200
    height: 120

    // Enough rows for every list to scroll; the last two fields are outside the order (gray).
    ListModel {
        id: fieldOrderStub
        property int orderedCount: 18
    }

    ListModel {
        id: compactFieldOrderStub
        property int orderedCount: 18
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
        property var columnFilterHiddenColumns: []
        property var detailsFieldOrder: fieldOrderStub
        property var detailsCompactFieldOrder: compactFieldOrderStub
        property string samPageMode: "theme"
        property int samZoomPercent: 100
        property int samColumnWidth: 0
        readonly property int samMinimumZoomPercent: 25
        readonly property int samMaximumZoomPercent: 500
        readonly property int samMinimumColumnWidth: 480
        readonly property int samMaximumColumnWidth: 3840
        function setAdvancedFilterCardShown(key, shown) {
        }
        function showAllAdvancedFilterCards() {
        }
        function setColumnFilterShown(key, shown) {
        }
        function showAllColumnFilters() {
        }
        function setDetailsFieldShown(key, shown) {
        }
        function setDetailsCompactFieldShown(key, shown) {
        }
        function showAllDetailsFields() {
        }
        function showAllDetailsCompactFields() {
        }
        function includeDetailsField(index) {
        }
        function moveDetailsField(from, to) {
        }
        function resetDetailsFieldOrder() {
        }
        function includeDetailsCompactField(index) {
        }
        function moveDetailsCompactField(from, to) {
        }
        function resetDetailsCompactFieldOrder() {
        }
    }

    QtObject {
        id: flowStub
        signal userDefaultsChanged
        property string defaultsMessage: ""
        function hasAnyUserDefault() {
            return false;
        }
        function saveAllAsUserDefault() {
        }
        function restoreAllUserDefaults() {
        }
        function beginOptionsEdit() {
        }
        function applyOptionsEdit() {
        }
        function discardOptionsEdit() {
        }
        function restoreEverything() {
        }
        function importFrom(fileUrl) {
        }
    }

    ListModel {
        id: columnsStub
        property int minColumnWidth: 40
        property int maxColumnWidth: 1000
        function setFilterText(text) {
        }
        function selectAll() {
        }
        function moveColumn(from, to) {
        }
        function setColumnVisibleByKey(key, shown) {
        }
        function setColumnWidth(key, width) {
        }
    }

    QtObject {
        id: columnFlowStub
        function applyColumnSettings() {
        }
        function discardColumnSettings() {
        }
        function resetColumnSettings() {
        }
    }

    // The import values are the defaults, so each box shows its default.
    QtObject {
        id: workflowsStub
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
            return Qt.rect(0, 0, 1600, 1000);
        }
        function refreshSamNow() {
        }
    }

    QtObject {
        id: viewModelStub
        property var ui: uiStub
        property var preferenceFlow: flowStub
        property var columns: columnsStub
        property var columnFlow: columnFlowStub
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
        name: "PreferencesLook"
        when: windowShown

        function named(name) {
            const found = findChild(dialog, name);
            verify(found !== null, name);
            return found;
        }

        function showTab(index) {
            named("preferencesTabs").currentIndex = index;
        }

        // The line under a tab bar is the theme border at the bottom of the bar, not the line of
        // the style, which follows the system palette.
        function verifyThemedBarLine(bar, name) {
            const lines = bar.background.children;
            compare(lines.length, 1, name);
            compare(lines[0].height, 1, name);
            compare(lines[0].y + 1, bar.height, name);
            compare(lines[0].width, bar.width, name);
            compare(String(lines[0].color), String(Theme.border), name);
        }

        // The rows of a list on screen now, top first (the delegates: the only children with an
        // index; the content item holds a plain item of the view as well).
        function rowsOnScreen(view) {
            return view.contentItem.children.filter(item => item.visible && item.index !== undefined && item.y + item.height > view.contentY + 1 && item.y < view.contentY + view.height - 1).sort((first, second) => first.y - second.y);
        }

        function initTestCase() {
            for (let index = 0; index < 20; ++index) {
                const row = {
                    "fieldKey": "field_" + index,
                    "fieldLabel": "Campo " + index,
                    "fieldOrdered": index < 18
                };
                fieldOrderStub.append(row);
                compactFieldOrderStub.append(row);
                columnsStub.append({
                    "columnKey": "column_" + index,
                    "columnLabel": "Coluna " + index,
                    "columnVisible": true,
                    "columnVisibilityChangeEnabled": true,
                    "columnWidth": 100
                });
            }
            dialog.open();
            tryVerify(() => dialog.visible);
        }

        function cleanupTestCase() {
            dialog.close();
        }

        // F2-13: the tabs were 21 px in a bar of 30 with a line of the system palette 8 px under
        // them; now each tab is as tall as the bar, with the face of the search and details tabs.
        function test_main_tabs_have_the_face_and_height_of_the_standard_tabs() {
            const tabs = named("preferencesTabs");
            showTab(2);
            tryVerify(() => tabs.width > 0 && !isPolishScheduled(tabs));
            compare(tabs.height, Theme.tabHeight);
            compare(tabs.spacing, Theme.tabSpacing);
            for (let index = 0; index < tabs.count; ++index) {
                const tab = tabs.itemAt(index);
                compare(tab.y, 0, tab.text);
                compare(tab.height, Theme.tabHeight, tab.text);
                // TabFace: active only on the tab in front, in the window color.
                compare(tab.background.active, index === 2, tab.text);
                compare(typeof tab.background.hot, "boolean", tab.text);
            }
            compare(String(tabs.itemAt(2).background.color), String(Theme.window));
            verifyThemedBarLine(tabs, "preferencesTabs");
            showTab(0);
        }

        // F2-14 and the sub-tabs of item 16: the browser tabs of the details panel, the one in
        // front checked from the start.
        function test_sub_tabs_are_the_browser_tabs_of_the_details_panel() {
            const bars = [[1, "preferencesFieldOrderKind", ["Campos padrao", "Campos compactos"], 0], [3, "preferencesFilterKind", ["Por coluna", "Avancados"], 1]];
            for (const [tabIndex, name, titles, current] of bars) {
                showTab(tabIndex);
                const bar = named(name);
                tryVerify(() => bar.visible && bar.width > 0 && !isPolishScheduled(bar), 5000, name);
                // Only a BrowserTabBar has titles.
                compare(bar.titles, titles, name);
                compare(bar.height, Theme.tabHeight, name);
                compare(bar.currentIndex, current, name);
                for (let index = 0; index < bar.count; ++index) {
                    const tab = bar.itemAt(index);
                    compare(tab.height, Theme.tabHeight, tab.text);
                    compare(tab.checked, index === current, tab.text);
                    compare(tab.background.active, index === current, tab.text);
                }
                verifyThemedBarLine(bar, name);
            }
            showTab(0);
        }

        // F2-15: one soft line between two rows (each row had a border of its own: 2 px between
        // rows and against the frame); the row at the top of the view has none, so no line meets
        // the frame, also at the end of the list.
        function test_list_rows_have_one_soft_line_between_them() {
            const lists = [[1, "detailsFieldOrderList", "fieldOrderRowLine"], [2, "columnConfigRows", "columnRowLine"]];
            for (const [tabIndex, viewName, lineName] of lists) {
                showTab(tabIndex);
                const view = named(viewName);
                tryVerify(() => view.visible && view.height > Theme.listRowHeight && view.count === 20, 5000, viewName);
                for (const atEnd of [false, true]) {
                    if (atEnd)
                        view.positionViewAtEnd();
                    else
                        view.positionViewAtBeginning();
                    const rows = rowsOnScreen(view);
                    verify(rows.length >= 2, viewName + " rows " + rows.length);
                    for (const row of rows) {
                        const line = findChild(row, lineName);
                        verify(line !== null, lineName + " in " + row + " at " + row.y);
                        const top = row.y - view.contentY;
                        if (top < 1) {
                            verify(!line.visible, viewName + " top row at " + top);
                            continue;
                        }
                        verify(line.visible, viewName + " row at " + top);
                        compare(line.y, 0, viewName);
                        compare(line.height, 1, viewName);
                        compare(line.width, row.width, viewName);
                        compare(String(line.color), String(Theme.borderSoft), viewName);
                    }
                }
                view.positionViewAtBeginning();
            }
            showTab(0);
        }

        // F2-16 and N08: the frame of each list takes only whole rows of the room it has, at any
        // window height; the rest of the room, less than a row, stays under it.
        function test_list_frames_end_on_a_whole_row() {
            const lists = [[1, "detailsFieldOrderFrame"], [2, "columnConfigFrame"]];
            const startHeight = dialog.height;
            for (const [tabIndex, frameName] of lists) {
                showTab(tabIndex);
                const frame = named(frameName);
                for (const height of [620, 655, 700, 737]) {
                    dialog.height = height;
                    tryCompare(dialog, "height", height);
                    tryVerify(() => !isPolishScheduled(frame.parent.parent), 5000, frameName);
                    const room = frame.parent.height;
                    const rows = (frame.height - 2) / Theme.listRowHeight;
                    verify(rows >= 1 && rows === Math.floor(rows), frameName + " " + frame.height + " in " + room);
                    verify(frame.height <= room && room - frame.height < Theme.listRowHeight, frameName + " " + frame.height + " in " + room);
                }
            }
            dialog.height = startHeight;
            tryCompare(dialog, "height", startHeight);
            showTab(0);
        }

        // N07: the field rows take the whole width (a strip of 10 px stood where the bar rests);
        // the bar, shown while it is active, passes over the margin and never over a button.
        function test_field_rows_take_the_whole_width_and_the_bar_misses_the_buttons() {
            showTab(1);
            const view = named("detailsFieldOrderList");
            tryVerify(() => view.visible && view.width > 0 && view.count === 20);
            const bar = view.ScrollBar.vertical;
            verify(bar !== null && bar.width > 0);
            for (const atEnd of [false, true]) {
                if (atEnd)
                    view.positionViewAtEnd();
                else
                    view.positionViewAtBeginning();
                for (const row of rowsOnScreen(view)) {
                    compare(row.x, 0);
                    compare(row.width, view.width);
                    for (const name of ["detailsFieldDownButton", "detailsFieldIncludeButton"]) {
                        const button = findChild(row, name);
                        if (button === null || !button.visible)
                            continue;
                        const right = button.mapToItem(view, button.width, 0).x;
                        verify(right <= view.width - bar.width, name + " ends at " + right);
                    }
                }
            }
            view.positionViewAtBeginning();
            showTab(0);
        }

        // F2-22: the number boxes of the Detalhes tab take the theme width, not a number of their own.
        function test_details_number_boxes_take_the_settings_width() {
            showTab(1);
            for (const name of ["detailsWidthInput", "detailsWidthPercentInput"]) {
                const input = named(name);
                tryVerify(() => input.visible && !isPolishScheduled(input.parent), 5000, name);
                compare(input.width, Theme.settingsNumberWidth, name);
            }
            showTab(0);
        }

        // N11: the box showed "1.000" and the text beside it "Padrao: 1000"; the default is now
        // written as its box writes the value, also in the hint.
        function test_import_defaults_use_the_format_of_their_boxes() {
            showTab(4);
            const pairs = [["preferencesImportRowsPerChunk", "preferencesImportRowsPerChunkDefault", 1000], ["preferencesImportBusyWait", "preferencesImportBusyWaitDefault", 3000]];
            for (const [boxName, labelName, value] of pairs) {
                const input = named(boxName);
                tryVerify(() => input.visible, 5000, boxName);
                compare(input.value, value, boxName);
                compare(named(labelName).text, "Padrao: " + input.displayText, labelName);
                verify(input.ToolTip.text.indexOf("Padrao: " + input.displayText) >= 0, input.ToolTip.text);
            }
            showTab(0);
        }
    }
}
