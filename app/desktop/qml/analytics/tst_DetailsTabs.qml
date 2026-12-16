// Qt Quick Test of the details tabs (owner 2026-12-03, mockup AreasLab section 6): "Campos",
// "Linha do tempo" and "Transicoes" are browser-style tabs, the face of the search and SAM tabs.
import QtQuick
import QtTest
import SsaConsultaRapida
import "../components" as Components

// The views sit beside the TestCase, not inside it: a TestCase is invisible and its children get
// no mouse events.
Item {
    id: scene
    width: 900
    height: 560

    readonly property var titles: ["Campos", "Linha do tempo", "Transições"]
    readonly property var barNames: ["barFieldsTab", "barTimelineTab", "barTransitionsTab"]
    readonly property var panelNames: ["detailsFieldsTab", "detailsTimelineTab", "detailsTransitionsTab"]

    Components.BrowserTabBar {
        id: bar
        x: 10
        y: 10
        width: 600
        titles: scene.titles
        tabObjectNames: scene.barNames
    }

    // Stand-ins of the details view model, as in tst_DetailsRelations.qml.
    ListModel {
        id: fieldsModel
        property var labels: ["Numero SSA", "Situacao", "Setor executor"]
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
    }

    QtObject {
        id: detailsViewModel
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
            }
        ]
        property int relationCount: relations.length
        property bool relationLoading: false
        property string relationError: ""
        property string selectedSsaNumber: "202600002"
        property int currentRelationIndex: 1
        property bool canSelectPreviousRelation: true
        property bool canSelectNextRelation: false
        property var fields: fieldsModel
        property int fieldCount: fieldsModel.count
        function selectPreviousRelation() {
        }
        function selectNextRelation() {
        }
    }

    // Stand-in of the timeline view model, as in AdvancedPopupQmlTest.cpp; it makes the tabs show.
    QtObject {
        id: timelineStandIn
        property var entries: []
        property var transitions: []
        property bool loading: false
        property string error: ""
        property string transitionsSvg: ""
        function load(number) {
        }
    }

    Components.DetailsPanel {
        id: panel
        y: 60
        width: scene.width
        height: 480
        viewModel: detailsViewModel
        timelineViewModel: timelineStandIn
    }

    TestCase {
        name: "DetailsTabs"
        when: windowShown

        function init() {
            bar.currentIndex = 0;
        }

        function test_browser_tab_bar_draws_browser_tabs_side_by_side() {
            tryCompare(bar, "count", 3);
            tryVerify(() => !isPolishScheduled(bar));
            compare(bar.spacing, Theme.tabSpacing);
            let previous = null;
            // Owner 2026-12-09 ("DE NOVO VOCE CRIOU ABAS COM TAMANHOS DIFERENTES"): every tab of
            // a bar takes the width of the widest title (was: each the width of its own title).
            const widest = Math.ceil(Math.max(bar.itemAt(0).implicitWidth, bar.itemAt(1).implicitWidth, bar.itemAt(2).implicitWidth));
            for (let index = 0; index < 3; ++index) {
                const tab = findChild(bar, scene.barNames[index]);
                verify(tab !== null, scene.barNames[index]);
                verify(bar.itemAt(index) === tab, tab.text);
                compare(tab.text, scene.titles[index]);
                compare(tab.height, Theme.tabHeight);
                compare(tab.width, widest, tab.text);
                verify(tab.contentItem.implicitWidth <= tab.contentItem.width, tab.text);
                const at = tab.mapToItem(bar, 0, 0);
                if (previous !== null) {
                    const before = previous.mapToItem(bar, 0, 0);
                    fuzzyCompare(at.x, before.x + previous.width + Theme.tabSpacing, 1, tab.text);
                    compare(at.y, before.y, tab.text);
                }
                previous = tab;
            }
        }

        function test_clicked_tab_becomes_current_with_the_active_face() {
            const transitions = findChild(bar, "barTransitionsTab");
            verify(transitions !== null);
            mouseClick(transitions);
            tryCompare(bar, "currentIndex", 2);
            tryVerify(() => transitions.checked);
            // SamTabBar.TabFace: active, in the window color; the others are not active.
            compare(transitions.background.active, true);
            compare(typeof transitions.background.hot, "boolean");
            compare(String(transitions.background.color), String(Theme.window));
            compare(findChild(bar, "barFieldsTab").background.active, false);
            compare(findChild(bar, "barTimelineTab").background.active, false);
        }

        function test_details_panel_tabs_are_browser_tabs() {
            const tabs = findChild(panel, "detailsTabs");
            verify(tabs !== null);
            tryVerify(() => tabs.visible);
            // Only a BrowserTabBar has titles.
            compare(tabs.titles, scene.titles);
            tryCompare(tabs, "count", 3);
            for (let index = 0; index < 3; ++index) {
                const tab = tabs.itemAt(index);
                compare(tab.objectName, scene.panelNames[index]);
                compare(tab.text, scene.titles[index]);
                compare(tab.background.active, index === 0, tab.text);
            }
            const timeline = findChild(panel, "detailsTimelineTab");
            verify(timeline !== null);
            tryVerify(() => !isPolishScheduled(tabs));
            mouseClick(timeline);
            tryCompare(tabs, "currentIndex", 1);
            tryVerify(() => timeline.checked && timeline.background.active);
        }

        // P145 (1): SsaTransitionsDiagram builds transition row delegates only while its tab is
        // visible on screen, matching the P144 guard used on hidden Repeaters elsewhere.
        function test_transitions_repeater_skips_delegates_while_hidden() {
            const tabs = findChild(panel, "detailsTabs");
            const loader = findChild(panel, "detailsTransitionsLoader");
            verify(tabs !== null && loader !== null);
            tryVerify(() => loader.item !== null, 5000);
            const repeater = findChild(loader.item, "transitionRepeater");
            verify(repeater !== null);
            tabs.currentIndex = 0;
            tryVerify(() => !loader.visible, 5000);
            try {
                timelineStandIn.transitions = [
                    {
                        "fromCode": "SPG",
                        "fromName": "Planejada",
                        "fromWhen": "2026-01-01",
                        "fromSource": "",
                        "elapsed": "2 d",
                        "toCode": "SEX",
                        "toName": "Em execucao",
                        "toWhen": "2026-01-03",
                        "toSource": ""
                    },
                    {
                        "fromCode": "SEX",
                        "fromName": "Em execucao",
                        "fromWhen": "2026-01-03",
                        "fromSource": "",
                        "elapsed": "1 d",
                        "toCode": "STE",
                        "toName": "Encerrada",
                        "toWhen": "2026-01-04",
                        "toSource": ""
                    }
                ];
                tryCompare(repeater, "count", 0);

                const transitionsTab = findChild(panel, "detailsTransitionsTab");
                verify(transitionsTab !== null);
                tryVerify(() => !isPolishScheduled(tabs), 5000);
                mouseClick(transitionsTab);
                tryCompare(tabs, "currentIndex", 2);
                tryVerify(() => loader.visible, 5000);
                tryCompare(repeater, "count", 2);
                compare(findChild(loader.item, "transitionsExportDiagram"), null);

                const fieldsTab = findChild(panel, "detailsFieldsTab");
                verify(fieldsTab !== null);
                mouseClick(fieldsTab);
                tryCompare(tabs, "currentIndex", 0);
                tryVerify(() => !loader.visible, 5000);
                tryCompare(repeater, "count", 0);
            } finally {
                timelineStandIn.transitions = [];
                tabs.currentIndex = 0;
            }
        }
    }
}
