// Qt Quick Test of the per-column filter lines (owner 2026-12-03, AreasLab section 8): each line is
// the column name and one box with the typed text and the clear and apply icons; the names take the
// widest width and two lines sit side by side when the panel has room for them.
import QtQuick
import QtTest
import SsaConsultaRapida
import "../components" as Components

// The panel sits beside the TestCase, not inside it: a TestCase is invisible and its children get
// no mouse events.
Item {
    id: scene
    width: 900
    height: 300

    QtObject {
        id: filterStandIn
        property int focusColumnRequest: 0
        property string columnKey: ""
        property int resetCalls: 0
        function resetFilters() {
            resetCalls += 1;
        }
    }

    QtObject {
        id: columnStandIn
        property var rows: []
        property int activeFilterCount: 0
        property var calls: []
        function applyFilterFor(key, value) {
            calls = calls.concat([["apply", key, value]]);
            return true;
        }
        function clearFilterFor(key) {
            calls = calls.concat([["clear", key]]);
            return true;
        }
    }

    Components.ColumnFilterPanel {
        id: panel
        width: scene.width
        height: scene.height
        filterViewModel: filterStandIn
        columnViewModel: columnStandIn
    }

    TestCase {
        name: "ColumnFilterLines"
        when: windowShown

        function lineAt(index) {
            return findChild(panel, "columnFilterLines").itemAt(index);
        }

        function partOf(index, name) {
            return findChild(lineAt(index), name);
        }

        function typeText(text) {
            for (const letter of text)
                keyClick(letter);
        }

        // What the view model does when a column filter changes: a new list with the new value.
        function setFirstValue(value) {
            const rows = columnStandIn.rows.slice();
            rows[0] = Object.assign({}, rows[0], {
                "value": value
            });
            columnStandIn.rows = rows;
        }

        function init() {
            panel.width = scene.width;
            panel.height = scene.height;
            findChild(panel, "columnFilterList").contentY = 0;
            columnStandIn.calls = [];
            // Emptied first so every test starts from new lines, with nothing typed.
            columnStandIn.rows = [];
            columnStandIn.rows = [
                {
                    "key": "situacao",
                    "label": "Situacao",
                    "value": ""
                },
                {
                    "key": "responsavel_execucao",
                    "label": "Responsavel execucao",
                    "value": "APV"
                },
                {
                    "key": "setor_executor",
                    "label": "Setor executor",
                    "value": ""
                }
            ];
            // New lines start at 0,0 until the grid places them: a click before that lands on
            // the first line.
            tryVerify(() => lineAt(1) !== null && (lineAt(1).x > 0 || lineAt(1).y > 0));
        }

        function cleanup() {
            panel.hiddenColumns = [];
            panel.lineOrder = [];
            panel.revealedKey = "";
        }

        function descendants(item) {
            let found = [];
            for (const child of item.children)
                found = found.concat([child], descendants(child));
            return found;
        }

        // Owner 2026-12-07 (icons where an icon fits, no text buttons) and 2026-12-09 ("porque o
        // botao limpar todos ficou imune a alteracoes por simbolos svg"): the panel has no text
        // button; "Limpar todos" is the drawing and the hint of the clear button of the applied
        // filters, and it clears every filter.
        // Pictures of 2026-12-28: in a band with no room for the list its lines were drawn over the
        // whole window, because a frame of no height clips nothing.
        function test_a_list_with_no_room_draws_nothing() {
            const list = findChild(panel, "columnFilterList");
            compare(list.opacity, 1);
            panel.height = 20;
            tryVerify(() => list.height < 1);
            compare(list.opacity, 0);
            panel.height = scene.height;
            tryVerify(() => list.height > 1);
            compare(list.opacity, 1);
        }

        function test_the_panel_has_icons_and_no_text_button() {
            columnStandIn.activeFilterCount = 1;
            const textButtons = descendants(panel).filter(item => item.visible && item.danger !== undefined && item.secondary !== undefined && item.symbol === undefined && typeof item.text === "string" && item.text.length > 0);
            compare(textButtons.map(item => item.text), []);
            const clearAll = findChild(panel, "columnFilterClearAll");
            verify(clearAll !== null);
            compare(clearAll.symbol, "close");
            compare(clearAll.hint, "Limpar todos os filtros");
            filterStandIn.resetCalls = 0;
            mouseClick(clearAll);
            compare(filterStandIn.resetCalls, 1);
            columnStandIn.activeFilterCount = 0;
        }

        // Owner 2026-12-06 ("Campos..." as in the advanced filters): a hidden line goes away; that
        // it stays while its filter is active is a design choice 2026-12-06, not asked to the
        // owner; the list offers every line with its name.
        function test_a_hidden_line_goes_away_unless_its_filter_is_active() {
            compare(panel.columnChoices.map(choice => choice.key + "=" + choice.label), ["situacao=Situacao", "responsavel_execucao=Responsavel execucao", "setor_executor=Setor executor"]);
            panel.hiddenColumns = ["responsavel_execucao", "setor_executor"];
            verify(lineAt(0).visible);
            verify(lineAt(1).visible, "kept by its filter APV");
            verify(!lineAt(2).visible);
            compare(panel.shownKeys, ["situacao", "responsavel_execucao"]);

            const rows = columnStandIn.rows.slice();
            rows[2] = Object.assign({}, rows[2], {
                "value": "IEE3"
            });
            columnStandIn.rows = rows;
            verify(lineAt(2).visible);
            compare(panel.shownKeys, ["situacao", "responsavel_execucao", "setor_executor"]);

            panel.hiddenColumns = [];
            verify(lineAt(0).visible && lineAt(1).visible && lineAt(2).visible);
        }

        // "Filtrar por esta coluna" from the table header reaches a hidden line too.
        function test_a_focus_request_shows_and_focuses_a_hidden_line() {
            panel.hiddenColumns = ["setor_executor"];
            verify(!lineAt(2).visible);
            filterStandIn.columnKey = "setor_executor";
            filterStandIn.focusColumnRequest += 1;
            tryVerify(() => lineAt(2).visible && partOf(2, "columnFilterLineInput").activeFocus);
        }

        // Unchecking a header-revealed column in "Campos..." hides its line again.
        function test_hiding_a_revealed_column_clears_revealed_key() {
            filterStandIn.columnKey = "setor_executor";
            filterStandIn.focusColumnRequest += 1;
            tryVerify(() => panel.revealedKey === "setor_executor" && lineAt(2).visible);
            panel.hiddenColumns = ["setor_executor"];
            compare(panel.revealedKey, "");
            verify(!lineAt(2).visible);
        }

        function test_the_box_holds_the_field_and_the_two_icons_with_their_hints() {
            const box = partOf(0, "columnFilterLineBox");
            const field = partOf(0, "columnFilterLineInput");
            const clear = partOf(0, "columnFilterLineClear");
            const apply = partOf(0, "columnFilterLineApply");
            verify(box !== null && field !== null && clear !== null && apply !== null);
            compare(clear.hint, "Limpar");
            compare(apply.hint, "Aplicar");
            verify(String(clear.icon.source).endsWith("/icons/backspace.svg"), String(clear.icon.source));
            verify(String(apply.icon.source).endsWith("/icons/enter.svg"), String(apply.icon.source));
            compare(clear.width, Theme.iconBoxSmall);
            compare(apply.width, Theme.iconBoxSmall);
            compare(field.placeholderText, "Filtro");
            compare(field.background.border.width, 0);
            tryCompare(box, "height", Theme.filterRowHeight);
            // Field, then clear, then apply, the last one a margin away from the corner.
            tryVerify(() => Math.abs(apply.mapToItem(box, apply.width, 0).x - (box.width - Theme.spacingSm)) < 1);
            verify(field.mapToItem(box, field.width, 0).x <= clear.mapToItem(box, 0, 0).x);
            verify(clear.mapToItem(box, 0, 0).x < apply.mapToItem(box, 0, 0).x);
        }

        function test_enter_and_the_apply_icon_send_the_typed_text_with_the_same_call() {
            const field = partOf(0, "columnFilterLineInput");
            const apply = partOf(0, "columnFilterLineApply");
            verify(!apply.enabled);
            lineAt(0).focusInput();
            tryVerify(() => field.activeFocus);
            typeText("ste");
            verify(apply.enabled);
            keyClick(Qt.Key_Return);
            compare(columnStandIn.calls, [["apply", "situacao", "ste"]]);
            mouseClick(apply);
            compare(columnStandIn.calls, [["apply", "situacao", "ste"], ["apply", "situacao", "ste"]]);
        }

        // The click must not take the focus from the field: the applied value would come back over
        // the typed text and be sent instead of it.
        function test_the_apply_icon_sends_the_text_typed_over_an_applied_value() {
            const field = partOf(1, "columnFilterLineInput");
            compare(field.text, "APV");
            lineAt(1).focusInput();
            tryVerify(() => field.activeFocus);
            typeText("ste");
            compare(field.text, "ste");
            mouseClick(partOf(1, "columnFilterLineApply"));
            compare(columnStandIn.calls, [["apply", "responsavel_execucao", "ste"]]);
            verify(field.activeFocus);
        }

        function test_the_clear_icon_empties_the_field_and_clears_the_column() {
            const field = partOf(1, "columnFilterLineInput");
            compare(field.text, "APV");
            mouseClick(partOf(1, "columnFilterLineClear"));
            compare(field.text, "");
            compare(columnStandIn.calls, [["clear", "responsavel_execucao"]]);
        }

        // A value changed elsewhere (cell menu, undo, another tab) reaches the line already built.
        function test_a_changed_value_reaches_the_same_line_without_building_it_again() {
            const first = lineAt(0);
            setFirstValue("=SCA");
            verify(lineAt(0) === first);
            compare(partOf(0, "columnFilterLineInput").text, "=SCA");
        }

        // A clear that nothing confirms (the column had no filter) must not leave the field deaf to
        // the next value.
        function test_after_an_unconfirmed_clear_the_field_follows_the_next_value() {
            mouseClick(partOf(0, "columnFilterLineClear"));
            compare(columnStandIn.calls, [["clear", "situacao"]]);
            setFirstValue("=SCA");
            compare(partOf(0, "columnFilterLineInput").text, "=SCA");
        }

        function test_the_border_turns_accent_while_the_field_has_a_value() {
            compare(partOf(0, "columnFilterLineBox").border.color, Theme.border);
            compare(partOf(1, "columnFilterLineBox").border.color, Theme.accent);
            lineAt(0).focusInput();
            tryVerify(() => partOf(0, "columnFilterLineInput").activeFocus);
            typeText("s");
            compare(partOf(0, "columnFilterLineBox").border.color, Theme.accent);
        }

        function test_the_names_take_the_widest_width_so_the_boxes_line_up() {
            const shortName = partOf(0, "columnFilterLineLabel");
            const longName = partOf(1, "columnFilterLineLabel");
            tryVerify(() => shortName.width === longName.width && longName.width > 0);
            verify(shortName.width > shortName.implicitWidth);
            verify(!longName.truncated);
            compare(partOf(0, "columnFilterLineBox").x, partOf(1, "columnFilterLineBox").x);
        }

        function test_two_lines_sit_side_by_side_when_they_fit_and_stack_when_not() {
            const grid = findChild(panel, "columnFilterGrid");
            tryVerify(() => grid.lineWidth > 0);
            const frame = panel.width - grid.width;
            panel.width = frame + 2 * grid.lineWidth + grid.columnSpacing + 1;
            tryCompare(grid, "columns", 2);
            tryVerify(() => lineAt(1).y === lineAt(0).y && lineAt(1).x > lineAt(0).x + lineAt(0).width);

            panel.width = frame + 2 * grid.lineWidth + grid.columnSpacing - 1;
            tryCompare(grid, "columns", 1);
            tryVerify(() => lineAt(1).x === lineAt(0).x && lineAt(1).y > lineAt(0).y + lineAt(0).height);
        }

        function test_a_focus_request_focuses_the_line_and_brings_it_into_view() {
            const list = findChild(panel, "columnFilterList");
            // Two lines a row: the third one is on the second row, out of a list one row high.
            tryVerify(() => lineAt(2).y > 0);
            panel.height = panel.height - list.height + lineAt(0).height;
            tryCompare(list, "height", lineAt(0).height);
            filterStandIn.columnKey = "setor_executor";
            filterStandIn.focusColumnRequest += 1;
            tryVerify(() => partOf(2, "columnFilterLineInput").activeFocus);
            const line = lineAt(2);
            verify(list.contentY <= line.y && line.y + line.height <= list.contentY + list.height);
        }

        // P190 (3): revealing a hidden line on a focus request polishes the grid before scrolling,
        // so the newly visible line lands inside the list viewport with focus.
        function test_a_focus_request_reveals_a_hidden_line_and_brings_it_into_view() {
            const list = findChild(panel, "columnFilterList");
            panel.hiddenColumns = ["setor_executor"];
            verify(!lineAt(2).visible);
            tryVerify(() => lineAt(0).height > 0 && list.height > 0);
            panel.height = panel.height - list.height + lineAt(0).height;
            tryCompare(list, "height", lineAt(0).height);
            filterStandIn.columnKey = "setor_executor";
            filterStandIn.focusColumnRequest += 1;
            const line = lineAt(2);
            verify(line.visible);
            tryVerify(() => partOf(2, "columnFilterLineInput").activeFocus);
            verify(line.y > 0);
            verify(list.contentY <= line.y && line.y + line.height <= list.contentY + list.height);
        }

        // Owner 2026-12-14: a short name sits right-aligned inside the shared label column,
        // Theme.gap away from its box (design choice, not asked to the owner).
        function test_a_short_name_sits_next_to_its_box() {
            const label = partOf(0, "columnFilterLineLabel");
            const box = partOf(0, "columnFilterLineBox");
            verify(label !== null && box !== null);
            compare(label.horizontalAlignment, Text.AlignRight);
            tryVerify(() => label.width > 0 && label.contentWidth > 0 && label.contentWidth < label.width);
            tryVerify(() => Math.abs(box.x - (label.x + label.width) - Theme.gap) <= 1);
        }

        // Owner 2026-12-14: keep the two per-column filter columns as far apart as the
        // two-column choice list (Theme.listColumnGap).
        function test_the_two_columns_keep_the_list_gap() {
            const grid = findChild(panel, "columnFilterGrid");
            verify(grid !== null);
            compare(grid.columnSpacing, Theme.listColumnGap);
            tryVerify(() => grid.lineWidth > 0);
            const frame = panel.width - grid.width;
            panel.width = Math.max(scene.width, frame + 2 * grid.lineWidth + Theme.listColumnGap + 2);
            tryCompare(grid, "columns", 2);
            tryVerify(() => lineAt(1).y === lineAt(0).y && Math.abs(lineAt(1).x - (lineAt(0).x + lineAt(0).width) - Theme.listColumnGap) <= 1);
        }

        // Owner 2026-12-14: a line hidden in "Campos" does not widen the shared label column.
        function test_a_hidden_line_does_not_widen_the_names() {
            const grid = findChild(panel, "columnFilterGrid");
            verify(grid !== null);
            tryVerify(() => grid.labelWidth > 0 && lineAt(1).labelImplicitWidth > lineAt(2).labelImplicitWidth);
            const hiddenWidth = lineAt(1).labelImplicitWidth;
            const rows = columnStandIn.rows.slice();
            rows[1] = Object.assign({}, rows[1], {
                "value": ""
            });
            columnStandIn.rows = rows;
            panel.hiddenColumns = ["responsavel_execucao"];
            tryVerify(() => !lineAt(1).visible && lineAt(0).visible && lineAt(2).visible);
            const expected = Math.max(lineAt(0).labelImplicitWidth, lineAt(2).labelImplicitWidth);
            tryCompare(grid, "labelWidth", expected);
            verify(grid.labelWidth < hiddenWidth);
            tryVerify(() => Math.abs(partOf(0, "columnFilterLineLabel").width - expected) <= 1);
        }

        // P181 (3): lineOrder puts a later key first on screen, and a focus request from the table
        // header still focuses the requested column's line at its new position.
        function test_line_order_moves_later_key_first_and_focus_reaches_its_line() {
            panel.lineOrder = ["setor_executor", "situacao"];
            compare(panel.columnChoices.map(choice => choice.key), ["setor_executor", "situacao", "responsavel_execucao"]);
            compare(panel.shownKeys, ["setor_executor", "situacao", "responsavel_execucao"]);
            tryVerify(() => lineAt(0).row.key === "setor_executor" && lineAt(0).x === 0 && lineAt(0).y === 0, 5000);
            compare(partOf(0, "columnFilterLineLabel").text, "Setor executor");
            compare(lineAt(1).row.key, "situacao");
            compare(lineAt(2).row.key, "responsavel_execucao");

            filterStandIn.columnKey = "situacao";
            filterStandIn.focusColumnRequest += 1;
            tryVerify(() => partOf(1, "columnFilterLineInput").activeFocus, 5000);
            verify(!partOf(0, "columnFilterLineInput").activeFocus);

            filterStandIn.columnKey = "setor_executor";
            filterStandIn.focusColumnRequest += 1;
            tryVerify(() => partOf(0, "columnFilterLineInput").activeFocus, 5000);
        }
    }
}
