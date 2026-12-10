// Offscreen tests of the bar of a SAM tab (owner 2026-12-03, AreasLab section 7) on the local
// pages: each control is an icon button with its drawing and hint, the zoom percent is a label that
// still resets the zoom, the downloads count shows only above zero, and each click still does what
// it did before (back, forward, reload and the browser on a real page). Owner 2026-12-07 (P153):
// the native dark mode on a loaded page, with a switch on screen; the switch as a button of this
// bar is a Claude choice 2026-12-07, kept by the owner on 2026-12-08 (item 26).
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

    SignalSpy {
        id: darkSpy
        target: page
        signalName: "darkToggleRequested"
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
            page.dark = false;
            samCommands.running = false;
            samCommands.opened = [];
            zoomSpy.clear();
            downloadsSpy.clear();
            darkSpy.clear();
        }

        // Brightness (0..1) of one pixel of the page, well below the bar and the test page text.
        function pagePixelBrightness() {
            const image = grabImage(page);
            const color = image.pixel(page.width - 20, page.height - 20);
            return (color.r + color.g + color.b) / 3;
        }

        // P153 (owner 2026-12-07: a switch on screen). Claude choice 2026-12-07, not asked to the
        // owner: one drawing for the dark or light page; the hint names what a click gives, and a
        // click only asks the SAM area, which owns the choice for every tab.
        function test_dark_button_names_the_other_look_and_asks_the_area() {
            const button = findChild(page, "samPageDarkButton");
            verify(button !== null, "dark button");
            compare(button.symbol, "contrast");
            compare(button.width, Theme.iconBox);
            compare(button.height, Theme.iconBox);
            compare(button.hint, "Página escura");
            mouseClick(button);
            compare(darkSpy.count, 1);
            verify(!page.dark, "the page waits for the area");
            page.dark = true;
            compare(button.hint, "Página clara");
        }

        // The native dark mode of Qt WebEngine reaches a page already loaded, without a new load.
        function test_dark_flag_redraws_the_loaded_page_without_a_new_load() {
            page.load(samViewModel.homeUrl);
            loadedTitle("Inicio teste");
            verify(!page.view.settings.forceDarkMode, "light page");
            tryVerify(() => pagePixelBrightness() > 0.9, 20000, "white page before");
            const started = navigationSpy.count;
            page.dark = true;
            verify(page.view.settings.forceDarkMode, "dark page");
            tryVerify(() => pagePixelBrightness() < 0.3, 20000, "dark page after");
            compare(navigationSpy.count, started);
            page.dark = false;
            tryVerify(() => pagePixelBrightness() > 0.9, 20000, "white page again");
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
                    "hint": "Avançar"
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
            // Owner 2026-12-09: one step is 5% (was 10%).
            fuzzyCompare(zoomSpy.signalArguments[0][0], 0.95, 0.001);
            fuzzyCompare(zoomSpy.signalArguments[1][0], 1.05, 0.001);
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
