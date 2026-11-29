// SAM window (P126, first step): holds the SAM page outside the main window while it is
// measured. It lives for the whole session and is never hidden: closing minimizes it, so the
// web view and the SAM login stay while the app is open. The first show goes maximized to
// another monitor, or to the right half of the only one.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Window
import SsaConsultaRapida

Window {
    id: root
    objectName: "samWindow"

    required property var links
    required property var hostWindow
    property bool placed: false
    property int shownVisibility: Window.Windowed

    // Not a transient of the main window: on one monitor the app must come back in front of it.
    transientParent: null
    title: page.title.length > 0 ? "SAM - " + page.title : "SAM"
    color: Theme.window
    visible: false
    minimumWidth: 640
    minimumHeight: 480

    // A hidden window ends the WebView2 behind the page (Qt 6.12: the next call fails with
    // ERROR_INVALID_STATE, an assert in debug builds), and the SAM login with it.
    onClosing: function (close) {
        close.accepted = false;
        root.showMinimized();
    }
    onVisibilityChanged: {
        if (root.visibility === Window.Windowed || root.visibility === Window.Maximized)
            root.shownVisibility = root.visibility;
    }

    function openPage(url) {
        page.load(url);
        if (!root.placed)
            root.placeFirstTime();
        else if (root.visibility === Window.Minimized)
            root.visibility = root.shownVisibility;
        root.raise();
        root.requestActivate();
    }

    function placeFirstTime() {
        root.placed = true;
        const hostScreen = root.hostWindow.screen;
        const screens = Application.screens;
        for (let index = 0; index < screens.length; ++index) {
            const other = screens[index];
            if (other.name !== hostScreen.name) {
                // Size and place used after leaving maximized, inset so the title bar shows.
                root.width = Math.round(other.width * 0.8);
                root.height = Math.round(other.height * 0.8);
                root.x = other.virtualX + Math.round(other.width * 0.1);
                root.y = other.virtualY + Math.round(other.height * 0.1);
                root.showMaximized();
                return;
            }
        }
        // shortcut: x, y, width and height set the client area only, so the title bar (about
        // 31 px on Windows 11) gets a fixed allowance; use QWindow::frameMargins() from C++ if
        // a taller one shows up, or drop this when the page moves into the main window.
        const titleBarAllowance = 40;
        const halfWidth = Math.round(hostScreen.width / 2);
        root.x = hostScreen.virtualX + hostScreen.width - halfWidth;
        root.y = hostScreen.virtualY + titleBarAllowance;
        root.width = halfWidth;
        root.height = hostScreen.desktopAvailableHeight - titleBarAllowance;
        root.show();
    }

    SamPage {
        id: page
        anchors.fill: parent
        links: root.links
    }
}
