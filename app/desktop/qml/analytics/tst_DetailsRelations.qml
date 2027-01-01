// Qt Quick Test of the details relations box and the compact fields (owner 2026-12-03, A01 to
// A04): no "Relacoes (N)" title; graph, pager and show/hide inside the box at its top right; the
// compact fields in a real grid where the values of a column start at the same x. Owner
// 2026-12-08 (questionnaire 11 to 14): in the compact grid only, the columns follow the choice,
// the labels take the widest label on one line, the lines are soft and continuous, and a long
// text takes a whole row with the cell before it stretched.
import QtQuick
import QtQuick.Layouts
import QtTest
import SsaConsultaRapida
import "../components" as Components

// The views sit beside the TestCase, not inside it: a TestCase is invisible and its children get
// no mouse events.
Item {
    id: scene
    width: 1120
    height: 960

    ListModel {
        id: fieldsModel
        property var labels: ["Numero SSA", "Situacao", "Setor executor", "Prioridade", "Descricao SSA", "Responsavel execucao", "Data emissao", "Local", "Emissor"]
        // What the compact grid reads besides the labels: the keys of the rows, the labels of
        // every field a record can show and the hidden fields the panel hands over.
        property var keys: ["numero_ssa", "situacao", "setor_executor", "grau_prioridade_planejamento", "descricao_ssa", "responsavel_execucao", "data_emissao", "localizacao", "emissor"]
        property var allLabels: labels.concat(["Derivada da SSA", "Resp. Programacao"])
        property var hiddenFields: []
        ListElement {
            key: "numero_ssa"
            label: "Numero SSA"
            value: "202600002"
        }
        ListElement {
            key: "situacao"
            label: "Situacao"
            value: "SEX"
        }
        ListElement {
            key: "setor_executor"
            label: "Setor executor"
            value: "IEE3"
        }
        ListElement {
            key: "grau_prioridade_planejamento"
            label: "Prioridade"
            value: "Programavel"
        }
        ListElement {
            key: "descricao_ssa"
            label: "Descricao SSA"
            value: "TROCAR O DISJUNTOR DO PAINEL DE SERVICOS AUXILIARES DA UNIDADE GERADORA 3 E CONFERIR O AJUSTE DAS PROTECOES"
        }
        // Short field (one cell) with a value wider than a cell: it wraps inside its cell.
        ListElement {
            key: "responsavel_execucao"
            label: "Responsavel execucao"
            value: "DANILO NADAL DE OLIVEIRA SANTOS PEREIRA DA SILVA"
        }
        ListElement {
            key: "data_emissao"
            label: "Data emissao"
            value: "2026-11-20"
        }
        ListElement {
            key: "localizacao"
            label: "Local"
            value: "UHE"
        }
        ListElement {
            key: "emissor"
            label: "Emissor"
            value: "MARIA"
        }
    }

    QtObject {
        id: relationsViewModel
        property var relations: [
            {
                "ssa": "202600001",
                "role": "parent",
                "status": "SPG"
            },
            {
                "ssa": "202600002",
                "role": "current",
                "status": "SEX"
            },
            {
                "ssa": "202600003",
                "role": "child",
                "status": ""
            }
        ]
        property int relationCount: relations.length
        property bool relationLoading: false
        property string relationError: ""
        property string selectedSsaNumber: "202600002"
        property int currentRelationIndex: 1
        property bool canSelectPreviousRelation: true
        property bool canSelectNextRelation: true
        property int previousCalls: 0
        property int nextCalls: 0
        property var fields: fieldsModel
        property int fieldCount: fieldsModel.count
        function selectPreviousRelation() {
            previousCalls += 1;
        }
        function selectNextRelation() {
            nextCalls += 1;
        }
    }

    ColumnLayout {
        width: 700
        spacing: Theme.gap

        Components.DetailsRelationNavigator {
            id: navigator
            viewModel: relationsViewModel
            collapsible: true
            onCollapseToggled: navigator.collapsed = !navigator.collapsed
        }

        Components.DetailsRelationNavigator {
            id: plainNavigator
            viewModel: relationsViewModel
        }
    }

    Components.DetailsPanel {
        id: listPanel
        y: 140
        width: scene.width
        height: 320
        viewModel: relationsViewModel
    }

    Components.DetailsPanel {
        id: compactPanel
        y: 470
        width: scene.width
        height: 480
        viewModel: relationsViewModel
        compactFields: true
    }

    SignalSpy {
        id: graphSpy
        target: navigator
        signalName: "graphWindowRequested"
    }

    SignalSpy {
        id: collapseSpy
        target: navigator
        signalName: "collapseToggled"
    }

    Component {
        id: toggleablePanelComponent

        Components.DetailsPanel {
            width: scene.width
            height: 320
            viewModel: relationsViewModel
            compactToggleable: true
            onCompactFieldsToggled: compactFields = !compactFields
        }
    }

    TestCase {
        name: "DetailsRelations"
        when: windowShown

        // The compact grid as the scene starts it: cleanup() waits for it again.
        property real startGridWidth: 0
        property int startGridColumns: 0

        // The compact cells by row of the model.
        function compactCells() {
            const cells = [];
            for (const value of collect(compactPanel, "detailsFieldValue", []))
                cells[value.parent.parent.index] = value.parent.parent;
            return cells;
        }

        function compactGrid() {
            return compactCells()[0].parent;
        }

        function initTestCase() {
            tryVerify(() => collect(compactPanel, "detailsFieldValue", []).length === 9);
            const grid = compactGrid();
            tryVerify(() => !isPolishScheduled(grid));
            startGridWidth = grid.width;
            startGridColumns = grid.columns;
        }

        function cleanup() {
            compactPanel.width = scene.width;
            compactPanel.compactColumnsChoice = 0;
            compactPanel.density = "normal";
            compactPanel.hiddenFields = null;
            fieldsModel.setProperty(1, "value", "SEX");
            const grid = compactGrid();
            tryVerify(() => grid.width === startGridWidth && grid.columns === startGridColumns && !isPolishScheduled(grid));
        }

        function collect(item, name, found) {
            if (item.objectName === name && item.visible)
                found.push(item);
            for (const child of item.children)
                collect(child, name, found);
            return found;
        }

        function textsContaining(item, fragment, found) {
            if (typeof item.text === "string" && item.text.indexOf(fragment) >= 0)
                found.push(item.text);
            for (const child of item.children)
                textsContaining(child, fragment, found);
            return found;
        }

        function within(control, box) {
            const p = control.mapToItem(box, 0, 0);
            return p.x >= 0 && p.y >= 0 && p.x + control.width <= box.width && p.y + control.height <= box.height;
        }

        function numberRow(panel) {
            for (const value of collect(panel, "detailsFieldValue", [])) {
                if (value.text === "202600002")
                    return value.parent;
            }
            return null;
        }

        function init() {
            navigator.collapsed = false;
            listPanel.relationsCollapsed = false;
            relationsViewModel.relationError = "";
            relationsViewModel.previousCalls = 0;
            relationsViewModel.nextCalls = 0;
            graphSpy.clear();
            collapseSpy.clear();
        }

        function test_no_relations_title_anywhere() {
            for (const panel of [listPanel, compactPanel]) {
                const box = findChild(panel, "detailsRelationNavigator");
                verify(box !== null);
                tryVerify(() => box.visible);
                compare(textsContaining(panel, "Relacoes (", []).length, 0);
            }
        }

        function test_controls_sit_inside_the_box_at_its_right() {
            const graph = findChild(navigator, "detailsGraphButton");
            const pager = findChild(navigator, "detailsRelationPager");
            const toggle = findChild(navigator, "detailsRelationsToggle");
            verify(graph !== null && pager !== null && toggle !== null);
            for (const control of [graph, pager, toggle]) {
                verify(control.visible, control.objectName);
                verify(within(control, navigator), control.objectName);
                verify(control.mapToItem(navigator, 0, 0).x >= navigator.width / 2, control.objectName);
            }
            // Owner 2026-12-26: two lines, with the pager in the lower one.
            tryVerify(() => pager.mapToItem(navigator, 0, 0).y >= graph.mapToItem(navigator, 0, graph.height).y);
            verify(graph.mapToItem(navigator, 0, 0).x < toggle.mapToItem(navigator, 0, 0).x);
            // The nodes take the width left of the controls.
            tryVerify(() => findChild(navigator, "relationNode-2") !== null);
            const lastNode = findChild(navigator, "relationNode-2");
            verify(lastNode.mapToItem(navigator, lastNode.width, 0).x <= graph.mapToItem(navigator, 0, 0).x);

            mouseClick(graph);
            compare(graphSpy.count, 1);
            compare(pager.children[1].text, "2/3");
            mouseClick(pager.children[2]);
            compare(relationsViewModel.nextCalls, 1);
            mouseClick(pager.children[0]);
            compare(relationsViewModel.previousCalls, 1);
        }

        function test_toggle_collapses_the_box_and_keeps_the_controls() {
            const toggle = findChild(navigator, "detailsRelationsToggle");
            const repeater = findChild(navigator, "relationNodeRepeater");
            verify(toggle !== null && repeater !== null);
            tryCompare(repeater, "count", 3);
            tryVerify(() => navigator.height > Theme.iconBoxSmall + 2 * Theme.spacingSm);
            compare(toggle.symbol, "chevron-up");
            compare(toggle.hint, "Ocultar");
            const expandedHeight = navigator.height;
            const toggleAt = toggle.mapToItem(navigator, 0, 0);

            mouseClick(toggle);
            compare(collapseSpy.count, 1);
            verify(navigator.collapsed);
            compare(repeater.count, 0);
            tryCompare(navigator, "height", Theme.iconBoxSmall + 2 * Theme.spacingSm);
            verify(navigator.height < expandedHeight);
            for (const name of ["detailsGraphButton", "detailsRelationPager", "detailsRelationsToggle"])
                verify(findChild(navigator, name).visible, name);
            compare(toggle.mapToItem(navigator, 0, 0).x, toggleAt.x);
            compare(toggle.mapToItem(navigator, 0, 0).y, toggleAt.y);
            compare(toggle.symbol, "chevron-down");
            compare(toggle.hint, "Mostrar");
            // The status line keeps working while collapsed.
            relationsViewModel.relationError = "Falha ao carregar";
            verify(findChild(navigator, "relationStatus").visible);
            relationsViewModel.relationError = "";

            mouseClick(toggle);
            verify(!navigator.collapsed);
            tryCompare(repeater, "count", 3);
            tryCompare(navigator, "height", expandedHeight);

            verify(findChild(plainNavigator, "detailsGraphButton").visible);
            verify(!findChild(plainNavigator, "detailsRelationsToggle").visible);
        }

        function test_panel_collapses_the_relations_inside_their_box() {
            const box = findChild(listPanel, "detailsRelationNavigator");
            const toggle = findChild(listPanel, "detailsRelationsToggle");
            verify(box !== null && toggle !== null);
            tryVerify(() => toggle.visible);
            mouseClick(toggle);
            verify(listPanel.relationsCollapsed);
            verify(box.visible);
            verify(box.collapsed);
            compare(findChild(box, "relationNodeRepeater").count, 0);
        }

        function test_compact_fields_form_a_grid_of_equal_cells() {
            tryVerify(() => collect(compactPanel, "detailsFieldValue", []).length === 9);
            const values = collect(compactPanel, "detailsFieldValue", []);
            const grid = values[0].parent.parent.parent;
            tryVerify(() => !isPolishScheduled(grid));

            let shortWidth = -1;
            let longCell = null;
            let sharedColumns = 0;
            const valueXByColumn = ({});
            const heightByRow = ({});
            for (const value of values) {
                const cell = value.parent.parent;
                if (cell.key === "descricao_ssa") {
                    longCell = cell;
                    continue;
                }
                // Owner 2026-12-08 (questionnaire 14): the cell before a long text stretches to
                // the end of its row, and so does the last one (design choice); the other short
                // cells keep one width. One pixel of tolerance: the layout may snap the columns
                // to whole pixels.
                if (cell.compactCell.span > 1) {
                    fuzzyCompare(cell.x + cell.width, grid.width, 1, cell.key);
                } else {
                    if (shortWidth < 0)
                        shortWidth = cell.width;
                    fuzzyCompare(cell.width, shortWidth, 1, cell.key);
                }
                const at = cell.mapToItem(compactPanel, 0, 0);
                const column = Math.round(at.x);
                const valueX = value.mapToItem(compactPanel, 0, 0).x;
                if (valueXByColumn[column] === undefined) {
                    valueXByColumn[column] = valueX;
                } else {
                    compare(valueX, valueXByColumn[column], cell.key);
                    sharedColumns += 1;
                }
                // The cells of a row share its height, so their bottom lines meet.
                const row = Math.round(at.y);
                if (heightByRow[row] === undefined)
                    heightByRow[row] = cell.height;
                else
                    compare(cell.height, heightByRow[row], cell.key);
            }
            verify(sharedColumns > 0, "no column holds two cells");
            verify(longCell !== null);
            fuzzyCompare(longCell.width, grid.width, 1);

            const labels = collect(compactPanel, "detailsFieldLabel", []);
            compare(labels.length, 9);
            for (const label of labels)
                compare(label.width, labels[0].width, label.text);

            for (const panel of [listPanel, compactPanel]) {
                const row = numberRow(panel);
                verify(row !== null);
                // Label and value only: "Grafo" and the pager live in the relations box.
                compare(row.children.length, 2);
            }
        }

        // Owner 2026-12-08 (questionnaire 11): automatic, 2 or 3 columns by choice. Design
        // choice: automatic takes as many smallest cells as fit, down to one in a narrow panel.
        function test_compact_columns_follow_the_choice() {
            const grid = compactGrid();
            compactPanel.compactColumnsChoice = 2;
            tryCompare(grid, "columns", 2);
            tryVerify(() => !isPolishScheduled(grid));
            let cells = compactCells();
            compare(cells[1].y, cells[0].y);
            verify(cells[2].y > cells[0].y);

            compactPanel.compactColumnsChoice = 3;
            tryCompare(grid, "columns", 3);
            tryVerify(() => !isPolishScheduled(grid));
            cells = compactCells();
            compare(cells[2].y, cells[0].y);
            verify(cells[3].y > cells[0].y);

            compactPanel.compactColumnsChoice = 0;
            tryVerify(() => grid.columns === startGridColumns && !isPolishScheduled(grid));
            verify(grid.columns >= 1 && grid.columns <= 3);
            for (const value of collect(compactPanel, "detailsFieldValue", []))
                verify(value.width >= compactPanel.compactValueFloor, value.text);

            compactPanel.width = 280;
            tryCompare(grid, "columns", 1);
            tryVerify(() => !isPolishScheduled(grid));
            for (const cell of compactCells())
                compare(cell.x, 0, cell.key);
        }

        // Owner 2026-12-08 (questionnaire 13): the label column is the widest label with no cap
        // and no label wraps, at the width of the owner's screen (790) with the columns the
        // width gives and with three, where 40% of a cell is less than the label.
        function test_compact_labels_stay_on_one_line_in_a_narrow_panel() {
            const grid = compactGrid();
            const checkLabels = () => {
                const labels = collect(compactPanel, "detailsFieldLabel", []);
                compare(labels.length, 9);
                for (const label of labels) {
                    compare(label.lineCount, 1, label.text);
                    verify(label.contentWidth <= label.width, label.text);
                    compare(label.width, compactPanel.detailsLabelWidth, label.text);
                }
            };
            // Owner 2026-12-28: three columns need room for an SSA number in each, so the narrowest
            // panel that has them follows the font (790 px are too few with the wide letters of
            // some Linux systems).
            const narrowest = 3 * compactPanel.compactChosenCell + 60;
            const screenWidth = Math.max(790, narrowest);
            compactPanel.width = screenWidth;
            tryVerify(() => grid.width < screenWidth && !isPolishScheduled(grid));
            for (const choice of [0, 3]) {
                compactPanel.compactColumnsChoice = choice;
                tryVerify(() => (choice === 0 || grid.columns === choice) && !isPolishScheduled(grid));
                checkLabels();
            }
            // Where the old cap bites: three columns in a panel whose cell is so narrow that 40%
            // of it is less than the widest label (it was 560 px, too narrow for the letters of
            // macOS).
            compactPanel.width = narrowest;
            tryVerify(() => grid.columns === 3 && grid.width < narrowest && !isPolishScheduled(grid));
            verify(compactPanel.detailsLabelWidth > Math.floor(grid.width / 3 * 0.4));
            checkLabels();
        }

        // Seen in a picture of 2026-12-28 with the real names: three chosen columns in the 560 px
        // panel left the values one digit wide. The choice holds again when the panel has room.
        function test_compact_chosen_columns_leave_room_for_an_ssa_number() {
            const grid = compactGrid();
            const labels = fieldsModel.allLabels;
            try {
                fieldsModel.allLabels = labels.concat(["Grau de Prioridade Planejamento da Manutencao"]);
                compactPanel.compactColumnsChoice = 3;
                compactPanel.width = 560;
                tryVerify(() => grid.width < 560 && grid.columns < 3 && !isPolishScheduled(grid), 1000, "columns " + grid.columns);
                // Owner 2026-12-28: at every width the SSA number stays on one line.
                const numberValue = () => collect(compactPanel, "detailsFieldValue", []).find(value => value.text === "202600002");
                for (const width of [560, 640, 720, 800, 900]) {
                    compactPanel.width = width;
                    tryVerify(() => grid.width < width && grid.width > width - 60 && !isPolishScheduled(grid));
                    compare(numberValue().lineCount, 1, "at " + width + " px with " + grid.columns + " columns");
                }
                compactPanel.width = 3 * compactPanel.compactChosenCell + 60;
                tryCompare(grid, "columns", 3);
            } finally {
                fieldsModel.allLabels = labels;
            }
        }

        // 2026-12-09: the compact label column measured once, with the font of its first
        // evaluation, and kept that width when the label size changed.
        function test_compact_label_column_follows_the_label_size() {
            const grid = compactGrid();
            const normal = compactPanel.detailsLabelWidth;
            compactPanel.density = "comfortable";
            // CI 2026-12-09: each cell lays its label out in a row layout of its own, polished
            // apart from the grid; the check below ran before it, with the bigger text in the
            // old column width (Linux and macOS failed; on Windows the text still fitted).
            const labels = collect(compactPanel, "detailsFieldLabel", []);
            tryVerify(() => compactPanel.detailsLabelWidth > normal && !isPolishScheduled(grid) && labels.every(label => !isPolishScheduled(label.parent)));
            for (const label of labels)
                verify(label.contentWidth <= label.width, label.text);
        }

        // Owner 2026-12-08 (questionnaire 14): a long text takes a whole row in its place; the
        // cell before it reaches the end of its row, and so does the last one (design choice).
        function test_compact_long_text_takes_a_row_and_the_cell_before_stretches() {
            const grid = compactGrid();
            compactPanel.compactColumnsChoice = 3;
            tryCompare(grid, "columns", 3);
            tryVerify(() => !isPolishScheduled(grid));
            const cells = compactCells();
            const single = cells[0].width;
            fuzzyCompare(single, grid.width / 3, 1);
            fuzzyCompare(cells[2].width, single, 1);

            const before = cells[3];
            const longText = cells[4];
            const last = cells[8];
            compare(longText.key, "descricao_ssa");
            compare(before.x, 0);
            verify(before.y > cells[0].y);
            fuzzyCompare(before.x + before.width, grid.width, 1);
            compare(longText.x, 0);
            verify(longText.y > before.y);
            fuzzyCompare(longText.width, grid.width, 1);
            verify(cells[5].y > longText.y);
            compare(last.x, 0);
            fuzzyCompare(last.x + last.width, grid.width, 1);
            // A stretched cell keeps its value at the x of its column.
            compare(findChild(before, "detailsFieldValue").mapToItem(grid, 0, 0).x, findChild(cells[0], "detailsFieldValue").mapToItem(grid, 0, 0).x);
        }

        // Owner 2026-12-08 (questionnaire 14): a long text takes a whole row. Design choice: only
        // the long text fields take a row; a line break in the value of another field no longer
        // does.
        function test_compact_value_with_a_line_break_keeps_its_cell() {
            const grid = compactGrid();
            compactPanel.compactColumnsChoice = 3;
            tryCompare(grid, "columns", 3);
            fieldsModel.setProperty(1, "value", "SEX\nsegunda linha");
            tryVerify(() => findChild(compactCells()[1], "detailsFieldValue").lineCount === 2 && !isPolishScheduled(grid));
            const cells = compactCells();
            fuzzyCompare(cells[1].width, cells[0].width, 1);
            compare(cells[1].y, cells[0].y);
            compare(cells[2].y, cells[0].y);
        }

        // Owner 2026-12-08 (questionnaire 12): vertical and horizontal lines in the soft border;
        // the horizontal one runs from end to end of the grid with no gap between the cells.
        function test_compact_lines_are_soft_and_continuous() {
            const grid = compactGrid();
            compactPanel.compactColumnsChoice = 3;
            tryCompare(grid, "columns", 3);
            tryVerify(() => !isPolishScheduled(grid));
            const cells = compactCells();
            const endsRow = [false, false, true, true, true, false, false, true, true];
            const rows = ({});
            for (const cell of cells) {
                const rowLine = findChild(cell, "detailsFieldRowLine");
                const columnLine = findChild(cell, "detailsFieldColumnLine");
                verify(Qt.colorEqual(rowLine.color, Theme.borderSoft), cell.key);
                compare(rowLine.opacity, 1, cell.key);
                compare(rowLine.width, cell.width, cell.key);
                compare(rowLine.y + rowLine.height, cell.height, cell.key);
                compare(columnLine.visible, !endsRow[cell.index], cell.key);
                verify(Qt.colorEqual(columnLine.color, Theme.borderSoft), cell.key);
                compare(columnLine.x + columnLine.width, cell.width, cell.key);
                compare(columnLine.height, cell.height, cell.key);
                // The text keeps a margin from the lines of its cell.
                const row = findChild(cell, "detailsFieldValue").parent;
                compare(row.x, Theme.gap, cell.key);
                compare(row.x + row.width, cell.width - Theme.gap, cell.key);
                const y = Math.round(cell.y);
                if (rows[y] === undefined)
                    rows[y] = [];
                rows[y].push(cell);
            }
            for (const y in rows) {
                let end = 0;
                for (const cell of rows[y]) {
                    fuzzyCompare(cell.x, end, 1, cell.key);
                    end = cell.x + cell.width;
                }
                fuzzyCompare(end, grid.width, 1, "row at " + y);
            }
        }

        // Questionnaire 13 (owner 2026-12-08) is the label width; this check comes from defect 2
        // of the pixel review F2 2026-12-08: the first line of the value sits on the baseline of
        // its label, also when the two fonts differ (comfortable density) and the value wraps.
        function test_compact_value_sits_on_the_label_baseline() {
            const grid = compactGrid();
            compactPanel.compactColumnsChoice = 3;
            tryCompare(grid, "columns", 3);
            for (const density of ["normal", "comfortable"]) {
                compactPanel.density = density;
                // The row inside each cell lays out on its own: read before it settled, the label
                // still had the shift of the last density (Debian and FreeBSD, 2026-12-26).
                tryVerify(() => findChild(compactCells()[0], "detailsFieldValue").font.pixelSize === compactPanel.valueTextSize && !isPolishScheduled(grid) && compactCells().every(cell => !isPolishScheduled(findChild(cell, "detailsFieldValue").parent)));
                for (const cell of compactCells()) {
                    const label = findChild(cell, "detailsFieldLabel");
                    const value = findChild(cell, "detailsFieldValue");
                    verify(label.baselineOffset > 0 && value.baselineOffset > 0, cell.key);
                    // One pixel: the shift between the two is rounded to whole pixels.
                    fuzzyCompare(value.mapToItem(cell, 0, 0).y + value.baselineOffset, label.mapToItem(cell, 0, 0).y + label.baselineOffset, 1, density + " " + cell.key);
                }
            }
            verify(findChild(compactCells()[5], "detailsFieldValue").lineCount > 1);
        }

        // Rule 40 (owner 2026-12-03): no text under 11 px; the situation of a node had 9 and 10. The
        // last of the three lines of the origin node stays above the border of the node.
        function test_relation_node_texts_keep_the_smallest_font() {
            const node = findChild(navigator, "relationNode-0");
            const status = findChild(navigator, "relationNodeStatus-0");
            const startHeight = navigator.height;
            for (const density of ["compact", "normal", "comfortable"]) {
                navigator.density = density;
                for (const part of ["Badge", "Number", "Status"]) {
                    const text = findChild(navigator, "relationNode" + part + "-0");
                    verify(text !== null && text.visible, part);
                    verify(text.font.pixelSize >= Theme.minimumFontSize, density + " " + part + " " + text.font.pixelSize);
                }
                tryVerify(() => status.mapToItem(node, 0, status.baselineOffset).y < node.height - Theme.borderWidth, 1000, density);
            }
            navigator.density = "normal";
            // The next test reads the height of the box: leave it settled.
            tryCompare(navigator, "height", startHeight);
        }

        // Review 2026-12-28: only "Origem" grew with the letter size option, and the three lines
        // crossed the border of the node.
        function test_relation_node_keeps_its_lines_inside_at_the_largest_letter() {
            const node = findChild(navigator, "relationNode-0");
            const badge = findChild(navigator, "relationNodeBadge-0");
            const status = findChild(navigator, "relationNodeStatus-0");
            const saved = Theme.fontSize;
            const air = () => [badge.mapToItem(node, 0, 0).y, node.height - status.mapToItem(node, 0, status.height).y];
            const normal = air();
            try {
                Theme.fontSize = "largest";
                waitForRendering(navigator);
                const largest = air();
                compare(largest[0], normal[0]);
                compare(largest[1], normal[1]);
            } finally {
                Theme.fontSize = saved;
            }
        }

        // P210: the names, the values and the relations box follow the letter size option; the
        // normal letter keeps the sizes of the density alone (the normal details do not change).
        function test_details_follow_the_letter_size_option_data() {
            return [
                {
                    "tag": "small",
                    "text": 12,
                    "number": 13,
                    "badge": 11,
                    "nodeGrows": false
                },
                {
                    "tag": "normal",
                    "text": 13,
                    "number": 14,
                    "badge": 11,
                    "nodeGrows": false
                },
                {
                    "tag": "larger",
                    "text": 17,
                    "number": 18,
                    "badge": 14,
                    "nodeGrows": true
                },
                {
                    "tag": "largest",
                    "text": 19,
                    "number": 20,
                    "badge": 16,
                    "nodeGrows": true
                }
            ];
        }

        function test_details_follow_the_letter_size_option(data) {
            const normalNodeHeight = 40;
            const saved = Theme.fontSize;
            const startHeight = navigator.height;
            const grid = compactGrid();
            try {
                Theme.fontSize = data.tag;
                const labels = collect(compactPanel, "detailsFieldLabel", []);
                tryVerify(() => !isPolishScheduled(grid) && labels.every(label => !isPolishScheduled(label.parent)));
                for (const panel of [listPanel, compactPanel]) {
                    for (const name of ["detailsFieldLabel", "detailsFieldValue"]) {
                        const texts = collect(panel, name, []);
                        verify(texts.length > 0, name);
                        for (const text of texts)
                            compare(text.font.pixelSize, data.text, name + " " + text.text);
                    }
                }
                for (const label of labels)
                    verify(label.contentWidth <= label.width, label.text);
                const node = findChild(navigator, "relationNode-0");
                compare(findChild(navigator, "relationNodeNumber-0").font.pixelSize, data.number);
                compare(findChild(navigator, "relationNodeBadge-0").font.pixelSize, data.badge);
                tryVerify(() => data.nodeGrows ? node.height > normalNodeHeight : node.height === normalNodeHeight, 1000, "node height " + node.height);
                // The box grows with the node, so no node is cut by it.
                tryVerify(() => within(node, navigator));
            } finally {
                Theme.fontSize = saved;
                tryCompare(navigator, "height", startHeight);
            }
        }

        // Seen in the real window on 2026-12-26: an origin without status has two lines and room for
        // both, so they are not squeezed as the three lines of the others.
        function test_relation_node_without_status_is_not_squeezed() {
            const relations = relationsViewModel.relations;
            const gap = () => {
                const badge = findChild(navigator, "relationNodeBadge-0");
                return findChild(navigator, "relationNodeNumber-0").y - badge.y - badge.height;
            };
            tryVerify(() => gap() < 0);
            try {
                relationsViewModel.relations = [Object.assign({}, relations[0], {
                        "status": ""
                    })].concat(relations.slice(1));
                tryVerify(() => !findChild(navigator, "relationNodeStatus-0").visible);
                tryVerify(() => gap() === 0);
            } finally {
                relationsViewModel.relations = relations;
                tryVerify(() => findChild(navigator, "relationNodeStatus-0").visible);
            }
        }

        // Owner 2026-12-08 (questionnaire 15): the panel hands its hidden fields to the model.
        function test_panel_hands_the_hidden_fields_to_its_model() {
            compactPanel.hiddenFields = ["situacao"];
            compare(fieldsModel.hiddenFields.length, 1);
            compare(fieldsModel.hiddenFields[0], "situacao");
            compactPanel.hiddenFields = [];
            compare(fieldsModel.hiddenFields.length, 0);
        }

        // Owner 2026-12-08 (questionnaire 11, note): nothing of the compact look reaches the
        // standard list.
        function test_standard_list_keeps_its_look() {
            tryVerify(() => collect(listPanel, "detailsFieldValue", []).length > 0);
            for (const value of collect(listPanel, "detailsFieldValue", [])) {
                const row = value.parent;
                const cell = row.parent;
                const label = findChild(cell, "detailsFieldLabel");
                const rowLine = findChild(cell, "detailsFieldRowLine");
                compare(row.x, 0, cell.key);
                compare(row.width, cell.width, cell.key);
                compare(row.spacing, 5, cell.key);
                compare(label.wrapMode, Text.Wrap, cell.key);
                compare(label.y, 0, cell.key);
                verify(label.width <= Math.floor(listPanel.width * 0.4), cell.key);
                verify(Qt.colorEqual(rowLine.color, Theme.border), cell.key);
                compare(rowLine.opacity, 0.8, cell.key);
                verify(!findChild(cell, "detailsFieldColumnLine").visible, cell.key);
            }
        }

        // Owner 2026-12-15 (questionnaire item 2): the SSA field names start Theme.gap from the
        // list border; the details window half is in HelpAboutQmlTest.cpp.
        function test_field_list_labels_keep_theme_gap_margin_in_panel() {
            tryVerify(() => collect(listPanel, "detailsFieldLabel", []).length > 0 && !isPolishScheduled(listPanel));
            for (const label of collect(listPanel, "detailsFieldLabel", []))
                compare(label.mapToItem(listPanel, 0, 0).x, Theme.gap, "panel " + label.text);
        }

        // Owner 2026-12-16 (P179 (8)): discreet SVG button right of "Grafo" switches between
        // normal and compact details, and its tooltip and icon follow the current mode.
        function test_compact_toggle_sits_right_of_graph_and_switches_mode_and_tooltip() {
            verify(!findChild(plainNavigator, "detailsCompactToggle").visible);
            const panel = createTemporaryObject(toggleablePanelComponent, scene);
            verify(panel !== null);
            const box = findChild(panel, "detailsRelationNavigator");
            const graph = findChild(panel, "detailsGraphButton");
            const compactToggle = findChild(panel, "detailsCompactToggle");
            const pager = findChild(panel, "detailsRelationPager");
            const collapseToggle = findChild(panel, "detailsRelationsToggle");
            verify(box !== null && graph !== null && compactToggle !== null && pager !== null && collapseToggle !== null);
            tryVerify(() => compactToggle.visible && compactToggle.width > 0 && !isPolishScheduled(box), 5000);

            verify(compactToggle.small);
            verify(within(compactToggle, box));
            verify(graph.mapToItem(box, 0, 0).x < compactToggle.mapToItem(box, 0, 0).x);
            // Owner 2026-12-26: the pager is in a second line, below the three buttons.
            verify(compactToggle.mapToItem(box, 0, 0).x < collapseToggle.mapToItem(box, 0, 0).x);
            verify(pager.mapToItem(box, 0, 0).y >= collapseToggle.mapToItem(box, 0, collapseToggle.height).y);
            verify(within(pager, box));
            // Collapsed, the box is one line high and holds the four controls side by side.
            const toggleAt = collapseToggle.mapToItem(box, 0, 0);
            panel.relationsCollapsed = true;
            tryCompare(box, "height", Theme.iconBoxSmall + 2 * Theme.spacingSm);
            tryVerify(() => pager.mapToItem(box, 0, 0).x > compactToggle.mapToItem(box, compactToggle.width, 0).x);
            verify(pager.mapToItem(box, pager.width, 0).x < collapseToggle.mapToItem(box, 0, 0).x);
            compare(collapseToggle.mapToItem(box, 0, 0), toggleAt);
            panel.relationsCollapsed = false;
            tryVerify(() => pager.mapToItem(box, 0, 0).y >= collapseToggle.mapToItem(box, 0, collapseToggle.height).y);

            compare(panel.compactFields, false);
            compare(compactToggle.symbol, "table");
            compare(compactToggle.hint, "Detalhes compactos");

            mouseClick(compactToggle);
            compare(panel.compactFields, true);
            compare(compactToggle.symbol, "list");
            compare(compactToggle.hint, "Detalhes normais");

            mouseClick(compactToggle);
            compare(panel.compactFields, false);
            compare(compactToggle.symbol, "table");
            compare(compactToggle.hint, "Detalhes compactos");
        }
    }
}
