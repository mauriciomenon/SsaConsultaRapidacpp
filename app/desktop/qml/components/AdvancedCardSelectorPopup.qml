pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import SsaConsultaRapida

// Chooses which advanced filter cards are shown, or with columnFilters which per-column filter
// lines. One preference for every search tab; each change is applied and saved at once.
Popup {
    id: root
    objectName: "advancedCardSelectorPopup"
    required property var ui
    required property var trigger
    // [{key, label}] in grid order, and the keys of the cards the grid shows now.
    required property var cards
    required property var shownKeys
    property bool columnFilters: false
    // Owner 2026-12-14 (questionnaire P169, "metade da janela"): cap the popup height to half of
    // the window so long lists scroll instead of covering the window.
    readonly property real maxWindowHeightShare: 0.5

    parent: Overlay.overlay
    x: 0
    y: 0
    // Width and height follow the content: the longest card title and one row per card.
    width: Overlay.overlay !== null ? Math.min(implicitWidth, Overlay.overlay.width - Theme.popupMargin * 2) : implicitWidth
    height: 0
    modal: false
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    padding: Theme.popupPadding

    function resolvePopupGeometry(preferredWidth, preferredHeight) {
        const overlayRoot = Overlay.overlay;
        if (overlayRoot === null) {
            return {
                x: 0,
                y: root.trigger.height + Theme.shortcutGap,
                h: preferredHeight
            };
        }
        const origin = root.trigger.mapToItem(overlayRoot, 0, 0);
        const boundsHeight = overlayRoot.height;
        const cappedPreferredHeight = Math.min(preferredHeight, boundsHeight * root.maxWindowHeightShare);
        const originBottomY = origin.y + root.trigger.height;
        const x = Theme.clampedPopupX(overlayRoot.width, origin.x + root.trigger.width, preferredWidth);
        const belowHeight = Theme.clampedPopupHeightBelow(boundsHeight, originBottomY + Theme.shortcutGap, cappedPreferredHeight, 0);
        const aboveHeight = Math.min(cappedPreferredHeight, origin.y - Theme.shortcutGap - Theme.popupMargin);
        // The filter panel sits at the bottom of the window: under the trigger when the whole
        // list fits there, otherwise on the side with more room, always against the trigger.
        if (belowHeight >= cappedPreferredHeight || (belowHeight > 0 && belowHeight >= aboveHeight)) {
            return {
                x: x,
                y: originBottomY + Theme.shortcutGap,
                h: belowHeight
            };
        }
        if (aboveHeight > 0) {
            return {
                x: x,
                y: origin.y - Theme.shortcutGap - aboveHeight,
                h: aboveHeight
            };
        }
        const clampedHeight = Theme.clampedPopupHeight(boundsHeight, cappedPreferredHeight, 0);
        return {
            x: x,
            y: Theme.clampedPopupY(boundsHeight, origin.y, root.trigger.height, clampedHeight),
            h: clampedHeight
        };
    }

    function updatePopupPosition() {
        const geometry = root.resolvePopupGeometry(root.width, root.implicitHeight);
        root.x = geometry.x;
        root.y = geometry.y;
        root.height = geometry.h;
    }

    onAboutToShow: root.updatePopupPosition()
    onOpened: root.updatePopupPosition()
    onImplicitHeightChanged: {
        if (visible)
            root.updatePopupPosition();
    }
    // The width follows the content (a scroll bar comes and goes with the height): keep the
    // right edge against the trigger.
    onWidthChanged: {
        if (visible)
            root.updatePopupPosition();
    }

    // The trigger itself can move or change width (icon and text forms) while the list is open.
    Connections {
        target: root.trigger

        function onWidthChanged() {
            if (root.visible)
                root.updatePopupPosition();
        }

        function onXChanged() {
            if (root.visible)
                root.updatePopupPosition();
        }
    }

    // A window resized while the list is open moves the trigger and the bounds.
    Connections {
        target: root.parent

        function onWidthChanged() {
            if (root.visible)
                root.updatePopupPosition();
        }

        function onHeightChanged() {
            if (root.visible)
                root.updatePopupPosition();
        }
    }

    background: Rectangle {
        color: Theme.panelRaised
        border.color: Theme.border
        radius: Theme.radius
    }

    contentItem: AdvancedCardChoiceList {
        // Owner 2026-12-09 ("tambem corrigir em filtros avancados/por coluna"): the "Todos" box of
        // Preferencias in place of the "Mostrar todos" text button.
        allAsCheckBox: true
        // Owner 2026-12-09 (3 columns for column filters, 2 for advanced) and 2026-12-14 (P169
        // option A: shorten the Campos popup list instead of a tall single column).
        columnCount: root.columnFilters ? 3 : 2
        ui: root.ui
        cards: root.cards
        shownKeys: root.shownKeys
        columnFilters: root.columnFilters
    }
}
