// Qt Quick Test of the size of the theme window (owner 2026-12-10, "a tela de mudanca de tema esta
// menor do que o necessario"): it opens at the size its content needs, never smaller than before
// and inside the screen, and a message shown while it is open does not resize it (UI rule 4).
import QtQuick
import QtQuick.Window
import QtTest
import SsaConsultaRapida

Item {
    id: scene
    width: 200
    height: 120

    QtObject {
        id: uiStub
        property string theme: "ssa-dark"
        function saveUserTheme(name, base, colors) {
            return "";
        }
    }

    QtObject {
        id: viewModelStub
        property var ui: uiStub
        function copyTextToClipboard(text) {
        }
    }

    ThemeDialog {
        id: themeWindow
        viewModel: viewModelStub
    }

    TestCase {
        name: "ThemeWindow"
        when: windowShown

        function named(name) {
            const found = findChild(themeWindow, name);
            verify(found !== null, name);
            return found;
        }

        // The column of the colors box: the title row and the grid of colors.
        function colorsColumn() {
            return named("themeColorsGrid").parent;
        }

        function openWindow() {
            themeWindow.open();
            tryVerify(() => themeWindow.visible && colorsColumn().width > 0);
        }

        function cleanup() {
            if (themeWindow.visible)
                themeWindow.reject();
        }

        function test_opens_at_the_size_of_its_colors() {
            openWindow();
            const column = colorsColumn();
            verify(themeWindow.width >= Theme.themeDialogPreferredWidth && themeWindow.height >= Theme.themeDialogPreferredHeight, themeWindow.width + "x" + themeWindow.height);
            // Every color whole where the screen has room; the window as large as the screen
            // allows where it has not (the offscreen screen of ctest is 800 px wide).
            const roomWidth = Screen.desktopAvailableWidth - 2 * Theme.windowEdgeMargin;
            const roomHeight = Screen.desktopAvailableHeight - 2 * Theme.windowEdgeMargin;
            if (themeWindow.width < roomWidth)
                verify(column.width >= column.implicitWidth, column.width + " of " + column.implicitWidth);
            else
                compare(themeWindow.width, roomWidth);
            if (themeWindow.height < roomHeight)
                verify(column.height >= column.implicitHeight, column.height + " of " + column.implicitHeight);
            else
                compare(themeWindow.height, roomHeight);
        }

        // Owner 2026-12-09 (rule 87): Esc leaves the window without choosing the theme on test.
        function test_escape_closes_and_gives_the_theme_back() {
            openWindow();
            tryVerify(() => themeWindow.active, 5000, "window active");
            themeWindow.pendingTheme = "paper";
            uiStub.theme = "paper";
            keyClick(Qt.Key_Escape);
            tryVerify(() => !themeWindow.visible, 5000, "window closed by Esc");
            compare(uiStub.theme, "ssa-dark");
        }

        // Nor does it widen the next opening: the hidden window measures its colors again (a
        // stale measure opened it 955 px wide for 810 on 2026-12-10).
        function test_a_message_does_not_resize_the_window() {
            openWindow();
            const editor = named("themeColorsBox").parent;
            const needed = editor.neededSize();
            const opened = Qt.size(themeWindow.width, themeWindow.height);
            const cell = named("themeColorsGrid").children.find(item => item.objectName === "themeColor_window");
            const hex = cell.children.find(item => item.objectName === "themeColorHex_window");
            hex.text = "#123456";
            hex.editingFinished();
            compare(named("themeColorsMessage").text, "Cores alteradas e não salvas");
            wait(50);
            compare(Qt.size(themeWindow.width, themeWindow.height), opened);
            themeWindow.reject();
            tryVerify(() => !themeWindow.visible);
            compare(editor.neededSize(), needed);
        }
    }
}
