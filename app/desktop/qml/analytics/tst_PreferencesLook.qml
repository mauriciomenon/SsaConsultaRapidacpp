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

    readonly property int longNameLength: 300
    readonly property int labelProbeMarginPx: 20
    readonly property int columnProbeMarginPx: 2
    readonly property real detailsLabelMaxShare: 0.5

    // Measures a choice of a box in the letter of the box.
    TextMetrics {
        id: choiceText
    }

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
        property var advancedFilterCardOrder: []
        property var columnFilterOrder: []
        property var detailsCompactFieldOrder: compactFieldOrderStub
        property string samPageMode: "theme"
        property int samZoomPercent: 100
        property int samColumnPercent: 50
        readonly property int samMinimumZoomPercent: 25
        readonly property int samMaximumZoomPercent: 500
        readonly property int samMinimumColumnPercent: 30
        readonly property int samMaximumColumnPercent: 70
        // The Analises choices (owner 2026-12-08, item 18); not under test here.
        property var analyticsOptions: ({
                "person_role": 2,
                "tab": 0,
                "dashboard_period": 0,
                "custom_period": 0,
                "calendar_visible": 0,
                "metric": 1,
                "grain": 0,
                "breakdown_division": 1,
                "breakdown_sector": 0,
                "breakdown_person": 0,
                "category_sort": 0,
                "legend": 0,
                "quick_reports": 0,
                "hide_zero_categories": 0,
                "hide_zero_series": 0,
                "include_empty_people": 0,
                "list_zero_values": 0,
                "chart_table": 0
            })
        function setAnalyticsOption(key, value) {
        }
        // The themes of the user: each save is recorded; a refusal set by a test is returned.
        property var userThemes: ({})
        property var savedThemes: []
        property string saveRefusal: ""
        function saveUserTheme(name, base, colors) {
            savedThemes = savedThemes.concat([
                {
                    "name": name,
                    "base": base,
                    "colors": colors
                }
            ]);
            return saveRefusal;
        }
        // Owner 2026-12-20 (P157 (9)): the height of the bottom band, and the rename and the
        // delete of a theme of the user; each call is recorded, a refusal set by a test returned.
        property int bottomPaneHeight: 0
        readonly property int minimumBottomPaneHeight: 200
        property var themeCalls: []
        property string themeRefusal: ""
        function renameUserTheme(name, newName) {
            themeCalls = themeCalls.concat(["rename " + name + " -> " + newName]);
            // The view model puts the new name on screen.
            if (themeRefusal.length === 0)
                theme = newName;
            return themeRefusal;
        }
        function deleteUserTheme(name) {
            themeCalls = themeCalls.concat(["delete " + name]);
            return themeRefusal;
        }
        function setAdvancedFilterCardShown(key, shown) {
        }
        function showAllAdvancedFilterCards() {
        }
        function moveAdvancedFilterCard(fromKey, toKey) {
        }
        function resetAdvancedFilterCards() {
        }
        function setColumnFilterShown(key, shown) {
        }
        function showAllColumnFilters() {
        }
        function moveColumnFilter(fromKey, toKey) {
        }
        function resetColumnFilters() {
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
        signal derivationsReplacementPreviewed(int kept, int added, int removed, var removedSample, int reportsRetired, var removedByType)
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
        function previewReplaceDerivations(files) {
        }
        function replaceDerivations(files) {
        }
        function rescanFull() {
        }
        function compactDatabase() {
        }
        function checkWriteLock() {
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
        property string copied: ""
        function copyTextToClipboard(text) {
            copied = text;
        }
    }

    QtObject {
        id: browseStub
        property int pageSize: 50
        // The sort of the table (P157 (9)); the third name is long, to measure the box.
        property string sortColumnKey: ""
        property bool sortAscending: false
        readonly property var sortColumnChoices: [
            {
                "key": "numero_ssa",
                "label": "Número da SSA"
            },
            {
                "key": "situacao",
                "label": "Situação"
            },
            {
                "key": "descricao_ssa",
                "label": "Descrição da SSA com um nome longo para medir a caixa"
            }
        ]
        function setSort(key, ascending) {
            sortColumnKey = key;
            sortAscending = ascending;
        }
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

    Component {
        id: samRefreshDialogComponent

        Components.SamRefreshDialog {}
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

        // The rows of a list on screen now, top first. Only the rows the view has placed
        // (itemAtIndex): a row it is still creating at the edge already sits in contentItem.children
        // without its anchors (CI Windows 2026-12-18: row 18 kept its bottom line at y 0).
        function rowsOnScreen(view) {
            const rows = [];
            for (let index = 0; index < view.count; ++index) {
                const item = view.itemAtIndex(index);
                if (item && item.visible && item.y + item.height > view.contentY + 1 && item.y < view.contentY + view.height - 1)
                    rows.push(item);
            }
            return rows;
        }

        function initTestCase() {
            for (let index = 0; index < 20; ++index) {
                const row = {
                    "fieldKey": "field_" + index,
                    "fieldLabel": "Campo " + index,
                    "fieldWholeLabel": "Nome longo campo " + index,
                    "fieldOrdered": index < 18
                };
                fieldOrderStub.append(row);
                compactFieldOrderStub.append(row);
                columnsStub.append({
                    "columnKey": "column_" + index,
                    "columnLabel": "Coluna " + index,
                    "columnWholeLabel": "Nome longo coluna " + index,
                    "columnVisible": true,
                    "columnVisibilityChangeEnabled": true,
                    "columnWidth": 100,
                    "columnDefaultWidth": 132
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
            const bars = [[1, "preferencesFieldOrderKind", ["Campos padrão", "Campos compactos"], 0], [3, "preferencesFilterKind", ["Por coluna", "Avançados"], 1]];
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

        // F2-15 / P190 (5): one soft line at the bottom of each row except the last (each row had
        // a border of its own before); the last row has none, so no line meets the frame at the
        // end of the list.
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
                    if (atEnd)
                        compare(rows[rows.length - 1].index, view.count - 1, viewName);
                    for (const row of rows) {
                        const line = findChild(row, lineName);
                        verify(line !== null, lineName + " in " + row + " at " + row.y);
                        // A row the view is still creating at the edge of the list gets its anchors
                        // and bindings a moment later (row 11 read y 0, 2026-12-18): wait for them.
                        if (row.index === view.count - 1) {
                            tryVerify(() => !line.visible, 5000, viewName + " last row " + row.index);
                            continue;
                        }
                        tryVerify(() => line.y + line.height === row.height, 5000, viewName + " row " + row.index + " at end " + atEnd + " line y " + line.y);
                        verify(line.visible, viewName + " row " + row.index);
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
                // Package run 2026-12-10 (release build): a row made by the move read width 0
                // before the list laid it out on its next polish.
                waitForItemPolished(view);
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

        function descendants(item) {
            let found = [];
            for (const child of item.children)
                found = found.concat([child], descendants(child));
            return found;
        }

        // A cell of the colors box: Repeater delegates are out of reach of findChild.
        function colorItem(name) {
            const found = descendants(named("themeColorsGrid")).find(item => item.objectName === name);
            verify(found !== undefined, name);
            return found;
        }

        function visibleTexts() {
            return descendants(dialog.contentItem).filter(item => item.visible && typeof item.text === "string" && item.text.length > 0 && item.font !== undefined);
        }

        // Owner 2026-12-09: "Esses textos de destaque em negrito dentro das abas qual a necessidade
        // disso para tema densidade etc?" and, in Detalhes, "muda a formatacao de largura de
        // detalhes e proporcao de detalhes para uma fonte maior". The name of each option is in
        // the letter of the check box texts; nothing in the tabs is bold but the "..." of the
        // drag handle of the column rows.
        function test_option_names_are_plain_text_in_the_check_box_letter() {
            // "Outros" 6 since 2026-12-09 noon, after "Analises" (owner item 18), whose names are
            // checked too.
            // "Divisão da tela" with its accent since 2026-12-09 (owner: accents in every text on
            // screen).
            const pages = [[0, ["Tema", "Densidade", "Tamanho da fonte", "Divisão da tela", "Filtros"]], [1, ["Largura detalhes (px)", "Proporção detalhes (%)"]], [2, ["Linhas por página"]], [4, ["Página", "Zoom (%)", "Largura da coluna (%)", "Pasta do coletor SAM", "Intervalo (minutos)"]], [5, ["Aba ao abrir", "Período ao abrir", "Métrica", "Granularidade no tempo", "Granularidade do gráfico", "Papel da pessoa", "Legenda", "Gráfico"]], [6, ["Linhas por lote", "Espera SQLite (ms)"]]];
            for (const [page, names] of pages) {
                showTab(page);
                wait(50);
                const texts = visibleTexts();
                for (const name of names) {
                    const label = texts.find(item => item.text === name);
                    verify(label !== undefined, name);
                    verify(!label.font.bold, name);
                    compare(label.font.pixelSize, Theme.fontSizeBody, name);
                }
                // Owner 2026-12-09, later: the titles of the parts of a tab are bold.
                // "Cores do tema" since 2026-12-09: the colors box has its buttons at the top.
                // "Resolucao de problemas" since 2026-12-18 (P191): third part of Outros.
                const titles = ["Navegador do SAM", "Atualização do SAM", "Importar planilhas", "Padrões globais", "Resolução de problemas", "Painel do relatório", "Análise customizada", "Cores do tema"];
                const bold = texts.filter(item => item.font.bold && item.text !== "..." && titles.indexOf(item.text) < 0).map(item => item.text);
                compare(bold, [], "page " + page);
            }
            showTab(0);
        }

        // Owner 2026-12-09: "deixar tudo desalinhado entre as linhas com as caixas de selecao ao
        // lado de campos compactos, de largura e proporcao"; then, the same day, the width and
        // the share in a column at the right of the check boxes ("na coluna da direita mantendo
        // mostrar detalhes diagrama na esquerda"). The check boxes begin at one x; at the right,
        // the names at one x, the two boxes and the switch at another, both columns at one top.
        // Owner 2026-12-10 (P158 h, H3): selection boxes in place of the check boxes; at the
        // left the names at one x and the boxes at another, at the right the same, the width
        // part right of the boxes of the left, both at one top.
        function test_details_value_lines_line_up() {
            showTab(1);
            const leftBoxes = ["detailsVisibleCombo", "detailsRelationsShownCheck", "detailsRelationsBelowCheck", "detailsFieldsCombo"].map(name => named(name));
            const rightBoxes = ["detailsWidthModeCombo", "detailsWidthInput", "detailsWidthPercentInput"].map(name => named(name));
            const grid = named("detailsOptionsGrid");
            tryVerify(() => rightBoxes.every(box => box.visible && box.width > 0) && !isPolishScheduled(grid), 5000);
            const xOf = item => item.mapToItem(null, 0, 0).x;
            for (const box of leftBoxes)
                compare(xOf(box), xOf(leftBoxes[0]), box.objectName);
            for (const box of rightBoxes)
                compare(xOf(box), xOf(rightBoxes[0]), box.objectName);
            const labels = ["detailsWidthModeLabel", "detailsWidthLabel", "detailsWidthShareLabel"].map(name => named(name));
            for (const label of labels) {
                compare(xOf(label), xOf(labels[0]), label.objectName);
                compare(label.font.pixelSize, leftBoxes[0].font.pixelSize, label.objectName);
            }
            verify(xOf(labels[0]) > xOf(leftBoxes[1]) + leftBoxes[1].width);
            compare(leftBoxes[0].mapToItem(null, 0, 0).y, rightBoxes[0].mapToItem(null, 0, 0).y);
            showTab(0);
        }

        // Owner 2026-12-16 (P181 (6)): the room between the two halves of the Detalhes options is
        // two cards' padding and never shrinks, also at the narrowest window (the dialog opens at
        // its minimum width).
        function test_details_halves_keep_two_cards_padding_between_them() {
            showTab(1);
            const grid = named("detailsOptionsGrid");
            const leftBox = named("detailsRelationsShownCheck");
            const rightLabel = named("detailsWidthLabel");
            tryVerify(() => rightLabel.visible && leftBox.width > 0 && !isPolishScheduled(grid), 5000);
            const room = rightLabel.mapToItem(null, 0, 0).x - leftBox.mapToItem(null, leftBox.width, 0).x;
            compare(room, 2 * Theme.cardPadding, "room between the halves at window width " + dialog.width);
            showTab(0);
        }

        // Owner 2026-12-09: "quando dividir uma mesma aba coloque a porra do negrito no titulo ...
        // e deixe um espaco 50% maior para a proxima linha". Each part title is bold, in the
        // size of the option names, and the line under it is 1.5 times the gap of its part.
        function test_part_titles_are_bold_with_a_wider_gap_below() {
            const parts = [[4, "preferencesSamBrowserTitle", Theme.cardGap], [4, "preferencesSamRefreshTitle", Theme.cardGap], [5, "preferencesAnalyticsDashboardTitle", Theme.gap], [5, "preferencesAnalyticsCustomTitle", Theme.gap], [6, "preferencesImportTitle", Theme.cardGap], [6, "preferencesGlobalDefaultsTitle", Theme.cardGap]];
            for (const [page, name, lineGap] of parts) {
                showTab(page);
                const title = named(name);
                tryVerify(() => title.visible && title.height > 0 && !isPolishScheduled(title.parent), 5000, name);
                verify(title.font.bold, name);
                compare(title.font.pixelSize, Theme.fontSizeBody, name);
                // The first item laid out below the title.
                const top = title.mapToItem(null, 0, title.height).y;
                let next = null;
                for (const item of title.parent.children)
                    if (item.visible && item.height > 0 && item.mapToItem(null, 0, 0).y >= top && (next === null || item.mapToItem(null, 0, 0).y < next.mapToItem(null, 0, 0).y))
                        next = item;
                verify(next !== null, name);
                compare(next.mapToItem(null, 0, 0).y - top, lineGap + Math.round(lineGap / 2), name);
            }
            showTab(0);
        }

        // Owner 2026-12-09: "as caixas de catpuccin normal normal e faixa de baixa todas com
        // tamanhos diferentes sendo que seria aceitavel somente na ultima". Tema, Densidade and
        // Tamanho da fonte share one width and one x.
        // Then, the same day: "temos varias caixas de selecao com o tamanho variado que ja
        // reclamei", "porque nao padronizou tudo com caixa de selecao" and "espero que tenha
        // utilizado melhor colunas em aparencia". Every box of the tab has one width, the
        // choices are in two columns (Tema, Densidade, Tamanho da fonte; Divisão da tela,
        // Filtros) and "Filtros" is a box, not a check box.
        function test_appearance_choices_share_one_width() {
            showTab(0);
            const left = ["preferencesThemeCombo", "preferencesDensityCombo", "preferencesFontSize"].map(name => named(name));
            const right = ["preferencesMainLayout", "preferencesFiltersVisible"].map(name => named(name));
            const combos = left.concat(right);
            tryVerify(() => combos.every(combo => combo.width > 0) && !isPolishScheduled(combos[0].parent), 5000);
            const x = combo => combo.mapToItem(null, 0, 0).x;
            const y = combo => combo.mapToItem(null, 0, 0).y;
            for (const combo of combos) {
                verify(typeof combo.textAt === "function", combo.objectName);
                compare(combo.width, combos[0].width, combo.objectName);
                choiceText.font = combo.contentItem.font;
                for (let choice = 0; choice < combo.count; ++choice) {
                    choiceText.text = combo.textAt(choice);
                    verify(combo.contentItem.width >= Math.ceil(choiceText.advanceWidth), combo.objectName + " " + choiceText.text);
                }
            }
            for (const column of [left, right])
                for (const combo of column)
                    compare(x(combo), x(column[0]), combo.objectName);
            verify(x(right[0]) >= x(left[0]) + left[0].width + 2 * Theme.cardPadding);
            compare(y(right[0]), y(left[0]));
            compare(y(right[1]), y(left[1]));
            // Inside the tab: no further right than the colors box, which spans it.
            const colors = named("themeColorsBox");
            tryVerify(() => colors.width > 0, 5000);
            const boxEnd = x(right[0]) + right[0].width;
            const tabEnd = colors.mapToItem(null, 0, 0).x + colors.width;
            verify(boxEnd <= tabEnd, "boxes end at " + boxEnd + ", the tab at " + tabEnd);
        }

        // Owner 2026-12-09: "porque tem tanto espaco entre as linhas em aparencia na parte das
        // cores?" and "a caixa da cor [e] caixa do tamanho para caber o codigo HEXA novo". Every
        // color of the palette is a square, its hex in a box as wide as a hex, and its name, in
        // tight rows and as many columns as fit.
        function test_theme_colors_show_their_hex_in_tight_rows() {
            showTab(0);
            const grid = named("themeColorsGrid");
            const keys = ["window", "surface", "panel", "panelRaised", "header", "tableHeader", "border", "borderSoft", "text", "mutedText", "accent", "accentText", "accentSoft", "accentStrong", "link", "danger", "dangerSoft", "dangerStrong", "rowAlt", "rowSelected"];
            tryVerify(() => grid.width > 0 && !isPolishScheduled(grid), 5000);
            verify(grid.rowSpacing <= Theme.gap / 2);
            verify(grid.columns >= 2);
            const box = named("themeColorsBox");
            for (const key of keys) {
                const swatch = colorItem("themeColorSwatch_" + key);
                const hex = colorItem("themeColorHex_" + key);
                compare(String(swatch.color), String(Theme[key]), key);
                compare(hex.text, String(Theme[key]), key);
                compare(swatch.height, hex.height, key);
                verify(hex.contentWidth <= hex.width - hex.leftPadding - hex.rightPadding, key);
                const right = colorItem("themeColor_" + key).mapToItem(box, 0, 0).x + colorItem("themeColor_" + key).width;
                verify(right <= box.width - Theme.cardPadding, key);
            }
            // One row of cells is a hex box high, plus the gap between rows.
            const first = colorItem("themeColor_" + keys[0]);
            const below = colorItem("themeColor_" + keys[grid.columns]);
            compare(below.mapToItem(grid, 0, 0).y - first.mapToItem(grid, 0, 0).y, first.height + grid.rowSpacing);
        }

        // Owner 2026-12-09: "qual vai ser a politica de aplicacao da cor apos mudar o Hexa? deve
        // ter uma funcionalidade de testar desfazer e salvar dentro da caixa interna das cores na
        // parte superior". A typed hex changes its square only; Testar puts it on the screen,
        // Desfazer drops it, closing Preferencias drops a test.
        function test_theme_colors_test_and_undo_a_typed_hex() {
            showTab(0);
            const accentBefore = String(Theme.accent);
            const hex = colorItem("themeColorHex_accent");
            const testButton = named("themeColorsTest");
            const undoButton = named("themeColorsUndo");
            verify(!testButton.enabled && !undoButton.enabled && !named("themeColorsSave").enabled);
            // Not a hex: the box shows the color again.
            hex.text = "#12";
            hex.editingFinished();
            compare(hex.text, accentBefore);
            verify(!testButton.enabled);
            hex.text = "AA1122";
            hex.editingFinished();
            compare(String(colorItem("themeColorSwatch_accent").color), "#aa1122");
            compare(hex.text, "#aa1122");
            compare(String(Theme.accent), accentBefore);
            verify(testButton.enabled && undoButton.enabled);
            compare(named("themeColorsMessage").text, "Cores alteradas e não salvas");
            mouseClick(testButton);
            compare(String(Theme.accent), "#aa1122");
            mouseClick(undoButton);
            compare(String(Theme.accent), accentBefore);
            compare(hex.text, accentBefore);
            verify(!testButton.enabled && !undoButton.enabled);
            // A test not saved goes with the window.
            hex.text = "#aa1122";
            hex.editingFinished();
            mouseClick(testButton);
            compare(String(Theme.accent), "#aa1122");
            dialog.close();
            tryVerify(() => !dialog.visible);
            compare(String(Theme.accent), accentBefore);
            dialog.open();
            tryVerify(() => dialog.visible);
            showTab(0);
            compare(colorItem("themeColorHex_accent").text, accentBefore);
        }

        // Owner 2026-12-09: "os temas hardcoded nao podem ser sobrescritos se alterar as cores deve
        // sempre oferecer para salvar". Salvar sends the name, the theme on screen and the typed
        // colors; a refusal is shown and keeps the colors; a saved theme drops the drafts.
        function test_theme_colors_save_under_a_name_of_the_user() {
            showTab(0);
            const hex = colorItem("themeColorHex_text");
            const name = named("themeColorsName");
            const save = named("themeColorsSave");
            hex.text = "#010203";
            hex.editingFinished();
            name.text = "";
            verify(!save.enabled);
            name.text = "catppuccin";
            verify(save.enabled);
            uiStub.saveRefusal = "Esse nome é de um tema do programa: escolha outro.";
            mouseClick(save);
            compare(named("themeColorsMessage").text, uiStub.saveRefusal);
            compare(String(colorItem("themeColorSwatch_text").color), "#010203");
            uiStub.saveRefusal = "";
            name.text = "Meu tema";
            mouseClick(save);
            compare(uiStub.savedThemes.length, 2);
            compare(uiStub.savedThemes[1].name, "Meu tema");
            compare(uiStub.savedThemes[1].base, Theme.themeName);
            compare(JSON.stringify(uiStub.savedThemes[1].colors), JSON.stringify({
                "text": "#010203"
            }));
            compare(named("themeColorsMessage").text, "Tema salvo: Meu tema");
            // The saved theme is picked (the view model puts it on screen).
            compare(uiStub.theme, "Meu tema");
            compare(hex.text, String(Theme.text));
            verify(!save.enabled);
            uiStub.savedThemes = [];
            uiStub.theme = "ssa-dark";
        }

        // Owner 2026-12-20 (P157 (9), "e logico que sim"): a theme of the user is renamed to the
        // name beside the buttons and deleted after a question; the screen takes its base.
        function test_theme_of_the_user_is_renamed_and_deleted() {
            showTab(0);
            const savedUserThemes = Theme.userThemes;
            Theme.userThemes = {
                "Meu": {
                    "base": "nord",
                    "colors": {}
                }
            };
            uiStub.theme = "Meu";
            const name = named("themeColorsName");
            const rename = named("themeColorsRename");
            const remove = named("themeColorsDelete");
            const confirm = named("themeColorsDeleteConfirm");
            try {
                tryCompare(name, "text", "Meu");
                verify(!rename.enabled, "same name");
                verify(remove.enabled);
                name.text = "Meu novo";
                verify(rename.enabled);
                uiStub.themeRefusal = "Já há um tema seu com esse nome.";
                mouseClick(rename);
                compare(named("themeColorsMessage").text, uiStub.themeRefusal);
                uiStub.themeRefusal = "";
                mouseClick(rename);
                compare(uiStub.themeCalls[1], "rename Meu -> Meu novo");
                compare(uiStub.theme, "Meu novo");
                compare(named("themeColorsMessage").text, "Tema renomeado: Meu novo");

                uiStub.theme = "Meu";
                mouseClick(remove);
                tryVerify(() => confirm.opened, 2000);
                compare(confirm.question, "Apagar o tema Meu?");
                compare(uiStub.themeCalls.length, 2, "nothing deleted before the answer");
                confirm.accept();
                compare(uiStub.themeCalls[2], "delete Meu");
                compare(uiStub.theme, "nord");
                compare(named("themeColorsMessage").text, "Tema apagado: Meu");
                // A theme of the program: nothing to rename or delete.
                verify(!rename.enabled && !remove.enabled);
            } finally {
                Theme.userThemes = savedUserThemes;
                uiStub.theme = "ssa-dark";
                uiStub.themeCalls = [];
                uiStub.themeRefusal = "";
            }
        }

        // Owner 2026-12-20 (P157 (9)): the height a drag of the bottom band keeps, in Aparencia:
        // "Segue a janela" or "Fixa em px", and the height in px, shown also while it follows the
        // window; both in the right column, as wide as its boxes. Off with the details at the side.
        function test_bottom_pane_height_choice_and_number() {
            showTab(0);
            const mode = named("preferencesBottomPaneMode");
            const height = named("preferencesBottomPaneHeight");
            const right = named("preferencesMainLayout");
            dialog.bottomPaneShownHeight = 320;
            dialog.bottomPaneMaximumHeight = 600;
            try {
                tryVerify(() => mode.width > 0 && height.width > 0 && !isPolishScheduled(mode.parent), 5000);
                compare(mode.width, right.width);
                compare(height.width, right.width);
                compare(mode.mapToItem(null, 0, 0).x, right.mapToItem(null, 0, 0).x);
                compare(height.mapToItem(null, 0, 0).x, right.mapToItem(null, 0, 0).x);
                compare(mode.currentIndex, 0);
                compare(height.value, 320);
                compare(height.from, 200);
                compare(height.to, 600);
                mode.activated(1);
                compare(uiStub.bottomPaneHeight, 320);
                compare(mode.currentIndex, 1);
                height.value = 410;
                height.valueModified();
                compare(uiStub.bottomPaneHeight, 410);
                tryCompare(height, "value", 410);
                mode.activated(0);
                compare(uiStub.bottomPaneHeight, 0);
                tryCompare(height, "value", 320);
                dialog.bottomPaneHeightKept = false;
                verify(!mode.enabled && !height.enabled);
            } finally {
                dialog.bottomPaneHeightKept = true;
                dialog.bottomPaneShownHeight = 0;
                dialog.bottomPaneMaximumHeight = 0;
                uiStub.bottomPaneHeight = 0;
            }
        }

        // Owner 2026-12-20 (P157 (13)): one font step above "Maior", 1.45 times the normal letter;
        // the boxes of Aparencia keep the control height and the colors bar stays in its box.
        function test_font_size_offers_one_step_above_larger() {
            showTab(0);
            const combo = named("preferencesFontSize");
            compare(combo.count, 5);
            compare(combo.textAt(4), "Muito grande");
            combo.activated(4);
            compare(uiStub.fontSize, "largest");
            uiStub.fontSize = "normal";
            const savedFontSize = Theme.fontSize;
            const combos = ["preferencesThemeCombo", "preferencesMainLayout", "preferencesDensityCombo", "preferencesFiltersVisible", "preferencesFontSize", "preferencesBottomPaneMode"].map(item => named(item));
            const box = named("themeColorsBox");
            const lastButton = named("themeColorsDelete");
            try {
                for (const size of ["normal", "largest"]) {
                    Theme.fontSize = size;
                    tryVerify(() => combos.every(item => item.height > 0) && !isPolishScheduled(combos[0].parent) && !isPolishScheduled(lastButton.parent), 5000, size);
                    for (const item of combos)
                        compare(item.height, Theme.controlHeight, size + " " + item.objectName);
                    const buttonEnd = lastButton.mapToItem(box, 0, 0).x + lastButton.width;
                    verify(buttonEnd <= box.width - Theme.cardPadding, size + " colors bar ends at " + buttonEnd + " in a box of " + box.width);
                }
                compare(Theme.fontScale, 1.45);
                compare(Theme.fontSizeBody, 17);
            } finally {
                Theme.fontSize = savedFontSize;
            }
        }

        // Owner 2026-12-20 (P157 (9)): the sort of the table header, in Tabela: every column by
        // its whole name in a box as wide as the longest, and the direction; with no sort the
        // boxes show the SSA number descending, as the table orders it.
        function test_table_sort_column_and_direction() {
            showTab(2);
            const column = named("preferencesSortColumn");
            const order = named("preferencesSortOrder");
            try {
                tryVerify(() => column.width > 0 && !isPolishScheduled(column.parent), 5000);
                compare(column.count, 3);
                compare(column.currentIndex, 0);
                compare(order.currentIndex, 1);
                choiceText.font = column.contentItem.font;
                for (let choice = 0; choice < column.count; ++choice) {
                    choiceText.text = column.textAt(choice);
                    verify(column.contentItem.width >= Math.ceil(choiceText.advanceWidth), choiceText.text);
                }
                column.activated(1);
                compare(browseStub.sortColumnKey, "situacao");
                verify(!browseStub.sortAscending);
                order.activated(0);
                compare(browseStub.sortColumnKey, "situacao");
                verify(browseStub.sortAscending);
                compare(order.currentIndex, 0);
                compare(column.currentIndex, 1);
            } finally {
                browseStub.sortColumnKey = "";
                browseStub.sortAscending = false;
                showTab(0);
            }
        }

        // Owner 2026-12-09: "ao passar o mouse por cima exibir o codigo hexa do que esta placiado
        // e com o botao direito copiar ele".
        function test_theme_colors_hover_shows_and_right_click_copies_the_hex() {
            showTab(0);
            const swatch = colorItem("themeColorSwatch_border");
            mouseMove(swatch, swatch.width / 2, swatch.height / 2);
            tryVerify(() => swatch.ToolTip.visible, 2000);
            compare(swatch.ToolTip.text, String(Theme.border));
            mouseClick(swatch, swatch.width / 2, swatch.height / 2, Qt.RightButton);
            compare(viewModelStub.copied, String(Theme.border));
            compare(named("themeColorsMessage").text, "Copiado: " + String(Theme.border));
            mouseMove(dialog.contentItem, 1, 1);
        }

        // Owner 2026-12-09: "texto que deveriam estar em tooltip", with two of them named. The
        // sentences that stood in the tabs are tips of the boxes they explain.
        function test_help_sentences_are_tips() {
            const gone = ["Campos em cinza ficam no fim", "Colunas visiveis e largura da tabela", "Consulta REST por setor", "não armazena senha", "Restaurar tudo volta"];
            for (let page = 0; page < named("preferencesTabs").count; ++page) {
                showTab(page);
                wait(50);
                for (const item of visibleTexts())
                    for (const sentence of gone)
                        verify(item.text.indexOf(sentence) < 0, sentence + " on tab " + page);
            }

            showTab(1);
            const fieldView = named("detailsFieldOrderList");
            tryVerify(() => fieldView.visible && fieldView.count === 20);
            fieldView.positionViewAtEnd();
            const grayRow = rowsOnScreen(fieldView).find(row => !row.fieldOrdered);
            verify(grayRow !== undefined);
            verify(findChild(grayRow, "detailsFieldName").ToolTip.text.indexOf("na ordem do registro") >= 0);
            fieldView.positionViewAtBeginning();

            showTab(2);
            const columnView = named("columnConfigRows");
            tryVerify(() => columnView.visible && columnView.count === 20);
            const columnRow = rowsOnScreen(columnView)[0];
            compare(findChild(columnRow, "columnVisibleBox").ToolTip.text, "Coluna visível na tabela");
            compare(findChild(columnRow, "columnWidthSpin").ToolTip.text, "Largura da coluna na tabela (px)");

            showTab(4);
            verify(named("samRefreshEnabledCheck").ToolTip.text.indexOf("não armazena senha, token ou segredo") >= 0);
            // 6 since 2026-12-09 noon: "Analises" (owner item 18) came in before "Outros".
            showTab(6);
            verify(named("preferencesRestoreEverything").ToolTip.text.indexOf("padrão do programa") >= 0);
            showTab(0);
        }

        // N11: the box showed "1.000" and the text beside it "Padrao: 1000"; the default is now
        // written as its box writes the value, also in the hint.
        function test_import_defaults_use_the_format_of_their_boxes() {
            // 5 since 2026-12-09: the import options are the top part of "Outros"; 6 since noon,
            // after "Analises" (owner item 18).
            showTab(6);
            const pairs = [["preferencesImportRowsPerChunk", "preferencesImportRowsPerChunkDefault", 1000], ["preferencesImportBusyWait", "preferencesImportBusyWaitDefault", 3000]];
            for (const [boxName, labelName, value] of pairs) {
                const input = named(boxName);
                tryVerify(() => input.visible, 5000, boxName);
                compare(input.value, value, boxName);
                compare(named(labelName).text, "Padrão: " + input.displayText, labelName);
                verify(input.ToolTip.text.indexOf("Padrão: " + input.displayText) >= 0, input.ToolTip.text);
            }
            showTab(0);
        }

        // Owner 2026-12-09: every button of a group (footer, colors bar, table actions, global
        // defaults) shares one width, the widest implicitWidth of the group.
        function test_button_groups_share_one_width() {
            const footer = ["preferencesSaveUserDefault", "preferencesLoadUserDefault", "preferencesDiscard", "preferencesApply"].map(name => named(name));
            for (const message of ["", "C:/caminho/muito/longo/para/o/arquivo/de/preferencias/salvo/backup-2026-12-09.json"]) {
                flowStub.defaultsMessage = message;
                tryVerify(() => footer.every(button => button.width > 0) && !isPolishScheduled(footer[0].parent), 5000);
                const expectedFooter = Math.ceil(Math.max(...footer.map(button => button.implicitWidth)));
                for (const button of footer)
                    compare(button.width, expectedFooter, button.objectName + " " + message);
            }
            flowStub.defaultsMessage = "";

            showTab(0);
            const colors = ["themeColorsTest", "themeColorsUndo", "themeColorsSave", "themeColorsRename", "themeColorsDelete"].map(name => named(name));
            tryVerify(() => colors.every(button => button.visible && button.width > 0) && !isPolishScheduled(colors[0].parent), 5000);
            const expectedColors = Math.ceil(Math.max(...colors.map(button => button.implicitWidth)));
            for (const button of colors)
                compare(button.width, expectedColors, button.objectName);

            showTab(2);
            const restore = named("preferencesColumnsRestoreDefault");
            tryVerify(() => restore.visible && restore.width > 0 && !isPolishScheduled(restore.parent), 5000);
            const tableButtons = restore.parent.children.filter(item => item.visible && typeof item.text === "string");
            compare(tableButtons.length, 2);
            const expectedTable = Math.ceil(Math.max(...tableButtons.map(button => button.implicitWidth)));
            for (const button of tableButtons)
                compare(button.width, expectedTable, button.text);

            showTab(6);
            const globals = ["preferencesRestoreEverything", "preferencesImportFrom"].map(name => named(name));
            tryVerify(() => globals.every(button => button.visible && button.width > 0) && !isPolishScheduled(globals[0].parent), 5000);
            const expectedGlobals = Math.ceil(Math.max(...globals.map(button => button.implicitWidth)));
            for (const button of globals)
                compare(button.width, expectedGlobals, button.objectName);
            showTab(0);
        }

        // Owner 2026-12-09: theme colors always stay in 2 columns, never 3, even when widened.
        function test_theme_colors_grid_always_keeps_two_columns() {
            showTab(0);
            const grid = named("themeColorsGrid");
            const startWidth = dialog.width;
            tryVerify(() => grid.visible && grid.width > 0 && !isPolishScheduled(grid), 5000);
            compare(grid.columns, 2);
            dialog.width = 1200;
            tryCompare(dialog, "width", 1200);
            tryVerify(() => !isPolishScheduled(grid), 5000);
            compare(grid.columns, 2);
            dialog.width = Qt.binding(() => dialog.minimumWidth);
            tryCompare(dialog, "width", startWidth);
        }

        // Owner 2026-12-09: Analises has no check boxes; every option is a selection box of one
        // shared width, yes/no options use ["Nao", "Sim"] (accented on screen), and the three
        // breakdown options sit on three lines.
        function test_analytics_tab_uses_selection_boxes_of_one_width() {
            showTab(5);
            const allNames = ["preferencesAnalyticsTab", "preferencesAnalyticsDashboardPeriod", "preferencesAnalyticsCustomPeriod", "preferencesAnalyticsMetric", "preferencesAnalyticsGrain", "preferencesAnalyticsBreakdownDivision", "preferencesAnalyticsBreakdownSector", "preferencesAnalyticsBreakdownPerson", "preferencesAnalyticsPersonRole", "preferencesAnalyticsCategorySort", "preferencesAnalyticsLegend", "preferencesAnalyticsQuickReports", "preferencesAnalyticsHideZeroCategories", "preferencesAnalyticsHideZeroSeries", "preferencesAnalyticsIncludeEmptyPeople", "preferencesAnalyticsListZeroValues", "preferencesAnalyticsChartTable"];
            const yesNoNames = ["preferencesAnalyticsBreakdownDivision", "preferencesAnalyticsBreakdownSector", "preferencesAnalyticsBreakdownPerson", "preferencesAnalyticsHideZeroCategories", "preferencesAnalyticsHideZeroSeries", "preferencesAnalyticsIncludeEmptyPeople", "preferencesAnalyticsListZeroValues", "preferencesAnalyticsChartTable"];
            const combos = allNames.map(name => named(name));
            tryVerify(() => combos.every(combo => combo.visible && combo.width > 0) && !isPolishScheduled(combos[0].parent), 5000);
            const x = item => item.mapToItem(null, 0, 0).x;
            const y = item => item.mapToItem(null, 0, 0).y;
            for (const combo of combos) {
                verify(typeof combo.textAt === "function", combo.objectName);
                compare(combo.width, combos[0].width, combo.objectName);
                compare(x(combo), x(combos[0]), combo.objectName);
            }
            for (const name of yesNoNames)
                compare(named(name).model, ["Não", "Sim"], name);
            verify(y(named("preferencesAnalyticsBreakdownDivision")) < y(named("preferencesAnalyticsBreakdownSector")));
            verify(y(named("preferencesAnalyticsBreakdownSector")) < y(named("preferencesAnalyticsBreakdownPerson")));
            compare(descendants(combos[0].parent.parent).filter(item => typeof item.checked === "boolean"), []);
            showTab(0);
        }

        // Owner 2026-12-09: the two check box columns of Por coluna and Avancados stay far apart
        // (at least Theme.spacingLg * 3), and the sub-tab bar matches the main tab bar height.
        function test_filter_lists_columns_are_far_apart_and_sub_tabs_match_main_tab_height() {
            const beforeCards = dialog.advancedCardChoices;
            const beforeColumns = dialog.columnFilterChoices;
            const items = [];
            for (let index = 0; index < 6; ++index)
                items.push({
                    "key": "item" + index,
                    "label": "Campo " + index
                });
            dialog.advancedCardChoices = items;
            dialog.columnFilterChoices = items;
            showTab(3);
            const mainTabs = named("preferencesTabs");
            const subTabs = named("preferencesFilterKind");
            tryVerify(() => subTabs.visible && subTabs.width > 0 && !isPolishScheduled(subTabs), 5000);
            compare(subTabs.height, mainTabs.height);
            for (let index = 0; index < subTabs.count; ++index)
                compare(subTabs.itemAt(index).height, mainTabs.itemAt(0).height, subTabs.itemAt(index).text);
            // Owner 2026-12-09 23h53: "Por coluna" has three columns, so of its six items the
            // first of the second column is item2 (it was item3, as in "Avancados", with two).
            // P181 (3), owner 2026-12-16: duas colunas
            for (const [tabIndex, listName, prefix, secondColumnItem] of [[0, "preferencesColumnFilterChoices", "columnFilter", "item3"], [1, "preferencesAdvancedCardChoices", "advancedCard", "item3"]]) {
                subTabs.currentIndex = tabIndex;
                const list = named(listName);
                const inList = name => descendants(list).find(item => item.objectName === name);
                tryVerify(() => list.visible && inList(prefix + "Choice-item3") !== undefined, 5000, listName);
                const first = inList(prefix + "Choice-item0");
                const fourth = inList(prefix + "Choice-" + secondColumnItem);
                const grid = inList(prefix + "ChoiceGrid");
                // P181 (3): the orderable rows take the column width after the first layout, so
                // the boxes are measured once the Grid has laid them out again, as in the next test.
                tryVerify(() => first.visible && fourth.visible && fourth.x > 0 && !isPolishScheduled(grid), 5000, listName);
                compare(fourth.y, first.y, listName);
                verify(grid.columnSpacing >= Theme.spacingLg * 3, listName + " spacing " + grid.columnSpacing);
                verify(fourth.x - (first.x + first.width) >= Theme.spacingLg * 3, listName + " gap " + (fourth.x - (first.x + first.width)));
            }
            dialog.advancedCardChoices = beforeCards;
            dialog.columnFilterChoices = beforeColumns;
            subTabs.currentIndex = 1;
            showTab(0);
        }

        // Owner 2026-12-09 23h53: "em filtros por coluna em settings somente ali pode ser 3
        // colunas". With the labels of the program (SsaColumnLabelCatalog.cpp and the advanced
        // cards of SsaColumnDisplayCatalog.cpp): "Por coluna" in three columns and "Avancados" in
        // its two, every box at the x of its column and the y of its row, the columns as far apart
        // as the list sets, whole names, nothing past the list or the window edge.
        function test_only_the_column_filter_list_has_three_columns() {
            const beforeCards = dialog.advancedCardChoices;
            const beforeColumns = dialog.columnFilterChoices;
            const choices = labels => labels.map((label, index) => ({
                            "key": "k" + index,
                            "label": label
                        }));
            const columnLabels = ["ID", "No SSA", "Sit.", "Loc.", "Emis.", "Exec.", "Qtd Der.", "Descrição SSA", "Cadastro", "Der. de", "Sem. Cad.", "Desc. Loc.", "Equip.", "Descrição Execução", "Solicitante", "Resp. Programação", "Resp. Execução", "Serviço Origem", "Sistema Origem", "Arquivo Origem", "Data Planilha", "Prior. Emissão", "Prior. Planej.", "Exec. Simples", "Sem. Prog.", "Prazo Limite", "Status Prazo", "Tempo Disponível", "Data Limite", "Tempo Excedido", "Desde", "Tempo Total", "Desde 1", "TPE Planejado", "TEX Planejado", "TPO Planejado", "Horas Programadas", "TPE Executada", "Sem. Exec.", "Reprogramações", "Exec. Parcial", "Anomalia", "Reg. Espera", "Reprovações", "Situação Espera", "Desvios", "Até", "Justificativa", "TEX Executada", "Parciais", "Situação Parcial", "Até 1", "Até 2", "Desde 2", "TPO Executada", "Atividade Especial", "Equip. Retirado", "SN Retirado", "Destino", "Equip. Instalado", "SN Instalado", "SN Extra", "Origem", "Desativação Local", "Instalação Estimada", "Executado", "Concluído", "Início Programado", "Data Programação", "Início Reprogramado", "Data Reprogramação", "Situação Reprog.", "Total Reprog.", "Situação Desvio", "SSA Rel. 1", "SSA Rel. 2", "SSA Rel. 3", "Setor Em. Rel. 1", "Setor Em. Rel. 2", "Setor Ex. Rel. 1", "Setor Ex. Rel. 2", "Situação Rel. 1", "Situação Rel. 2", "Relação", "Data Arq. Origem"];
            const cardLabels = ["Setor emissor", "Setor executor", "Situação", "Solicitante", "Responsável programação", "Responsável execução", "Localização", "Status prazo", "Anomalia", "Situação espera", "Situação parcial"];
            dialog.columnFilterChoices = choices(columnLabels);
            dialog.advancedCardChoices = choices(cardLabels);
            showTab(3);
            const subTabs = named("preferencesFilterKind");
            const right = item => item.mapToItem(null, item.width, 0).x;
            // P181 (3), owner 2026-12-16: duas colunas
            for (const [tabIndex, listName, prefix, labels, columns] of [[0, "preferencesColumnFilterChoices", "columnFilter", columnLabels, 2], [1, "preferencesAdvancedCardChoices", "advancedCard", cardLabels, 2]]) {
                subTabs.currentIndex = tabIndex;
                const list = named(listName);
                const inList = name => descendants(list).find(item => item.objectName === name);
                tryVerify(() => list.visible && inList(prefix + "Choice-k" + (labels.length - 1)) !== undefined, 5000, listName);
                const grid = inList(prefix + "ChoiceGrid");
                const boxes = labels.map((label, index) => inList(prefix + "Choice-k" + index));
                tryVerify(() => grid.width > 0 && boxes[boxes.length - 1].x > 0 && !isPolishScheduled(grid), 5000, listName);
                compare(grid.columns, columns, listName);
                const rows = Math.ceil(labels.length / columns);
                const columnX = [];
                const columnWidth = [];
                for (let index = 0; index < boxes.length; ++index) {
                    const box = boxes[index];
                    const column = Math.floor(index / rows);
                    if (index % rows === 0) {
                        columnX.push(box.x);
                        columnWidth.push(0);
                    }
                    compare(box.text, labels[index], listName);
                    compare(box.x, columnX[column], listName + " x of " + box.text);
                    compare(box.y, boxes[index % rows].y, listName + " y of " + box.text);
                    verify(!box.contentItem.truncated && box.width >= box.implicitWidth, listName + " cut: " + box.text);
                    columnWidth[column] = Math.max(columnWidth[column], box.width);
                }
                compare(columnX.length, columns, listName);
                for (let column = 1; column < columns; ++column)
                    compare(columnX[column] - (columnX[column - 1] + columnWidth[column - 1]), grid.columnSpacing, listName + " gap before column " + column);
                verify(grid.columnSpacing >= Theme.spacingLg * 3, listName + " spacing " + grid.columnSpacing);
                verify(right(grid) <= right(list), listName + ": grid ends at " + right(grid) + ", list at " + right(list));
                verify(right(list) <= dialog.width, listName + ": list ends at " + right(list) + ", window " + dialog.width);
            }
            dialog.advancedCardChoices = beforeCards;
            dialog.columnFilterChoices = beforeColumns;
            subTabs.currentIndex = 1;
            showTab(0);
        }

        // Owner 2026-12-09: main tabs match BrowserTabBar body font size so "Filtros avancados"
        // is not truncated at 800 px while every tab keeps one width and the window stays compact.
        function test_main_tabs_use_body_font_and_fit_without_truncation() {
            const tabs = named("preferencesTabs");
            Theme.fontSize = "normal";
            tryVerify(() => tabs.width > 0 && !isPolishScheduled(tabs), 5000);
            // CI 2026-12-10 (Linux): the window is as wide as the bar of whole titles unless the
            // screen is narrower (PreferencesDialog.qml minimumWidth); the offscreen screen is
            // 800 px and the DejaVu titles need more, so there the tabs share the bar and a title
            // may end in "...", as designed. The old guard (minimumWidth <= width) did not see
            // that cap. Not capped: no title is cut. Capped: every tab still one width.
            // Owner 2026-12-10 (P158 i): the window is 800 px (was the bar of whole titles), so a
            // title is cut only where its tab is narrower than it; the tab of the longest title
            // takes the rounding rest (was the last tab).
            let capped = false;
            for (let index = 0; index < tabs.count; ++index)
                capped = capped || tabs.itemAt(index).width < tabs.itemAt(index).implicitWidth;
            const numbers = " (minimumWidth " + dialog.minimumWidth + ", width " + dialog.width + ", availableScreenWidth " + dialog.availableScreenWidth + ")";
            if (Qt.platform.os === "windows") {
                verify(dialog.minimumWidth <= 800, "minimumWidth " + dialog.minimumWidth);
                verify(!capped, "a title wider than its tab" + numbers);
            }
            verify(dialog.minimumWidth <= dialog.width, "window under its minimum" + numbers);
            const first = tabs.itemAt(0).width;
            for (let index = 0; index < tabs.count; ++index) {
                const tab = tabs.itemAt(index);
                const detail = tab.text + ": tab " + tab.width + ", title " + tab.contentItem.implicitWidth + numbers;
                compare(tab.contentItem.font.pixelSize, Theme.fontSizeBody, tab.text);
                compare(tab.horizontalPadding, Theme.spacingSm, tab.text);
                if (!capped)
                    verify(!tab.contentItem.truncated, "truncated " + detail);
                else if (index !== dialog.roomiestTab)
                    compare(tab.width, first, "one width " + detail);
                else
                    verify(tab.width >= first && tab.width - first < tabs.count, "the longest title takes only the rounding rest " + detail);
            }
        }

        // Owner 2026-12-09 (agy review of the 22h04 capture): in Detalhes the check box lines at
        // the left and the lines of the width column at the right sit at the same heights (they
        // were 1 to 4 px apart: a check box was lower than a number box).
        // Owner 2026-12-10 (P158 h, H3): the lines are now "Mostrar detalhes" with "Largura dos
        // detalhes", the opened diagram with the width, the diagram below with the share.
        function test_details_two_columns_share_their_line_heights() {
            showTab(1);
            const shown = named("detailsRelationsShownCheck");
            const first = shown.parent.children[0];
            compare(first.text, "Mostrar detalhes");
            const column = named("detailsOptionsGrid");
            tryVerify(() => shown.visible && shown.height > 0 && !isPolishScheduled(column) && !isPolishScheduled(shown.parent), 5000);
            const middle = item => item.mapToItem(null, 0, item.height / 2).y;
            compare(middle(first), middle(named("detailsWidthModeCombo")));
            compare(middle(shown), middle(named("detailsWidthInput")));
            compare(middle(named("detailsRelationsBelowCheck")), middle(named("detailsWidthPercentInput")));
            showTab(0);
        }

        // Owner 2026-12-09 (rule 20; agy and omp reviews): "Escopo" of the SAM refresh is only
        // shown, so it is plain text at the x of the boxes, not a box that looks editable.
        function test_sam_scope_is_plain_text() {
            showTab(4);
            const scope = named("samScopeValue");
            tryVerify(() => scope.visible && scope.width > 0 && !isPolishScheduled(scope.parent), 5000);
            verify(scope.readOnly === undefined && scope.cursorPosition === undefined, "a label, not a field");
            compare(scope.font.pixelSize, Theme.fontSizeBody);
            // Owner 2026-12-10 (P158 f): the interval box sits in a row with its default, so the
            // x on screen is compared.
            compare(scope.mapToItem(null, 0, 0).x, named("samIntervalSpinBox").mapToItem(null, 0, 0).x);
            compare(scope.height, Theme.controlHeight);
            workflowsStub.samScope = "consulta";
            compare(scope.text, "consulta");
            workflowsStub.samScope = "";
            showTab(0);
        }

        // Owner 2026-12-10 (questionnaire P158, e and h): in Detalhes and in Atualizacao do SAM
        // no check box is left; each name is plain text in the body letter, the Nao/Sim boxes of
        // a part share one width, "Campos" and "Largura dos detalhes" share the width of their
        // longest text and show every text whole, and the SAM boxes are as wide as "Pagina".
        // "de onde saiu esse negrito para Habilitar atualizacao SAM? Isso esta errado."
        function test_details_and_sam_choices_are_plain_names_and_boxes_of_one_width() {
            const yesNo = ["Não", "Sim"];
            const parts = [[1, "detailsOptionsGrid", ["Mostrar detalhes", "Diagrama aberto ao iniciar", "Diagrama abaixo dos campos", "Campos", "Largura dos detalhes"]], [4, "preferencesSamRefreshSettings", ["Habilitar atualização SAM", "Executar automaticamente"]]];
            for (const [page, partName, names] of parts) {
                showTab(page);
                const part = named(partName);
                tryVerify(() => part.visible && part.width > 0 && !isPolishScheduled(part), 5000);
                const items = descendants(part);
                verify(!items.some(item => item.visible && item.checkState !== undefined), partName + " has a check box");
                for (const name of names) {
                    const label = items.find(item => item.visible && item.text === name && item.font !== undefined);
                    verify(label !== undefined, name);
                    verify(!label.font.bold, name);
                    compare(label.font.pixelSize, Theme.fontSizeBody, name);
                }
            }
            showTab(1);
            const switches = ["detailsVisibleCombo", "detailsRelationsShownCheck", "detailsRelationsBelowCheck"].map(name => named(name));
            for (const box of switches) {
                compare(box.model, yesNo, box.objectName);
                compare(box.width, switches[0].width, box.objectName);
            }
            const fields = named("detailsFieldsCombo");
            const mode = named("detailsWidthModeCombo");
            compare(mode.width, fields.width);
            for (const box of [fields, mode]) {
                for (let index = 0; index < box.count; ++index) {
                    choiceText.font = box.font;
                    choiceText.text = box.textAt(index);
                    verify(choiceText.advanceWidth <= box.contentItem.width, box.textAt(index));
                }
            }
            showTab(4);
            const page = named("preferencesSamPageMode");
            for (const name of ["samRefreshEnabledCheck", "samAutoRefreshCombo"]) {
                const box = named(name);
                compare(box.model, yesNo, name);
                compare(box.width, page.width, name);
                compare(box.mapToItem(null, 0, 0).x, page.mapToItem(null, 0, 0).x, name);
            }
            showTab(0);
        }

        // Owner 2026-12-16 15h4x (questionnaire option (b), rule 99 of the UI checklist): the two
        // diagram labels stay on one line whenever their one-line width fits the room the tab gives
        // them; only a wider font may wrap them, and the options stay inside the tab (Codex review).
        function test_details_diagram_labels_stay_on_one_line_when_they_fit() {
            showTab(1);
            const part = named("detailsOptionsGrid");
            tryVerify(() => part.visible && part.width > 0 && !isPolishScheduled(part), 5000);
            const tab = part.parent.parent;
            verify(tab.leftLabelRoom > 0, "room " + tab.leftLabelRoom);
            for (const name of ["Diagrama aberto ao iniciar", "Diagrama abaixo dos campos"]) {
                const label = descendants(part).find(item => item.visible && item.text === name && item.lineCount !== undefined);
                verify(label !== undefined, name);
                if (Math.ceil(label.implicitWidth) <= tab.leftLabelRoom)
                    compare(label.lineCount, 1, name + ": " + Math.ceil(label.implicitWidth) + " px fit the room of " + tab.leftLabelRoom + " px");
            }
            verify(part.implicitWidth <= part.parent.width + 0.5, "options " + part.implicitWidth + " px in " + part.parent.width + " px");
            showTab(0);
        }

        // P157 (12): every selection box of the Aparencia tab shares Theme.controlHeight across
        // all font sizes instead of varying with displayed text or vertical padding.
        function test_appearance_selection_boxes_share_theme_control_height() {
            showTab(0);
            const names = ["preferencesThemeCombo", "preferencesMainLayout", "preferencesDensityCombo", "preferencesFiltersVisible", "preferencesFontSize"];
            const combos = names.map(name => named(name));
            const savedFontSize = Theme.fontSize;
            try {
                for (const size of ["small", "normal", "large", "larger"]) {
                    Theme.fontSize = size;
                    tryVerify(() => combos.every(combo => combo.visible && combo.height > 0) && !isPolishScheduled(combos[0].parent), 5000, size);
                    for (const combo of combos) {
                        compare(combo.height, Theme.controlHeight, size + " " + combo.objectName);
                        compare(combo.height, combos[0].height, size + " " + combo.objectName);
                    }
                }
            } finally {
                Theme.fontSize = savedFontSize;
            }
        }

        // P145 (5): below 400 px high, SamRefreshDialog scrolls its settings inside a clipped
        // Flickable so "Atualizar agora" and "Fechar" stay below it without overlapping.
        function test_sam_refresh_dialog_scrolls_without_overlapping_footer_below_400px() {
            const samDialog = createTemporaryObject(samRefreshDialogComponent, scene, {
                "workflowViewModel": workflowsStub,
                "minimumHeight": 320,
                "height": 320
            });
            verify(samDialog !== null);
            samDialog.show();
            try {
                tryVerify(() => samDialog.visible, 5000);
                const scroll = findChild(samDialog, "samRefreshDialogScroll");
                const nowButton = findChild(samDialog, "samRefreshDialogNowButton");
                const closeButton = findChild(samDialog, "samRefreshDialogCloseButton");
                verify(scroll !== null && nowButton !== null && closeButton !== null);
                tryVerify(() => scroll.height > 0 && nowButton.height > 0 && !isPolishScheduled(scroll.parent), 5000);
                compare(samDialog.height, 320);
                verify(scroll.clip);
                verify(scroll.contentHeight > scroll.height, "expected scroll below 400 px: content " + scroll.contentHeight + ", viewport " + scroll.height);
                const scrollBottom = scroll.mapToItem(samDialog.contentItem, 0, scroll.height).y;
                const nowTop = nowButton.mapToItem(samDialog.contentItem, 0, 0).y;
                const nowBottom = nowButton.mapToItem(samDialog.contentItem, 0, nowButton.height).y;
                verify(scrollBottom + Theme.gap <= nowTop, "scroll ends at " + scrollBottom + ", button starts at " + nowTop);
                verify(nowBottom <= samDialog.height - Theme.cardGap, "button ends at " + nowBottom + ", dialog " + samDialog.height);
                compare(nowButton.width, closeButton.width);
                compare(nowButton.height, closeButton.height);
            } finally {
                samDialog.close();
            }
        }

        // Owner 2026-12-16 (P179 (2)): every Preferences tab uses the two standard box widths
        // from Theme (settingsBoxWidth and settingsWideBoxWidth). In Detalhes, Campos matches
        // the Sim/Nao boxes and Largura dos detalhes matches Largura detalhes and Proporcao.
        function test_preferences_boxes_use_standardized_theme_widths() {
            const groups = [[0, Theme.settingsWideBoxWidth, ["preferencesThemeCombo", "preferencesMainLayout", "preferencesDensityCombo", "preferencesFiltersVisible", "preferencesFontSize"]], [1, Theme.settingsBoxWidth, ["detailsVisibleCombo", "detailsRelationsShownCheck", "detailsRelationsBelowCheck", "detailsFieldsCombo", "detailsWidthModeCombo", "detailsWidthInput", "detailsWidthPercentInput"]], [4, Theme.settingsBoxWidth, ["preferencesSamPageMode", "preferencesSamZoom", "preferencesSamColumnPercent", "samRefreshEnabledCheck", "samAutoRefreshCombo", "samIntervalSpinBox"]], [5, Theme.settingsWideBoxWidth, ["preferencesAnalyticsTab", "preferencesAnalyticsDashboardPeriod", "preferencesAnalyticsCustomPeriod", "preferencesAnalyticsMetric", "preferencesAnalyticsGrain", "preferencesAnalyticsBreakdownDivision", "preferencesAnalyticsBreakdownSector", "preferencesAnalyticsBreakdownPerson", "preferencesAnalyticsPersonRole", "preferencesAnalyticsCategorySort", "preferencesAnalyticsLegend", "preferencesAnalyticsQuickReports", "preferencesAnalyticsHideZeroCategories", "preferencesAnalyticsHideZeroSeries", "preferencesAnalyticsIncludeEmptyPeople", "preferencesAnalyticsListZeroValues", "preferencesAnalyticsChartTable"]], [6, Theme.settingsBoxWidth, ["preferencesImportRowsPerChunk", "preferencesImportBusyWait"]]];
            const distinctWidths = [];
            for (const [page, expectedWidth, names] of groups) {
                showTab(page);
                for (const name of names) {
                    const box = named(name);
                    tryVerify(() => box.visible && box.width > 0 && !isPolishScheduled(box.parent), 5000, name);
                    compare(box.width, expectedWidth, name);
                    if (distinctWidths.indexOf(box.width) < 0)
                        distinctWidths.push(box.width);
                }
            }
            verify(distinctWidths.length >= 2 && distinctWidths.length <= 4, "expected 2..4 standard box widths, got " + distinctWidths);
            // P181 (2), owner 2026-12-16 ("linhas por pagina em tabela esta muito muito largo ... deve
            // diminuir"): the page size box takes the width its values need, no longer settingsBoxWidth.
            showTab(2);
            const pageSize = named("preferencesPageSize");
            tryVerify(() => pageSize.visible && pageSize.width > 0 && !isPolishScheduled(pageSize.parent), 5000, "preferencesPageSize");
            compare(pageSize.width, pageSize.implicitWidth, "preferencesPageSize");
            verify(pageSize.width < Theme.settingsBoxWidth, "preferencesPageSize " + pageSize.width);
            showTab(1);
            const grid = named("detailsOptionsGrid");
            tryVerify(() => grid.visible && grid.implicitWidth <= grid.parent.width, 5000, "details grid " + grid.implicitWidth + " > " + grid.parent.width);
            showTab(0);
        }

        // Owner 2026-12-17 (P186): DetailsFieldOrderList grows its label column to the widest
        // field name up to half the list width, keeping Theme.detailsLabelWidth as minimum.
        function test_details_field_order_label_width_grows_to_fit_and_caps_at_half_list() {
            showTab(1);
            const view = named("detailsFieldOrderList");
            tryVerify(() => view.visible && view.width > 0 && view.count === 20 && rowsOnScreen(view).length > 0, 5000);
            const limit = Math.floor(view.width * scene.detailsLabelMaxShare);
            verify(limit > Theme.detailsLabelWidth + 2 * scene.labelProbeMarginPx, "limit " + limit);

            const firstRow = rowsOnScreen(view)[0];
            verify(firstRow !== undefined);
            const firstLabel = findChild(firstRow, "detailsFieldName");
            verify(firstLabel !== null);

            choiceText.font = firstLabel.font;
            let mediumName = "Grau de Prioridade Planejamento";
            choiceText.text = mediumName;
            while (choiceText.advanceWidth <= Theme.detailsLabelWidth + scene.labelProbeMarginPx) {
                mediumName += "x";
                choiceText.text = mediumName;
            }
            verify(choiceText.advanceWidth < limit - scene.labelProbeMarginPx, "mediumName width " + choiceText.advanceWidth + " >= limit " + limit);

            fieldOrderStub.insert(0, {
                "fieldKey": "probe_long_field",
                "fieldLabel": mediumName,
                "fieldWholeLabel": mediumName,
                "fieldOrdered": true
            });
            try {
                view.positionViewAtBeginning();
                waitForItemPolished(view);
                tryVerify(() => {
                    const row = rowsOnScreen(view)[0];
                    const label = row ? findChild(row, "detailsFieldName") : null;
                    return label !== null && label.text === mediumName && !label.truncated && label.width > Theme.detailsLabelWidth && label.width <= limit;
                }, 5000, "medium field name must fit unelided below half list width");

                fieldOrderStub.setProperty(0, "fieldLabel", "W".repeat(scene.longNameLength));
                tryVerify(() => {
                    const row = rowsOnScreen(view)[0];
                    const label = row ? findChild(row, "detailsFieldName") : null;
                    return label !== null && label.width === limit && label.truncated;
                }, 5000, "300-character field name must be cut at half list width");
            } finally {
                fieldOrderStub.remove(0);
                showTab(0);
            }
        }

        // Owner 2026-12-17 (P186): ColumnConfigList fits names wider than 190 px within its
        // hard limit (Theme.columnConfigLabelWidth) and cuts a 300-character name at that limit.
        function test_column_config_label_width_stays_within_limit_and_cuts_long_names() {
            showTab(2);
            const view = named("columnConfigRows");
            tryVerify(() => view.visible && view.width > 0 && view.count === 20 && rowsOnScreen(view).length > 0, 5000);
            const limit = Theme.columnConfigLabelWidth;
            verify(limit > Theme.detailsLabelWidth);

            const firstRow = rowsOnScreen(view)[0];
            verify(firstRow !== undefined);
            const firstLabel = findChild(firstRow, "columnDisplayLabel");
            verify(firstLabel !== null);

            choiceText.font = firstLabel.font;
            let mediumName = "Coluna extensa";
            choiceText.text = mediumName;
            while (choiceText.advanceWidth <= Theme.detailsLabelWidth + scene.columnProbeMarginPx) {
                mediumName += "a";
                choiceText.text = mediumName;
            }
            verify(choiceText.advanceWidth > Theme.detailsLabelWidth && choiceText.advanceWidth < limit, "mediumName width " + choiceText.advanceWidth + " not in (190, " + limit + ")");

            columnsStub.insert(0, {
                "columnKey": "probe_long_col",
                "columnLabel": mediumName,
                "columnWholeLabel": mediumName,
                "columnVisible": true,
                "columnVisibilityChangeEnabled": true,
                "columnWidth": 100,
                "columnDefaultWidth": 132
            });
            try {
                view.positionViewAtBeginning();
                waitForItemPolished(view);
                tryVerify(() => {
                    const row = rowsOnScreen(view)[0];
                    const label = row ? findChild(row, "columnDisplayLabel") : null;
                    return label !== null && label.text === mediumName && !label.truncated && label.width <= limit;
                }, 5000, "medium column name must fit unelided within limit");

                columnsStub.setProperty(0, "columnLabel", "W".repeat(scene.longNameLength));
                tryVerify(() => {
                    const row = rowsOnScreen(view)[0];
                    const label = row ? findChild(row, "columnDisplayLabel") : null;
                    return label !== null && label.width === limit && label.truncated;
                }, 5000, "300-character column name must be cut at limit");
            } finally {
                columnsStub.remove(0);
                showTab(0);
            }
        }
    }
}
