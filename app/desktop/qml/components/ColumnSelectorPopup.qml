// Window that chooses and orders the visible table columns, with select all, restore default,
// apply and revert. Owner 2026-12-03 (A21): a dialog window of its own with the native close
// button, in place of the popup with a large "Fechar" at the top.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import SsaConsultaRapida

Window {
    id: root
    objectName: "columnSelectorPopup"
    required property var viewModel
    property var columns: viewModel.columns
    property var columnFlow: viewModel.columnFlow
    readonly property int minPopupWidth: 320
    readonly property int maxPopupWidth: 760
    readonly property int minPopupHeight: 360
    readonly property int maxPopupHeight: 560

    title: "Alterar colunas visiveis"
    // Non modal, as the popup was: the table stays usable while the window is open.
    modality: Qt.NonModal
    flags: Qt.Dialog | Qt.WindowTitleHint | Qt.WindowCloseButtonHint
    color: Theme.panel
    minimumWidth: Math.max(root.minPopupWidth, content.implicitWidth + 2 * Theme.cardPadding)
    minimumHeight: Math.max(root.minPopupHeight, content.implicitHeight + 2 * Theme.cardPadding)
    width: root.maxPopupWidth
    height: root.maxPopupHeight

    // Every opening centers the window over the main window (its transient parent), inside the
    // work area of that window's screen.
    function open() {
        const owner = root.transientParent;
        // Asked for the main window: this one has no screen or frame of its own until shown.
        const area = root.viewModel.actions.workflows.availableWindowGeometry(owner);
        root.width = Math.min(root.width, area.width);
        root.height = Math.min(root.height, area.height);
        root.x = Math.max(area.x, Math.min(Math.round(owner.x + (owner.width - root.width) / 2), area.x + area.width - root.width));
        root.y = Math.max(area.y, Math.min(Math.round(owner.y + (owner.height - root.height) / 2), area.y + area.height - root.height));
        root.show();
        root.raise();
        root.requestActivate();
    }

    // The menu item only placed the popup; the window opens over the main window whatever the item.
    function openForTrigger(triggerItem) {
        root.open();
    }

    onVisibleChanged: {
        if (visible) {
            popupColumnList.applyOwnFilter();
        } else {
            popupColumnList.dropPendingFilter();
            // Only "Aplicar" keeps the staged columns; closing discards them (a no-op after apply).
            root.columnFlow.discardColumnSettings();
        }
    }

    Shortcut {
        sequence: "Esc"
        onActivated: root.close()
    }

    ColumnLayout {
        id: content
        objectName: "columnSelectorContent"
        anchors.fill: parent
        anchors.margins: Theme.cardPadding
        spacing: Theme.gap

        // No "Colunas" heading: the title bar already names the window.
        ColumnConfigList {
            id: popupColumnList
            objectName: "columnSelectorList"

            Layout.fillWidth: true
            Layout.fillHeight: true
            // The window already gives the margin: the list starts at the edge of the buttons.
            contentMargin: 0
            viewModel: root.columns
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.gap

            // No drawing in icons/ reads as "select all", so this one keeps its text.
            ActionButton {
                text: "Selecionar tudo"
                onClicked: root.columns.selectAll()
            }
            IconButton {
                objectName: "columnSelectorRestoreDefault"
                symbol: "reload"
                hint: "Restaurar padrao"
                onClicked: columnsRestoreConfirm.open()
            }

            Item {
                Layout.fillWidth: true
            }

            ActionButton {
                text: "Aplicar"
                onClicked: root.columnFlow.applyColumnSettings()
            }
            IconButton {
                symbol: "undo"
                hint: "Reverter"
                onClicked: root.columnFlow.discardColumnSettings()
            }
        }
    }

    RestoreListConfirm {
        id: columnsRestoreConfirm
        objectName: "columnSelectorRestoreConfirm"
        onAccepted: root.columnFlow.resetColumnSettings()
    }
}
