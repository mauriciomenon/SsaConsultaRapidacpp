import QtQuick
import QtQuick.Controls
import SsaConsultaRapida

// Background of a PNG export (owner, 2026-11-23): light or dark, readable text, nothing else.
// The exporter draws with the chosen palette instead of the current theme.
Menu {
    id: root
    objectName: "exportBackgroundMenu"
    signal chosen(var colors)

    function openUnder(button) {
        Theme.openPopupAt(root, Overlay.overlay, button, button.width, button.height);
    }

    MenuItem {
        objectName: "exportLightBackgroundAction"
        text: "PNG com fundo claro"
        onTriggered: root.chosen(Theme.palettes["classico"])
    }
    MenuItem {
        objectName: "exportDarkBackgroundAction"
        text: "PNG com fundo escuro"
        onTriggered: root.chosen(Theme.palettes["ssa-dark"])
    }
}
