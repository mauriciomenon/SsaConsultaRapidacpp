pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

// Chooses which advanced filter cards are shown. One preference for every search tab; each
// change is applied and saved at once.
Popup {
    id: root
    objectName: "advancedCardSelectorPopup"
    required property var ui
    required property var trigger
    // [{key, label}] in grid order, and the keys of the cards the grid shows now.
    required property var cards
    required property var shownKeys

    parent: Overlay.overlay
    x: 0
    y: 0
    // Width and height follow the content: the longest card title and one row per card.
    width: Overlay.overlay !== null ? Math.min(implicitWidth, Overlay.overlay.width - Theme.popupMargin * 2) : implicitWidth
    height: 0
    modal: false
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    padding: 10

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
        const originBottomY = origin.y + root.trigger.height;
        const x = Theme.clampedPopupX(overlayRoot.width, origin.x + root.trigger.width, preferredWidth);
        const belowHeight = Theme.clampedPopupHeightBelow(boundsHeight, originBottomY + Theme.shortcutGap, preferredHeight, 0);
        const aboveHeight = Math.min(preferredHeight, origin.y - Theme.shortcutGap - Theme.popupMargin);
        // The filter panel sits at the bottom of the window: under the trigger when the whole
        // list fits there, otherwise on the side with more room, always against the trigger.
        if (belowHeight >= preferredHeight || (belowHeight > 0 && belowHeight >= aboveHeight)) {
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
        const clampedHeight = Theme.clampedPopupHeight(boundsHeight, preferredHeight, 0);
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

    contentItem: ColumnLayout {
        spacing: 8

        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true

            Column {
                spacing: 2

                Repeater {
                    model: root.cards

                    AppCheckBox {
                        id: cardChoice
                        required property var modelData
                        // Marked hidden but still on screen: its filter is active.
                        readonly property bool keptByFilter: !checked && root.shownKeys.indexOf(modelData.key) >= 0
                        objectName: "advancedCardChoice-" + modelData.key
                        height: 22
                        text: modelData.label + (keptByFilter ? " (filtro ativo)" : "")
                        checked: root.ui.advancedFilterHiddenCards.indexOf(modelData.key) < 0
                        onToggled: {
                            root.ui.setAdvancedFilterCardShown(modelData.key, checked);
                            checked = Qt.binding(() => root.ui.advancedFilterHiddenCards.indexOf(cardChoice.modelData.key) < 0);
                        }
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: Theme.border
        }

        ActionButton {
            objectName: "advancedCardShowAllButton"
            Layout.alignment: Qt.AlignRight
            text: "Mostrar todos"
            enabled: root.ui.advancedFilterHiddenCards.length > 0
            onClicked: root.ui.showAllAdvancedFilterCards()
        }
    }
}
