// Qt Quick Test of IconButton (owner 2026-12-03): one square box from the theme, a drawing chosen
// by name, and a hint that is both the tooltip and the accessible name.
import QtQuick
import QtQuick.Controls
import QtTest
import SsaConsultaRapida
import "../components" as Components

// The buttons sit beside the TestCase, not inside it: a TestCase is invisible and its children
// get no mouse events.
Item {
    id: scene
    width: 220
    height: 90

    Components.IconButton {
        id: normalButton
        x: 10
        y: 10
        symbol: "undo"
        hint: "Desfazer"
    }

    Components.IconButton {
        id: smallButton
        x: 60
        y: 10
        symbol: "close"
        hint: "Fechar aba"
        small: true
        danger: true
    }

    Components.IconButton {
        id: compactButton
        x: 100
        y: 10
        symbol: "enter"
        hint: "Aplicar"
        density: "compact"
    }

    Components.IconButton {
        id: disabledButton
        x: 140
        y: 10
        symbol: "enter"
        hint: "Aplicar"
        density: "comfortable"
        enabled: false
    }

    Components.IconButton {
        id: symbolAndTextButton
        x: 180
        y: 10
        symbol: "copy"
        text: "Copiar PNG"
        hint: "Copiar PNG"
    }

    Components.IconButton {
        id: textOnlyButton
        x: 10
        y: 50
        text: "A"
        hint: "Letra"
    }

    SignalSpy {
        id: clicks
        target: normalButton
        signalName: "clicked"
    }

    SignalSpy {
        id: disabledClicks
        target: disabledButton
        signalName: "clicked"
    }

    TestCase {
        name: "IconButton"
        when: windowShown

        function test_box_is_the_theme_square_for_each_size_and_density() {
            compare(normalButton.width, Theme.iconBox);
            compare(normalButton.height, Theme.iconBox);
            compare(smallButton.width, Theme.iconBoxSmall);
            compare(smallButton.height, Theme.iconBoxSmall);
            compare(compactButton.width, Theme.iconBox - 4);
            compare(compactButton.height, Theme.iconBox - 4);
            compare(disabledButton.width, Theme.iconBox + 4);
            compare(disabledButton.height, Theme.iconBox + 4);
            compare(normalButton.icon.width, Theme.iconSize);
            compare(normalButton.icon.height, Theme.iconSize);
            // Owner 2026-12-03: the small box keeps the full drawing, a smaller one was hard to read.
            compare(smallButton.icon.width, Theme.iconSize);
            compare(smallButton.icon.height, Theme.iconSize);
        }

        function test_symbol_names_the_drawing_file() {
            const source = String(normalButton.icon.source);
            verify(source.endsWith("/icons/undo.svg"), source);
        }

        function test_hint_is_the_tooltip_and_the_accessible_name() {
            compare(normalButton.ToolTip.text, "Desfazer");
            compare(normalButton.Accessible.name, "Desfazer");
        }

        function test_click_reaches_only_an_enabled_button() {
            mouseClick(normalButton);
            compare(clicks.count, 1);
            mouseClick(disabledButton);
            compare(disabledClicks.count, 0);
        }

        function test_danger_colors_the_drawing_only_while_pointed_or_pressed() {
            mouseMove(scene, 5, 80);
            compare(smallButton.foreground, Theme.text);
            mousePress(smallButton);
            compare(smallButton.fill, Theme.dangerSoft);
            compare(smallButton.foreground, Theme.readableText(Theme.dangerSoft, Theme.dangerStrong));
            mouseRelease(smallButton);
        }

        function test_pressed_drawing_stays_readable_on_its_fill() {
            mouseMove(scene, 5, 80);
            mousePress(compactButton);
            compare(compactButton.fill, Theme.accentSoft);
            verify(Theme.contrastRatio(compactButton.foreground, compactButton.fill) >= 4.5);
            mouseRelease(compactButton);
        }

        // Review 2026-12-03: a text given with a drawing was drawn beside it, out of the box.
        function test_a_drawing_hides_a_text_given_with_it() {
            compare(symbolAndTextButton.display, AbstractButton.IconOnly);
            compare(symbolAndTextButton.width, Theme.iconBox);
            compare(textOnlyButton.display, AbstractButton.TextOnly);
        }

        // Review 2026-12-03: the hover fill and the tooltip had no test.
        function test_pointing_fills_the_box_and_shows_the_hint() {
            // The offscreen platform turns the hover effects off (QStyleHints::useHoverEffects),
            // and the button follows it; on the desktop it is on.
            normalButton.hoverEnabled = true;
            mouseMove(scene, 5, 80);
            compare(normalButton.fill, Qt.rgba(0, 0, 0, 0));
            mouseMove(normalButton, normalButton.width / 2, normalButton.height / 2);
            tryCompare(normalButton, "hovered", true);
            compare(normalButton.fill, Theme.rowAlt);
            tryCompare(normalButton.ToolTip.toolTip, "visible", true);
            mouseMove(scene, 5, 80);
            tryCompare(normalButton, "hovered", false);
        }

        // Owner 2026-12-07 (questionnaire 2): the chart export and table commands are drawings.
        function test_chart_command_drawings_load_in_the_icon_square() {
            for (const name of ["export-csv", "export-png", "export-svg", "table"]) {
                const image = createTemporaryQmlObject("import QtQuick; Image {}", scene);
                image.source = Qt.resolvedUrl("../icons/" + name + ".svg");
                tryCompare(image, "status", Image.Ready);
                compare(image.implicitWidth, 16, name);
                compare(image.implicitHeight, 16, name);
            }
        }
    }
}
