// Offscreen tests of the SAM tabs (P126) on local pages: a new-window link and window.open become
// tabs, window.close and the close mark close them, an outside link is refused and handed to the
// browser, "Consulta" shows the search, and a saved page reaches the saved files list.
import QtCore
import QtQuick
import QtTest
import SsaConsultaRapida

Item {
    id: host
    width: 1000
    height: 700

    QtObject {
        id: samViewModel
        property bool available: true
        property url homeUrl: Qt.resolvedUrl("pages/home.html")
        property string lastError: ""
        property var saved: []
        function isSamPage(url) {
            // outside.html loads like any page, but stands for a page off the SAM site.
            const text = String(url);
            return text === "about:blank" || (text.startsWith("file:") && !text.endsWith("outside.html"));
        }
        function ssaUrl(number) {
            return "";
        }
        function pdfFilePath(folder, title) {
            return folder + "/sam_quick_test.pdf";
        }
        function recordSavedFile(kind, sourceUrl, filePath) {
            samViewModel.saved = samViewModel.saved.concat([kind + " " + filePath]);
        }
        function recordDownload(sourceUrl, directory, fileName) {
            const path = directory + "/" + fileName;
            samViewModel.recordSavedFile("download", sourceUrl, path);
            return path;
        }
    }

    QtObject {
        id: samCommands
        property bool running: false
        property bool lastSucceeded: true
        property string lastMessage: ""
        property var opened: []
        signal lastResultChanged
        function openWebPage(url) {
            samCommands.opened = samCommands.opened.concat([String(url)]);
            samCommands.lastResultChanged();
        }
    }

    SamTabBar {
        id: bar
        width: host.width
        area: area
    }

    SamArea {
        id: area
        y: bar.height
        width: host.width
        height: host.height - bar.height
        viewModel: samViewModel
        commands: samCommands
        profileName: "sam_quick_test"
    }

    TestCase {
        name: "SamTabs"
        when: windowShown

        // Local path of the temp URL on both systems: file:///C:/x -> C:/x and file:///tmp -> /tmp.
        readonly property string folder: decodeURIComponent(String(StandardPaths.writableLocation(StandardPaths.TempLocation)).replace(/^file:\/\/(\/(?=[A-Za-z]:))?/, ""))

        function loadedPage(index, title) {
            tryVerify(() => area.pageAt(index) !== null && area.pageAt(index).view !== null && !area.pageAt(index).view.loading && area.pageAt(index).title === title, 20000, "page " + index + " is " + title);
            return area.pageAt(index);
        }

        function test_1_new_window_link_becomes_a_tab_and_the_close_mark_closes_it() {
            area.openTab(samViewModel.homeUrl, null);
            const home = loadedPage(0, "Inicio teste");
            compare(area.currentIndex, 0);
            tryCompare(bar, "currentIndex", 1);

            home.view.runJavaScript("document.getElementById('blank').click()");
            tryCompare(area, "count", 2, 20000);
            compare(area.currentIndex, 1);
            loadedPage(1, "Relatorio teste");
            tryCompare(bar, "currentIndex", 2);

            // The real close mark inside the tab, not the area function.
            const closeMark = findChild(bar, "closeSamTabButton_1");
            verify(closeMark !== null, "close mark of tab 1");
            closeMark.click();
            compare(area.count, 1);
            compare(area.currentIndex, 0);
            tryCompare(bar, "currentIndex", 1);
        }

        function test_2_window_open_becomes_a_tab_and_window_close_closes_it() {
            const home = loadedPage(0, "Inicio teste");
            home.view.runJavaScript("window.open('popup.html')");
            tryCompare(area, "count", 2, 20000);
            tryCompare(area, "count", 1, 20000);
            compare(area.currentIndex, 0);
        }

        function test_3_an_outside_link_is_refused_and_handed_to_the_browser() {
            const home = loadedPage(0, "Inicio teste");
            home.view.runJavaScript("document.getElementById('outside').click()");
            tryVerify(() => home.blockedUrl.endsWith("outside.html"), 20000, home.blockedUrl);
            verify(home.statusText.startsWith("Fora do SAM"), home.statusText);
            // Refused before it loads: the page and its title stay on the SAM page.
            wait(1500);
            compare(home.title, "Inicio teste");
            verify(String(home.view.url).endsWith("home.html"), String(home.view.url));
            home.openInBrowser();
            verify(samCommands.opened[samCommands.opened.length - 1].endsWith("outside.html"));
            home.reload();
            tryCompare(home, "blockedUrl", "", 20000);
        }

        function test_4_consulta_shows_the_search_and_a_tab_returns() {
            bar.itemAt(0).click();
            compare(area.currentIndex, -1);
            bar.itemAt(1).click();
            compare(area.currentIndex, 0);
        }

        function test_5_a_saved_page_goes_to_the_saved_files_list() {
            const home = loadedPage(0, "Inicio teste");
            const target = folder + "/sam_quick_test_page.mhtml";
            home.view.save(target);
            tryVerify(() => samViewModel.saved.some(entry => entry.startsWith("download ") && entry.endsWith("sam_quick_test_page.mhtml")), 20000, String(samViewModel.saved));
        }
    }
}
