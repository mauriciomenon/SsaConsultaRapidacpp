// Qt Quick Test of StageIndicatorStrip (owner 2026-12-03): one card per stage in order, "Sem dados"
// in muted text, the late line in the danger color and trend bars scaled to the number's height.
// Owner 2026-12-04: the stripe and the late line take the state of the data.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtTest
import SsaConsultaRapida
import "../components" as Components

Item {
    id: scene
    width: 900
    height: 580

    // As in Main.qml: the filters fill the band and the strip sits under them.
    ColumnLayout {
        id: band
        y: 220
        width: scene.width
        height: 260

        Rectangle {
            id: bandPanel
            Layout.fillWidth: true
            Layout.fillHeight: true
        }
        Components.StageIndicatorStrip {
            id: bandStrip
            Layout.fillWidth: true
            indicators: strip.indicators
        }
    }

    QtObject {
        id: stageVmStub
        property var ssaList: []
        property bool ssaListLoading: false
        property int ssaListTotal: 0
        property bool ssaListTruncated: false
        property string ssaListError: ""
        property string ssaListSortColumn: ""
        property bool ssaListSortAscending: true
        property var loadedCards: []
        property var sortedColumns: []
        property int worstCaseSortCalls: 0
        signal changed

        function loadSsaList(cardIndex) {
            loadedCards = loadedCards.concat([cardIndex]);
            ssaListLoading = false;
            ssaListError = "";
            ssaListSortColumn = "";
            ssaListSortAscending = true;
            if (cardIndex === 1) {
                ssaListTotal = 540;
                ssaListTruncated = true;
                ssaList = [
                    {
                        "number": "202600101",
                        "location": "UHE-01",
                        "description": "Inspecao detalhada do painel de protecao da unidade geradora 1",
                        "overdue": true
                    },
                    {
                        "number": "202600102",
                        "location": "UHE-02",
                        "description": "Troca de rele auxiliar",
                        "overdue": false
                    }
                ];
            } else {
                ssaListTotal = 0;
                ssaListTruncated = false;
                ssaList = [];
            }
        }

        function sortSsaList(column) {
            sortedColumns = sortedColumns.concat([column]);
            if (ssaListSortColumn === column) {
                ssaListSortAscending = !ssaListSortAscending;
            } else {
                ssaListSortColumn = column;
                ssaListSortAscending = true;
            }
        }

        function sortSsaListByWorstCase() {
            worstCaseSortCalls += 1;
            ssaListSortColumn = "";
            ssaListSortAscending = true;
        }
    }

    Components.StageIndicatorStrip {
        id: interactiveStrip
        y: 490
        width: scene.width
        indicators: strip.indicators
        viewModel: stageVmStub
        property var openedNumbers: []
        onOpenSsaDetailsRequested: ssaNumber => openedNumbers = openedNumbers.concat([ssaNumber])
    }

    Components.StageIndicatorStrip {
        id: strip
        width: scene.width
        indicators: [
            {
                "family": "Emissao",
                "value": "Sem dados",
                "caption": "",
                "late": "",
                "trend": []
            },
            {
                "family": "Planejamento",
                "value": "48",
                "caption": "pendentes",
                "late": "",
                "trend": [2, 4, 0, 8, 6, 4]
            },
            {
                "family": "Programacao",
                "value": "1",
                "caption": "pendente",
                "late": "7 em desvio",
                "lateCount": 7,
                "partial": "5 com execução parcial",
                "state": "late",
                "trend": []
            },
            {
                "family": "Execucao",
                "value": "120",
                "caption": "pendentes",
                "late": "atrasadas: sem dado",
                "trend": [0, 0, 0, 0, 0, 0]
            }
        ]
    }

    // Owner 2026-12-04: under the details, at most three cards per row (Main.qml, split "b").
    Components.StageIndicatorStrip {
        id: grid
        width: 560
        maxColumns: 3
        indicators: strip.indicators
    }
    Components.StageIndicatorStrip {
        id: gridOfFive
        width: 560
        maxColumns: 3
        indicators: strip.indicators.concat([strip.indicators[1]])
    }
    // A stage with none in deviation (owner 2026-12-04: green).
    Components.StageIndicatorStrip {
        id: okStrip
        width: 300
        indicators: [
            {
                "family": "Programacao",
                "value": "3",
                "caption": "pendentes",
                "late": "0 em desvio",
                "lateCount": 0,
                "state": "ok",
                "trend": []
            }
        ]
    }
    // Owner 2026-12-04 (item 8): 3 of 120 late (2.5%) and 4 of 40 (10%).
    Components.StageIndicatorStrip {
        id: levelStrip
        width: 600
        indicators: [
            {
                "family": "Execucao",
                "value": "120",
                "caption": "pendentes",
                "late": "3 atrasadas",
                "lateCount": 3,
                "state": "warning",
                "trend": []
            },
            {
                "family": "Execucao",
                "value": "40",
                "caption": "pendentes",
                "late": "4 atrasadas",
                "lateCount": 4,
                "state": "alert",
                "trend": []
            }
        ]
    }

    TestCase {
        name: "StageIndicatorStrip"
        when: windowShown

        function namedChildren(item, name) {
            const found = [];
            for (let index = 0; index < item.children.length; ++index) {
                if (item.children[index].objectName === name)
                    found.push(item.children[index]);
            }
            return found;
        }

        function card(index) {
            return namedChildren(strip, "stageIndicatorCard")[index];
        }

        function bars(cardIndex) {
            const trend = findChild(card(cardIndex), "stageIndicatorTrend");
            return namedChildren(trend.children[0], "stageIndicatorBar");
        }

        function test_one_card_per_stage_in_order() {
            const cards = namedChildren(strip, "stageIndicatorCard");
            compare(cards.length, 4);
            compare(findChild(cards[0], "stageIndicatorFamily").text, "Emissao");
            compare(findChild(cards[1], "stageIndicatorFamily").text, "Planejamento");
            compare(findChild(cards[2], "stageIndicatorFamily").text, "Programacao");
            compare(findChild(cards[3], "stageIndicatorFamily").text, "Execucao");
            compare(findChild(cards[2], "stageIndicatorCaption").text, "pendente");
            compare(findChild(cards[2], "stageIndicatorLate").text, "7 em desvio");
        }

        // Owner 2026-12-17 (P196): the wait after a partial execution is a line of its own on the
        // Programacao card; the other cards have it empty and keep the same height.
        function test_partial_line_only_on_programming_and_cards_keep_one_height() {
            compare(findChild(card(2), "stageIndicatorPartial").text, "5 com execução parcial");
            compare(findChild(card(2), "stageIndicatorPartial").color, Theme.mutedText);
            for (const index of [0, 1, 3])
                compare(findChild(card(index), "stageIndicatorPartial").text, "");
            for (const index of [0, 1, 3])
                compare(card(index).height, card(2).height);
        }

        // Owner rule 39: a line a larger letter cuts shows whole under the mouse.
        function test_cut_lines_of_a_card_show_whole_in_its_tooltip() {
            compare(card(2).ToolTip.text, "");
            const width = strip.width;
            strip.width = 380;
            tryVerify(() => findChild(card(2), "stageIndicatorPartial").truncated);
            verify(card(2).ToolTip.text.indexOf("5 com execução parcial") >= 0, card(2).ToolTip.text);
            strip.width = width;
            tryCompare(card(2).ToolTip, "text", "");
        }

        function test_unknown_value_is_muted_and_a_count_is_not() {
            compare(findChild(card(0), "stageIndicatorValue").text, "Sem dados");
            compare(findChild(card(0), "stageIndicatorValue").color, Theme.mutedText);
            compare(findChild(card(1), "stageIndicatorValue").color, Theme.text);
            // Owner 2026-12-04: the late line is red only with SSAs late or in deviation; its
            // "sem dado" is muted as the value's (was: dangerStrong for card 3).
            compare(findChild(card(3), "stageIndicatorLate").color, Theme.mutedText);
            compare(findChild(card(2), "stageIndicatorLate").color, Theme.dangerStrong);
        }

        function test_trend_bars_scale_to_the_number_height() {
            const area = findChild(card(1), "stageIndicatorTrend");
            const value = findChild(card(1), "stageIndicatorValue");
            tryVerify(() => area.height > 0);
            compare(area.height, value.implicitHeight);
            const drawn = bars(1);
            compare(drawn.length, 6);
            // Oldest first: [2, 4, 0, 8, 6, 4]; the largest week fills the area.
            compare(drawn[3].height, area.height);
            fuzzyCompare(drawn[0].height, area.height * 2 / 8, 0.01);
            fuzzyCompare(drawn[4].height, area.height * 6 / 8, 0.01);
            compare(drawn[2].height, 0);
            verify(drawn[0].x < drawn[1].x);
        }

        function test_no_trend_draws_no_bars() {
            verify(!findChild(card(0), "stageIndicatorTrend").visible);
            compare(bars(0).length, 0);
            compare(bars(2).length, 0);
        }

        function test_a_trend_of_zeros_draws_flat_bars() {
            const drawn = bars(3);
            compare(drawn.length, 6);
            for (const bar of drawn)
                compare(bar.height, 0);
        }

        // 2026-12-04: the strip took the whole band of split "a" and the filters had none.
        function test_the_strip_keeps_its_height_under_a_panel_that_fills_the_band() {
            tryVerify(() => bandStrip.height > 0);
            compare(bandStrip.height, bandStrip.implicitHeight);
            compare(bandPanel.height, band.height - band.spacing - bandStrip.height);
        }

        // Four cards in three columns are two rows of two, five are a row of three and one of
        // two: no row is left mostly empty. The cards of a grid have one width.
        function test_a_grid_shares_the_cards_evenly_between_its_rows() {
            compare(strip.columns, 4);
            compare(grid.columns, 2);
            compare(gridOfFive.columns, 3);
            const cards = namedChildren(grid, "stageIndicatorCard");
            tryVerify(() => cards[3].width > 0);
            compare(cards[1].y, cards[0].y);
            verify(cards[2].y >= cards[0].y + cards[0].height + grid.rowSpacing);
            compare(cards[2].x, cards[0].x);
            verify(cards[1].x >= cards[0].x + cards[0].width + grid.columnSpacing);
            for (const card of cards)
                compare(card.width, cards[0].width);
            compare(cards[1].x + cards[1].width, grid.width);
        }

        // Owner 2026-12-04: the stripe tells the state of the data (green none late, red some),
        // blue on a card whose late line has no number; the trend bars are blue, not a state.
        // Replaces the 2026-12-03 contract "one color per stage, none red".
        function test_the_stripe_tells_the_state_and_the_trend_is_not_one() {
            const stripe = (target, index) => findChild(namedChildren(target, "stageIndicatorCard")[index], "stageIndicatorStripe").color;
            verify(Qt.colorEqual(stripe(strip, 2), Theme.stateLate));
            verify(Qt.colorEqual(stripe(okStrip, 0), Theme.stateOk));
            for (const index of [0, 1, 3])
                verify(Qt.colorEqual(stripe(strip, index), Theme.stateNone), "card " + index);
            for (const bar of bars(1))
                verify(Qt.colorEqual(bar.color, Theme.stateNone));
            compare(findChild(namedChildren(okStrip, "stageIndicatorCard")[0], "stageIndicatorLate").color, Theme.mutedText);
            // Owner 2026-12-04 (item 8): yellow up to 5% late, orange up to 15%.
            verify(Qt.colorEqual(stripe(levelStrip, 0), Theme.stateWarning));
            verify(Qt.colorEqual(stripe(levelStrip, 1), Theme.stateAlert));
        }

        function test_card_content_keeps_a_margin_from_the_border() {
            const family = findChild(card(1), "stageIndicatorFamily");
            tryVerify(() => family.width > 0);
            const position = family.mapToItem(card(1), 0, 0);
            verify(position.x >= Theme.gap);
            verify(position.y >= Theme.gap);
            const late = findChild(card(2), "stageIndicatorLate");
            const bottom = late.mapToItem(card(2), 0, late.height).y;
            verify(bottom <= card(2).height - Theme.gap);
        }

        // Owner 2026-12-16 (P157 (2)): clicking a stage card calls loadSsaList, opens the popup
        // above the card with the rows and "N de M" truncation notice, clicking an SSA emits the
        // details open signal, and Escape / search change closes the popup.
        function test_card_click_opens_ssa_popup_above_and_emits_open_request() {
            stageVmStub.loadedCards = [];
            interactiveStrip.openedNumbers = [];
            const cards = namedChildren(interactiveStrip, "stageIndicatorCard");
            compare(cards.length, 4);
            tryVerify(() => cards[1].width > 0 && cards[1].height > 0, 5000);

            mouseClick(cards[1]);
            compare(stageVmStub.loadedCards, [1]);

            const popup = findChild(interactiveStrip, "stageSsaListPopup");
            verify(popup !== null);
            tryVerify(() => popup.opened, 5000);
            const cardTopInOverlay = cards[1].mapToItem(popup.parent, 0, 0).y;
            verify(popup.y >= Theme.popupMargin, "popup y " + popup.y);
            verify(popup.y + popup.height <= cardTopInOverlay, "popup bottom " + (popup.y + popup.height) + " should sit above card y " + cardTopInOverlay);
            verify(popup.width <= Theme.stageSsaListPopupMaxWidth);

            const truncated = findChild(popup.contentItem, "stageSsaListTruncated");
            verify(truncated !== null && truncated.visible);
            compare(truncated.text, "Mostrando 2 de 540");

            const listView = findChild(popup.contentItem, "stageSsaListView");
            verify(listView !== null);
            tryVerify(() => listView.count === 2 && findChild(popup.contentItem, "stageSsaNumber-0") !== null, 5000);
            const firstNumber = findChild(popup.contentItem, "stageSsaNumber-0");
            const firstLocation = findChild(popup.contentItem, "stageSsaLocation-0");
            const firstDescription = findChild(popup.contentItem, "stageSsaDescription-0");
            compare(firstNumber.text, "202600101");
            compare(firstLocation.text, "UHE-01");
            verify(firstDescription.text.indexOf("Inspecao detalhada") >= 0);
            // Owner 2026-12-17 (P192): the description shows no preview on hover.
            compare(firstDescription.ToolTip.text, "");

            // Clicking the SSA link closes the popup and requests opening its details window.
            // Click only once the row has its layout: before that the number sits where the
            // header row will be, and the click lands on the header.
            tryVerify(() => firstNumber.width === Theme.stageSsaListNumberWidth, 5000, "list row laid out");
            mouseClick(firstNumber);
            tryVerify(() => !popup.visible, 5000);
            compare(interactiveStrip.openedNumbers, ["202600101"]);

            // Re-open and verify Escape closes it.
            mouseClick(cards[1]);
            tryVerify(() => popup.opened, 5000);
            keyClick(Qt.Key_Escape);
            tryVerify(() => !popup.visible, 5000);

            // Re-open and verify a search change (viewModel.changed) closes it.
            mouseClick(cards[1]);
            tryVerify(() => popup.opened, 5000);
            stageVmStub.changed();
            tryVerify(() => !popup.visible, 5000);
        }

        // Clicks the card of the stage at index and gives back its open SSA list.
        function openStageList(index) {
            const cards = namedChildren(interactiveStrip, "stageIndicatorCard");
            tryVerify(() => cards[index].width > 0 && cards[index].height > 0, 5000);
            mouseClick(cards[index]);
            const popup = findChild(interactiveStrip, "stageSsaListPopup");
            tryVerify(() => popup.opened, 5000);
            return popup;
        }

        function closeStageList(popup) {
            popup.close();
            tryVerify(() => !popup.visible, 5000);
        }

        // Seen in the real window 2026-12-28: a description with a line break sat high in its row and
        // ran over the right border, with no "...".
        function test_stage_ssa_popup_description_with_line_break_is_one_line() {
            const popup = openStageList(1);
            try {
                stageVmStub.ssaList = [
                    {
                        "number": "202600103",
                        "location": "UHE-03",
                        "description": "Desativar o ponto de supervisao devido ao comissionamento do painel novo da sala de controle\r\n\r\nVer anexo.\n",
                        "overdue": false
                    }
                ];
                tryVerify(() => findChild(popup.contentItem, "stageSsaNumber-0")?.text === "202600103", 5000);
                const description = findChild(popup.contentItem, "stageSsaDescription-0");
                tryVerify(() => description.width > 0, 5000);
                compare(description.lineCount, 1);
                verify(description.text.endsWith("controle Ver anexo."), description.text);
                verify(description.truncated);
                verify(description.contentWidth <= description.width, "text " + description.contentWidth + " px in " + description.width);
            } finally {
                closeStageList(popup);
            }
        }

        // Owner 2026-12-17 (P182 (2)): overdue rows show a small red square in a uniform left
        // status column; non-overdue rows leave the column empty with the same width.
        function test_stage_ssa_popup_overdue_square_and_uniform_status_column() {
            const popup = openStageList(1);
            try {
                tryVerify(() => findChild(popup.contentItem, "stageSsaOverdue-0") !== null && findChild(popup.contentItem, "stageSsaOverdue-1") !== null, 5000);
                const overdue0 = findChild(popup.contentItem, "stageSsaOverdue-0");
                const overdue1 = findChild(popup.contentItem, "stageSsaOverdue-1");
                const headerStatus = findChild(popup.contentItem, "stageSsaListHeaderStatus");
                verify(overdue0.visible);
                verify(!overdue1.visible);
                verify(Qt.colorEqual(overdue0.color, Theme.danger));
                compare(overdue0.width, Theme.stageSsaListStatusSquareSize);
                compare(overdue0.height, Theme.stageSsaListStatusSquareSize);
                compare(overdue0.ToolTip.text, "Atrasada");
                tryVerify(() => overdue0.parent.width === Theme.stageSsaListStatusWidth && overdue1.parent.width === Theme.stageSsaListStatusWidth, 5000);
                compare(overdue0.parent.width, overdue1.parent.width);
                compare(headerStatus.width, Theme.stageSsaListStatusWidth);
            } finally {
                closeStageList(popup);
            }
        }

        // Owner 2026-12-17 (P182 (3)): clicking SSA/Localizacao headers sorts A-Z/Z-A with a
        // chevron next to the sorted header; clicking the stage title returns to worst-case order.
        function test_stage_ssa_popup_header_and_title_sorting() {
            stageVmStub.sortedColumns = [];
            stageVmStub.worstCaseSortCalls = 0;
            const popup = openStageList(1);
            try {
                const headerNumber = findChild(popup.contentItem, "stageSsaListHeaderNumber");
                const headerLocation = findChild(popup.contentItem, "stageSsaListHeaderLocation");
                const title = findChild(popup.contentItem, "stageSsaListTitle");
                verify(headerNumber !== null && headerLocation !== null && title !== null);
                tryVerify(() => headerNumber.width === Theme.stageSsaListNumberWidth && headerNumber.height > 0 && title.width > 0 && title.height > 0, 5000);
                compare(findChild(popup.contentItem, "stageSsaListSortArrow"), null);

                mouseClick(headerNumber);
                compare(stageVmStub.sortedColumns, ["number"]);
                const ascArrow = findChild(headerNumber, "stageSsaListSortArrow");
                verify(ascArrow !== null && ascArrow.visible);
                verify(ascArrow.source.toString().indexOf("chevron-up.svg") >= 0);
                compare(findChild(headerLocation, "stageSsaListSortArrow"), null);

                mouseClick(headerNumber);
                compare(stageVmStub.sortedColumns, ["number", "number"]);
                verify(ascArrow.source.toString().indexOf("chevron-down.svg") >= 0);

                mouseClick(headerLocation);
                compare(stageVmStub.sortedColumns, ["number", "number", "location"]);
                const locArrow = findChild(headerLocation, "stageSsaListSortArrow");
                verify(locArrow !== null && locArrow.visible);
                verify(locArrow.source.toString().indexOf("chevron-up.svg") >= 0);
                compare(findChild(headerNumber, "stageSsaListSortArrow"), null);

                compare(title.ToolTip.text, "Ordenar pelo pior caso");
                mouseClick(title);
                compare(stageVmStub.worstCaseSortCalls, 1);
                compare(findChild(popup.contentItem, "stageSsaListSortArrow"), null);
            } finally {
                closeStageList(popup);
            }
        }

        // Owner 2026-12-17 (P182 (1)): the Localizacao column is narrower than the 112 px it had
        // before, and the header and every row share one width.
        function test_stage_ssa_popup_location_column_shrinks_for_short_locations() {
            const formerLocationWidth = 112;
            const popup = openStageList(1);
            try {
                tryVerify(() => findChild(popup.contentItem, "stageSsaLocation-0") !== null && findChild(popup.contentItem, "stageSsaLocation-1") !== null, 5000);
                const headerLocation = findChild(popup.contentItem, "stageSsaListHeaderLocation");
                const loc0 = findChild(popup.contentItem, "stageSsaLocation-0");
                const loc1 = findChild(popup.contentItem, "stageSsaLocation-1");
                tryVerify(() => headerLocation.width > 0 && loc0.width === headerLocation.width && loc1.width === headerLocation.width, 5000);
                verify(headerLocation.width < formerLocationWidth, "location column " + headerLocation.width + " should be < " + formerLocationWidth);
                compare(loc0.width, headerLocation.width);
                compare(loc1.width, headerLocation.width);
            } finally {
                closeStageList(popup);
            }
        }

        // Owner 2026-12-17 (P157): a card with an empty SSA list shows "Sem dados".
        function test_stage_ssa_popup_empty_list_shows_no_data_label() {
            const popup = openStageList(0);
            try {
                const emptyLabel = findChild(popup.contentItem, "stageSsaListEmpty");
                verify(emptyLabel !== null && emptyLabel.visible);
                compare(emptyLabel.text, "Sem dados");
            } finally {
                closeStageList(popup);
            }
        }

        // Owner 2026-12-17 (P190 (4)): every header column starts at the same x as the
        // corresponding column in the first row (no 1 px frame inset drift).
        function test_stage_ssa_popup_header_columns_align_with_first_row() {
            const popup = openStageList(1);
            try {
                tryVerify(() => findChild(popup.contentItem, "stageSsaStatusCell-0") !== null && findChild(popup.contentItem, "stageSsaNumber-0") !== null && findChild(popup.contentItem, "stageSsaLocation-0") !== null && findChild(popup.contentItem, "stageSsaDescription-0") !== null, 5000);
                const pairs = [["status", "stageSsaListHeaderStatus", "stageSsaStatusCell-0"], ["number", "stageSsaListHeaderNumber", "stageSsaNumber-0"], ["location", "stageSsaListHeaderLocation", "stageSsaLocation-0"], ["description", "stageSsaListHeaderDescription", "stageSsaDescription-0"]];
                const headerNumber = findChild(popup.contentItem, "stageSsaListHeaderNumber");
                const firstNumber = findChild(popup.contentItem, "stageSsaNumber-0");
                const firstDescription = findChild(popup.contentItem, "stageSsaDescription-0");
                tryVerify(() => headerNumber !== null && firstNumber !== null && firstDescription !== null && headerNumber.width === Theme.stageSsaListNumberWidth && firstNumber.width === Theme.stageSsaListNumberWidth && firstDescription.width > 0 && !isPolishScheduled(headerNumber.parent) && !isPolishScheduled(firstNumber.parent), 5000);
                for (const [label, headerName, cellName] of pairs) {
                    const header = findChild(popup.contentItem, headerName);
                    const cell = findChild(popup.contentItem, cellName);
                    verify(header !== null && cell !== null, label);
                    const headerX = header.mapToItem(popup.contentItem, 0, 0).x;
                    const cellX = cell.mapToItem(popup.contentItem, 0, 0).x;
                    compare(cellX, headerX, label);
                }
            } finally {
                closeStageList(popup);
            }
        }

        // Owner 2026-12-17 (P190 (5)): each row draws its 1 px soft separator at the bottom
        // except the last row, without depending on contentY.
        function test_stage_ssa_popup_row_separators_sit_at_bottom_except_last() {
            const popup = openStageList(1);
            try {
                const listView = findChild(popup.contentItem, "stageSsaListView");
                verify(listView !== null);
                tryVerify(() => listView.count === 2 && listView.itemAtIndex(0) !== null && listView.itemAtIndex(1) !== null && listView.itemAtIndex(0).width > 0, 5000);
                const firstRow = listView.itemAtIndex(0);
                const lastRow = listView.itemAtIndex(1);
                const firstLine = findChild(firstRow, "stageSsaRowLine");
                const lastLine = findChild(lastRow, "stageSsaRowLine");
                verify(firstLine !== null && lastLine !== null);
                verify(firstLine.visible);
                compare(firstLine.y + firstLine.height, firstRow.height);
                compare(firstLine.height, 1);
                compare(firstLine.width, firstRow.width);
                compare(String(firstLine.color), String(Theme.borderSoft));
                verify(!lastLine.visible);
            } finally {
                closeStageList(popup);
            }
        }

        // PR #22 review: sortable column headers and the stage title are reachable by keyboard,
        // expose Accessible.Button, and sort with Space / Enter like a click.
        function test_stage_ssa_popup_header_and_title_keyboard_accessibility() {
            stageVmStub.sortedColumns = [];
            stageVmStub.worstCaseSortCalls = 0;
            const popup = openStageList(1);
            try {
                const named = name => findChild(popup.contentItem, name);
                tryVerify(() => named("stageSsaListTitle") !== null && named("stageSsaListTitle").width > 0 && named("stageSsaListHeaderNumber") !== null && named("stageSsaListHeaderNumber").width === Theme.stageSsaListNumberWidth, 5000);
                // Each step: the control, its accessible name, the key pressed on it, the sorts
                // recorded after it, and the arrow of that control ("" = no arrow in the list).
                const steps = [["stageSsaListHeaderNumber", "SSA", Qt.Key_Space, ["number"], 0, "chevron-up.svg"], ["stageSsaListHeaderNumber", "SSA", Qt.Key_Return, ["number", "number"], 0, "chevron-down.svg"], ["stageSsaListHeaderLocation", "Localização", Qt.Key_Enter, ["number", "number", "location"], 0, "chevron-up.svg"], ["stageSsaListTitle", "Planejamento", Qt.Key_Space, ["number", "number", "location"], 1, ""], ["stageSsaListTitle", "Planejamento", Qt.Key_Return, ["number", "number", "location"], 2, ""]];
                for (const [name, accessibleName, key, sorted, worstCaseSorts, arrowIcon] of steps) {
                    const control = named(name);
                    verify(control !== null, name);
                    compare(control.activeFocusOnTab, true, name);
                    compare(control.Accessible.role, Accessible.Button, name);
                    compare(control.Accessible.name, accessibleName, name);
                    control.forceActiveFocus();
                    tryVerify(() => control.activeFocus, 5000, name);
                    keyClick(key);
                    compare(stageVmStub.sortedColumns, sorted, name);
                    compare(stageVmStub.worstCaseSortCalls, worstCaseSorts, name);
                    const arrow = findChild(arrowIcon.length > 0 ? control : popup.contentItem, "stageSsaListSortArrow");
                    if (arrowIcon.length > 0)
                        verify(arrow !== null && arrow.visible && arrow.source.toString().indexOf(arrowIcon) >= 0, name + " " + arrowIcon);
                    else
                        compare(arrow, null, name);
                }
            } finally {
                closeStageList(popup);
            }
        }
    }
}
