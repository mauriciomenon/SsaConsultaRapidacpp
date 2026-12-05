// Offscreen tests of the bar of a SAM tab (owner 2026-12-03, AreasLab section 7) on the local
// pages: each control is an icon button with its drawing and hint, the zoom percent is a label that
// still resets the zoom, the downloads count shows only above zero, and each click still does what
// it did before (back, forward, reload and the browser on a real page).
import QtQuick
import QtTest
import QtWebEngine
import SsaConsultaRapida

Item {
    id: host
    width: 1000
    height: 700

    QtObject {
        id: samViewModel
        property url homeUrl: Qt.resolvedUrl("pages/home.html")
        function isSamPage(url) {
            const text = String(url);
            return text === "about:blank" || text.startsWith("file:");
        }
    }

    QtObject {
        id: samCommands
        property bool running: false
        property bool lastSucceeded: true
        property string lastStatus: "succeeded"
        property var opened: []
        signal lastResultChanged
        function openWebPage(url) {
            samCommands.opened = samCommands.opened.concat([String(url)]);
            samCommands.lastResultChanged();
        }
    }

    // No storage name: off the record, nothing written to disk. The profile exists only once the
    // prototype is complete, so the page gets it then, as in SamArea.
    WebEngineProfilePrototype {
        id: profilePrototype
    }
    Component.onCompleted: page.profile = profilePrototype.instance()

    SamPage {
        id: page
        width: host.width
        height: 500
        viewModel: samViewModel
        commands: samCommands
        profile: null
    }

    // A tab whose profile another window holds: no page under the bar.
    SamPage {
        id: noPage
        y: page.height
        width: host.width
        height: host.height - page.height
        viewModel: samViewModel
        commands: samCommands
        profile: null
    }

    SignalSpy {
        id: zoomSpy
        target: page
        signalName: "zoomRequested"
    }

    SignalSpy {
        id: downloadsSpy
        target: page
        signalName: "downloadsRequested"
    }

    SignalSpy {
        id: navigationSpy
        target: page
        signalName: "navigationStarted"
    }

    TestCase {
        name: "SamBar"
        when: windowShown

        function loadedTitle(title) {
            tryVerify(() => page.view !== null && !page.view.loading && page.title === title, 20000, "page is " + title);
        }

        function init() {
            page.zoomFactor = 1.0;
            page.downloadCount = 0;
            samCommands.running = false;
            samCommands.opened = [];
            zoomSpy.clear();
            downloadsSpy.clear();
        }

        function test_icon_button_data() {
            return [
                {
                    "tag": "back",
                    "name": "samPageBackButton",
                    "symbol": "arrow-left",
                    "hint": "Voltar"
                },
                {
                    "tag": "forward",
                    "name": "samPageForwardButton",
                    "symbol": "arrow-right",
                    "hint": "Avancar"
                },
                {
                    "tag": "reload",
                    "name": "samPageReloadButton",
                    "symbol": "reload",
                    "hint": "Recarregar"
                },
                {
                    "tag": "zoom out",
                    "name": "samPageZoomOutButton",
                    "symbol": "minus",
                    "hint": "Diminuir zoom"
                },
                {
                    "tag": "zoom in",
                    "name": "samPageZoomInButton",
                    "symbol": "plus",
                    "hint": "Aumentar zoom"
                },
                {
                    "tag": "downloads",
                    "name": "samDownloadsButton",
                    "symbol": "download",
                    "hint": "Downloads"
                },
                {
                    "tag": "browser",
                    "name": "samPageBrowserButton",
                    "symbol": "external",
                    "hint": "Abrir no navegador"
                }
            ];
        }

        function test_icon_button(data) {
            const button = findChild(page, data.name);
            verify(button !== null, data.name);
            compare(button.symbol, data.symbol);
            compare(button.hint, data.hint);
            compare(button.width, Theme.iconBox);
            compare(button.height, Theme.iconBox);
        }

        function test_zoom_percent_is_a_label_that_resets_on_click() {
            const percent = findChild(page, "samPageZoomResetButton");
            verify(percent !== null, "zoom percent");
            // A label, not a button: it has no clicked signal.
            compare(percent.clicked, undefined);
            compare(percent.text, "100%");
            page.zoomFactor = 1.1;
            compare(percent.text, "110%");
            mouseClick(percent);
            compare(zoomSpy.count, 1);
            compare(zoomSpy.signalArguments[0][0], 1.0);
        }

        function test_zoom_buttons_ask_one_step_from_the_current_zoom() {
            mouseClick(findChild(page, "samPageZoomOutButton"));
            mouseClick(findChild(page, "samPageZoomInButton"));
            compare(zoomSpy.count, 2);
            fuzzyCompare(zoomSpy.signalArguments[0][0], 0.9, 0.001);
            fuzzyCompare(zoomSpy.signalArguments[1][0], 1.1, 0.001);
        }

        function test_downloads_count_shows_only_above_zero() {
            const count = findChild(page, "samDownloadsCount");
            verify(count !== null, "downloads count");
            verify(!count.visible, "count at zero");
            page.downloadCount = 3;
            verify(count.visible, "count above zero");
            compare(count.text, "3");
        }

        // The downloads popup anchors to the button that asked for it.
        function test_downloads_button_hands_itself_to_the_popup() {
            const button = findChild(page, "samDownloadsButton");
            mouseClick(button);
            compare(downloadsSpy.count, 1);
            verify(downloadsSpy.signalArguments[0][0] === button, "trigger of the downloads popup");
        }

        // Back, forward, reload and the browser need a page; zoom and downloads do not.
        function test_page_buttons_wait_for_a_page() {
            for (const name of ["samPageBackButton", "samPageForwardButton", "samPageReloadButton", "samPageBrowserButton"])
                verify(!findChild(noPage, name).enabled, name);
            for (const name of ["samPageZoomOutButton", "samPageZoomInButton", "samDownloadsButton"])
                verify(findChild(noPage, name).enabled, name);
        }

        function test_page_buttons_drive_the_page() {
            const back = findChild(page, "samPageBackButton");
            const forward = findChild(page, "samPageForwardButton");
            const browser = findChild(page, "samPageBrowserButton");
            page.load(samViewModel.homeUrl);
            loadedTitle("Inicio teste");
            page.load(Qt.resolvedUrl("pages/report.html"));
            loadedTitle("Relatorio teste");

            tryVerify(() => back.enabled, 20000, "back after two pages");
            mouseClick(back);
            loadedTitle("Inicio teste");
            tryVerify(() => forward.enabled, 20000, "forward after back");
            mouseClick(forward);
            loadedTitle("Relatorio teste");

            const started = navigationSpy.count;
            mouseClick(findChild(page, "samPageReloadButton"));
            tryVerify(() => navigationSpy.count > started, 20000, "reload starts a load");
            loadedTitle("Relatorio teste");

            mouseClick(browser);
            compare(samCommands.opened.length, 1);
            verify(samCommands.opened[0].endsWith("report.html"), samCommands.opened[0]);
            samCommands.running = true;
            verify(!browser.enabled, "browser while a command runs");
        }
    }
}
