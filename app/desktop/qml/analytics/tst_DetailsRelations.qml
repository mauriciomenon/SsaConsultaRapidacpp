// Qt Quick Test of the details relations box and the compact fields (owner 2026-12-03, A01 to
// A04): no "Relacoes (N)" title; graph, pager and show/hide inside the box at its top right; the
// compact fields in a real grid where the values of a column start at the same x.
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

    TestCase {
        name: "DetailsRelations"
        when: windowShown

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
            verify(graph.mapToItem(navigator, 0, 0).x < pager.mapToItem(navigator, 0, 0).x);
            verify(pager.mapToItem(navigator, 0, 0).x < toggle.mapToItem(navigator, 0, 0).x);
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
                if (shortWidth < 0)
                    shortWidth = cell.width;
                // One pixel of tolerance: the layout may snap the columns to whole pixels.
                fuzzyCompare(cell.width, shortWidth, 1, cell.key);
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
    }
}
