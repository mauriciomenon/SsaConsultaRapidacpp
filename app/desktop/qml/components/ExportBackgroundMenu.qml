import QtQuick
import QtQuick.Controls
import SsaConsultaRapida

// Background of a PNG export (owner, 2026-11-23): light or dark, readable text, nothing else.
// The exporter draws with the chosen palette instead of the current theme.
AppMenu {
    id: root
    objectName: "exportBackgroundMenu"
    signal chosen(var colors)

    function openUnder(button) {
        // Right edge on the trigger's right edge, opening below it.
        Theme.openPopupAt(root, Overlay.overlay, button, button.width - root.width, button.height);
    }

    MenuItem {
        objectName: "exportLightBackgroundAction"
        text: "Fundo claro"
        onTriggered: root.chosen(Theme.palettes["classico"])
    }
    MenuItem {
        objectName: "exportDarkBackgroundAction"
        text: "Fundo escuro"
        onTriggered: root.chosen(Theme.palettes["ssa-dark"])
    }
}
