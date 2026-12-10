// Qt Quick Test of the column selector window (owner 2026-12-03, A21): a dialog window of its own
// with the native close button in place of the popup with a large "Fechar", icon buttons beside
// "Aplicar", the theme padding around the content, and every opening centered over the main
// window inside the work area of its screen.
import QtQuick
import QtQuick.Controls
import QtTest
import SsaConsultaRapida
import "../components" as Components

Item {
    id: scene
    width: 200
    height: 120

    // No rows: the arrow buttons of the list rows are not under test here.
    ListModel {
        id: columnsStub
        function setFilterText(text) {
        }
    }

    QtObject {
        id: flowStub
        property int discarded: 0
        property int restored: 0
        function discardColumnSettings() {
            discarded += 1;
        }
        function resetColumnSettings() {
            restored += 1;
        }
    }

    QtObject {
        id: workflowsStub
        // Work area of the screen: large, unless a test makes it small.
        property rect area: Qt.rect(0, 0, 4000, 3000)
        property var askedFor: null
        function availableWindowGeometry(window) {
            askedFor = window;
            return area;
        }
    }

    QtObject {
        id: viewModelStub
        property var columns: columnsStub
        property var columnFlow: flowStub
        property var actions: ({
                "workflows": workflowsStub
            })
    }

    Window {
        id: mainWindow
        x: 100
        y: 80
        width: 900
        height: 700
        visible: true
    }

    Components.ColumnSelectorPopup {
        id: selector
        viewModel: viewModelStub
        transientParent: mainWindow
    }

    TestCase {
        name: "ColumnSelectorWindow"
        when: windowShown

        function descendants(item) {
            let found = [];
            for (const child of item.children)
                found = found.concat([child], descendants(child));
            return found;
        }

        function verifyCenteredOverMainWindow() {
            const offsetX = selector.x + selector.width / 2 - (mainWindow.x + mainWindow.width / 2);
            const offsetY = selector.y + selector.height / 2 - (mainWindow.y + mainWindow.height / 2);
            verify(Math.abs(offsetX) <= 1, "horizontal offset " + offsetX);
            verify(Math.abs(offsetY) <= 1, "vertical offset " + offsetY);
        }

        function init() {
            workflowsStub.area = Qt.rect(0, 0, 4000, 3000);
            workflowsStub.askedFor = null;
            selector.width = selector.maxPopupWidth;
            selector.height = selector.maxPopupHeight;
            flowStub.discarded = 0;
        }

        function cleanup() {
            selector.close();
        }

        function test_root_is_a_dialog_window_with_the_title() {
            verify(selector instanceof Window);
            compare(selector.title, "Alterar colunas visíveis");
            compare(selector.flags & Qt.Dialog, Qt.Dialog);
            verify((selector.flags & Qt.WindowCloseButtonHint) !== 0);
            // The popup it replaces was not modal either.
            compare(selector.modality, Qt.NonModal);
            verify(selector.transientParent === mainWindow);
        }

        function test_no_fechar_and_icon_buttons_beside_aplicar() {
            const items = descendants(selector.contentItem);
            verify(items.length > 0);
            verify(!items.some(item => item.text === "Fechar"));
            // "instanceof AbstractButton" is false here even for the buttons (2026-12-04 run):
            // a button is what has the clicked signal and the checkable property.
            const buttons = items.filter(item => item.clicked !== undefined && item.checkable !== undefined);
            const iconButtons = buttons.filter(button => button.symbol !== undefined);
            compare(iconButtons.map(button => button.hint), ["Restaurar padrão", "Reverter"]);
            compare(iconButtons.map(button => button.symbol), ["reload", "undo"]);
            verify(iconButtons.every(button => button.text === ""));
            // "Selecionar tudo" keeps its text: no drawing in icons/ reads as "select all".
            compare(buttons.filter(button => button.text.length > 0).map(button => button.text), ["Selecionar tudo", "Aplicar"]);
        }

        function test_minimum_size_fits_the_content_and_the_list_takes_the_extra_room() {
            const content = findChild(selector.contentItem, "columnSelectorContent");
            const list = findChild(selector.contentItem, "columnSelectorList");
            verify(content !== null);
            verify(list !== null);
            verify(selector.minimumWidth >= content.implicitWidth + 2 * Theme.cardPadding);
            verify(selector.minimumHeight >= content.implicitHeight + 2 * Theme.cardPadding);
            selector.open();
            tryVerify(() => selector.visible);
            compare(content.x, Theme.cardPadding);
            compare(content.y, Theme.cardPadding);
            tryCompare(content, "width", selector.width - 2 * Theme.cardPadding);
            tryCompare(content, "height", selector.height - 2 * Theme.cardPadding);
            const listHeight = list.height;
            selector.height += 100;
            tryCompare(list, "height", listHeight + 100);
        }

        function test_every_opening_centers_over_the_main_window() {
            // The menu item that asks does not place the window any more.
            selector.openForTrigger(scene);
            tryVerify(() => selector.visible);
            verifyCenteredOverMainWindow();
            selector.close();
            tryVerify(() => !selector.visible);
            mainWindow.x = 300;
            mainWindow.y = 200;
            tryCompare(mainWindow, "x", 300);
            tryCompare(mainWindow, "y", 200);
            selector.open();
            tryVerify(() => selector.visible);
            verifyCenteredOverMainWindow();
        }

        function test_opening_keeps_the_window_inside_the_work_area() {
            workflowsStub.area = Qt.rect(50, 40, 600, 400);
            selector.open();
            tryVerify(() => selector.visible);
            // The work area is the one of the main window's screen.
            verify(workflowsStub.askedFor === mainWindow);
            verify(selector.x >= 50 && selector.x + selector.width <= 650, "x " + selector.x + " width " + selector.width);
            verify(selector.y >= 40 && selector.y + selector.height <= 440, "y " + selector.y + " height " + selector.height);
        }

        function test_escape_closes_and_discards_the_staged_columns() {
            selector.open();
            tryVerify(() => selector.active);
            keyClick(Qt.Key_Escape);
            tryVerify(() => !selector.visible);
            compare(flowStub.discarded, 1);
        }

        // Owner 2026-12-08 (item 21): "Restaurar padrao" asks first; "Cancelar" changes nothing.
        function test_restore_default_asks_first() {
            selector.open();
            tryVerify(() => selector.visible);
            const button = findChild(selector.contentItem, "columnSelectorRestoreDefault");
            const confirm = findChild(selector, "columnSelectorRestoreConfirm");
            verify(button !== null && confirm !== null);
            const restored = flowStub.restored;
            button.clicked();
            tryVerify(() => confirm.opened);
            compare(flowStub.restored, restored);
            verify(descendants(confirm.contentItem).some(item => item.text === "Restaurar o padrão desta lista?"));
            // Inside the window.
            verify(confirm.x >= 0 && confirm.x + confirm.width <= selector.width, "x " + confirm.x);
            verify(confirm.y >= 0 && confirm.y + confirm.height <= selector.height, "y " + confirm.y);
            findChild(confirm, "restoreListCancel").clicked();
            tryVerify(() => !confirm.visible);
            compare(flowStub.restored, restored);

            button.clicked();
            tryVerify(() => confirm.opened);
            findChild(confirm, "restoreListAccept").clicked();
            tryVerify(() => !confirm.visible);
            compare(flowStub.restored, restored + 1);
            verify(selector.visible, "the window stays open");
        }
    }
}
