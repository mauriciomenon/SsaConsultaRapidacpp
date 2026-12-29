// Qt Quick Test of the shared controls (questionnaire of 2026-12-08, items 7 and 15): the combo
// text has no padding of its own, the check box mark sits on a whole pixel and its text has the
// body size, the spin box arrows are drawings, and a row of the column list has the themed check
// box and two small arrow buttons. The arrow between two relations stays the text of HEAD
// (2026-12-09: a drawing moved the normal details; design choice).
import QtQuick
import QtQuick.Layouts
import QtTest
import SsaConsultaRapida
import "../components" as Components

// The controls sit beside the TestCase, not inside it: a TestCase is invisible and its children
// get no mouse events.
Item {
    id: scene
    width: 900
    height: 480

    property int year: 2026

    Component {
        id: fieldComponent

        Components.AppTextField {}
    }

    // Never shown: the drawn width of the combo text.
    Text {
        id: comboTextProbe
        visible: false
        font: tightCombo.font
        text: "Dezembro"
    }

    // As wide as its text and its two paddings: the text has no room to spare.
    Components.AppComboBox {
        id: tightCombo
        x: 10
        y: 10
        width: Math.ceil(comboTextProbe.implicitWidth) + leftPadding + rightPadding
        model: ["Dezembro"]
    }

    Components.AppComboBox {
        id: implicitCombo
        x: 200
        y: 10
        model: ["Dezembro"]
    }

    // A filter name box (item 7 in its own text item) and the drawn widths of its two names.
    Components.FilterNameBox {
        id: nameBox
        x: 400
        y: 10
        fieldName: "Responsavel execucao"
        fieldShortName: "Resp. Exec."
        applied: false
        model: []
    }

    Text {
        id: nameProbe
        visible: false
        textFormat: Text.PlainText
        font: nameBox.font
        text: nameBox.fieldName
    }

    Text {
        id: shortNameProbe
        visible: false
        textFormat: Text.PlainText
        font: nameBox.font
        text: nameBox.fieldShortName
    }

    Components.AppCheckBox {
        id: oddBox
        x: 10
        y: 60
        height: 27
        checked: true
        text: "Altura impar"
    }

    Components.AppCheckBox {
        id: evenBox
        x: 200
        y: 60
        height: 30
        checked: true
        text: "Altura par"
    }

    Components.AppSpinBox {
        id: yearSpin
        x: 10
        y: 110
        from: 2000
        to: 2200
        locale: Qt.locale("C")
        modelValue: scene.year
        onValueModified: scene.year = value
    }

    // The rows as ColumnSettingsModel gives them: a locked column, a free one, a hidden one and
    // the last one.
    ListModel {
        id: columnModel
        property int minColumnWidth: 40
        property int maxColumnWidth: 1000
        property var calls: []
        function setFilterText(text) {
        }
        function moveColumn(from, to) {
            calls = calls.concat(["moveColumn " + from + " " + to]);
        }
        function setColumnVisibleByKey(key, visible) {
            calls = calls.concat(["setColumnVisibleByKey " + key + " " + visible]);
        }
        function setColumnWidth(key, width) {
            calls = calls.concat(["setColumnWidth " + key + " " + width]);
        }
        ListElement {
            columnKey: "numero_ssa"
            columnLabel: "No SSA"
            columnWholeLabel: "No SSA"
            columnVisible: true
            columnVisibilityChangeEnabled: false
            columnWidth: 110
            columnDefaultWidth: 132
        }
        ListElement {
            columnKey: "situacao"
            columnLabel: "Sit."
            columnWholeLabel: "Situação"
            columnVisible: true
            columnVisibilityChangeEnabled: true
            columnWidth: 60
            columnDefaultWidth: 132
        }
        ListElement {
            columnKey: "equipamento"
            columnLabel: "Equipamento"
            columnWholeLabel: "Equipamento"
            columnVisible: false
            columnVisibilityChangeEnabled: true
            columnWidth: 160
            columnDefaultWidth: 132
        }
        ListElement {
            columnKey: "localizacao_codigo"
            columnLabel: "Loc."
            columnWholeLabel: "Localização"
            columnVisible: true
            columnVisibilityChangeEnabled: true
            columnWidth: 100
            columnDefaultWidth: 132
        }
    }

    Components.ColumnConfigList {
        id: columnList
        x: 10
        y: 150
        width: 880
        height: 220
        contentMargin: 0
        viewModel: columnModel
    }

    TestCase {
        name: "CommonControls"
        when: windowShown

        function row(index) {
            const view = findChild(columnList, "columnConfigRows");
            tryVerify(() => view.itemAtIndex(index) !== null);
            return view.itemAtIndex(index);
        }

        function init() {
            scene.year = 2026;
            columnModel.calls = [];
        }

        function test_combo_text_has_no_padding_of_its_own_and_fits_its_room() {
            const text = tightCombo.contentItem;
            compare(text.leftPadding, 0);
            compare(text.rightPadding, 0);
            // The control lays the text item between its own paddings, and the text is centered
            // in that room.
            compare(text.x, tightCombo.leftPadding);
            compare(text.width, tightCombo.width - tightCombo.leftPadding - tightCombo.rightPadding);
            compare(text.horizontalAlignment, Text.AlignHCenter);
            // A text as wide as the room is whole: with the paddings repeated it was cut.
            compare(text.text, "Dezembro");
            verify(!text.truncated);
        }

        // Item 7 in the filter name box: its text has no padding of its own, the whole name shows
        // when it fits the room between the paddings (else the short form), and the box keeps the
        // width it had with the paddings repeated (left to itself it sizes for the short form).
        function test_filter_name_box_shows_the_whole_name_when_it_fits_its_room() {
            const text = nameBox.contentItem;
            compare(text.leftPadding, 0);
            compare(text.rightPadding, 0);
            compare(nameBox.displayText, nameBox.fieldShortName);
            compare(nameBox.implicitWidth, shortNameProbe.implicitWidth + 2 * (nameBox.leftPadding + nameBox.rightPadding));
            const room = Math.ceil(nameProbe.implicitWidth) + nameBox.leftPadding + nameBox.rightPadding;
            nameBox.width = room;
            tryVerify(() => nameBox.displayText === nameBox.fieldName && !text.truncated, 5000, "whole name in its room");
            // The size it asks for does not follow the name shown: following it back looped.
            compare(nameBox.implicitWidth, shortNameProbe.implicitWidth + 2 * (nameBox.leftPadding + nameBox.rightPadding));
            nameBox.width = room - 1;
            tryCompare(nameBox, "displayText", nameBox.fieldShortName);
            verify(!text.truncated);
        }

        function test_combo_keeps_the_width_it_had_with_the_paddings_repeated() {
            compare(implicitCombo.implicitWidth, comboTextProbe.implicitWidth + 2 * (implicitCombo.leftPadding + implicitCombo.rightPadding));
            compare(implicitCombo.width, implicitCombo.implicitWidth);
        }

        function test_check_box_mark_sits_on_a_whole_pixel() {
            for (const box of [oddBox, evenBox]) {
                const at = box.indicator.mapToItem(scene, 0, 0);
                compare(at.x, Math.round(at.x), box.text);
                compare(at.y, Math.round(at.y), box.text);
                // In the middle of the control, less the half pixel the rounding takes.
                verify(Math.abs(box.indicator.y + box.indicator.height / 2 - box.height / 2) <= 0.5, box.text);
            }
        }

        // Pictures of FreeBSD, 2026-12-29: the names were in Arial and the values in DejaVu Sans,
        // since only "linux" took the letter of the program and a BSD answers "unix".
        function test_only_macos_takes_the_letters_of_macos() {
            compare(Theme.fontFamily === "Arial", Qt.platform.os === "osx", Qt.platform.os);
            compare(Theme.fontFamilyMonospace === "Menlo", Qt.platform.os === "osx", Qt.platform.os);
        }

        function test_check_box_text_has_the_body_size() {
            compare(evenBox.font.pixelSize, Theme.fontSizeBody);
            compare(evenBox.contentItem.font.pixelSize, Theme.fontSizeBody);
        }

        function test_spin_arrows_are_drawings_in_the_same_column_and_still_step() {
            const expected = [[yearSpin.up.indicator, "spinUpArrow", "chevron-up"], [yearSpin.down.indicator, "spinDownArrow", "chevron-down"]];
            for (const [half, name, symbol] of expected) {
                const arrow = findChild(half, name);
                verify(arrow !== null, name);
                verify(String(arrow.source).endsWith("/icons/" + symbol + ".svg"), name);
                compare(arrow.width, Theme.iconSize, name);
                compare(arrow.height, Theme.iconSize, name);
                verify(Qt.colorEqual(arrow.color, Theme.mutedText), name);
                // The drawing is alone in its half (no "^" or "v" letter) and inside the column.
                compare(half.children.length, 1, name);
                compare(half.width, yearSpin.indicatorWidth, name);
                verify(arrow.width <= half.width, name);
            }
            mouseClick(yearSpin, yearSpin.width - yearSpin.indicatorWidth / 2, yearSpin.height / 4);
            tryCompare(scene, "year", 2027);
            mouseClick(yearSpin, yearSpin.width - yearSpin.indicatorWidth / 2, yearSpin.height * 3 / 4);
            tryCompare(scene, "year", 2026);
        }

        function test_column_rows_move_with_small_arrow_buttons() {
            const expected = [["columnUpButton", "chevron-up", "Subir", "Mover coluna para cima"], ["columnDownButton", "chevron-down", "Descer", "Mover coluna para baixo"]];
            for (const [name, symbol, hint, accessibleName] of expected) {
                const button = findChild(row(1), name);
                verify(button !== null, name);
                compare(button.symbol, symbol);
                compare(button.hint, hint);
                compare(button.small, true);
                compare(button.text, "");
                compare(button.width, Theme.iconBoxSmall);
                compare(button.height, Theme.iconBoxSmall);
                verify(String(button.icon.source).endsWith("/icons/" + symbol + ".svg"), name);
                compare(button.Accessible.name, accessibleName);
            }
            // The first row does not go up, the last does not go down, a hidden column stays.
            verify(!findChild(row(0), "columnUpButton").enabled);
            verify(findChild(row(0), "columnDownButton").enabled);
            verify(!findChild(row(2), "columnUpButton").enabled);
            verify(!findChild(row(2), "columnDownButton").enabled);
            verify(findChild(row(3), "columnUpButton").enabled);
            verify(!findChild(row(3), "columnDownButton").enabled);
            mouseClick(findChild(row(1), "columnUpButton"));
            mouseClick(findChild(row(1), "columnDownButton"));
            compare(columnModel.calls, ["moveColumn 1 0", "moveColumn 1 2"]);
        }

        // Pictures of 2026-12-28: the text selected in a field was light on a light mark.
        function test_selected_text_is_readable_in_every_theme() {
            const field = createTemporaryObject(fieldComponent, scene);
            const theme = Theme.themeName;
            const hard = [];
            for (const name of Theme.allThemeOptions) {
                Theme.themeName = name;
                if (Theme.contrastRatio(field.selectedTextColor, field.selectionColor) < 4.5)
                    hard.push(name);
            }
            Theme.themeName = theme;
            compare(hard, []);
        }

        function test_column_rows_show_the_themed_check_box() {
            const locked = findChild(row(0), "columnVisibleBox");
            const free = findChild(row(1), "columnVisibleBox");
            verify(locked !== null && free !== null);
            // The box of the theme, as a check box with a text draws it, and nothing beside it.
            compare(free.indicator.width, evenBox.indicator.width);
            compare(free.indicator.height, evenBox.indicator.height);
            compare(free.indicator.radius, evenBox.indicator.radius);
            verify(Qt.colorEqual(free.indicator.color, evenBox.indicator.color));
            compare(free.width, free.indicator.width);
            compare(free.Accessible.name, "Alternar visibilidade da coluna Sit.");
            verify(free.checked && free.enabled);
            verify(locked.checked && !locked.enabled);
            verify(locked.opacity < free.opacity);
            verify(!findChild(row(2), "columnVisibleBox").checked);
            mouseClick(locked);
            compare(columnModel.calls, []);
            mouseClick(free);
            compare(columnModel.calls, ["setColumnVisibleByKey situacao false"]);
        }
    }
}
