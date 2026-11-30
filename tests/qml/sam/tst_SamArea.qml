// Offscreen tests of the SAM tabs (P126) on local pages: a new-window link and window.open become
// tabs, window.close and the close mark close them, an outside link is refused and handed to the
// browser, "Consulta" shows the search, a saved page reaches the saved files list and the
// downloads list, the zoom keys and the failure notices. Each test runs alone too: init() opens
// the home tab when none is open, and the runner removes the saved pages at the end.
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
        // Makes the next recordSavedFile fail like a full disk.
        property bool failRecord: false
        property int activeTransfers: 0
        property int startedTransfers: 0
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
            if (samViewModel.failRecord) {
                samViewModel.lastError = "Lista de arquivos do SAM nao gravada (detalhes no log)";
                return;
            }
            samViewModel.lastError = "";
            samViewModel.saved = samViewModel.saved.concat([kind + " " + filePath]);
        }
        function recordDownload(sourceUrl, directory, fileName) {
            const path = directory + "/" + fileName;
            samViewModel.recordSavedFile("download", sourceUrl, path);
            return path;
        }
        // Stands in for the runnable file rule, which SamPageViewModelTest checks on its list.
        function canOpenFile(path) {
            return String(path).length > 0 && !String(path).includes("runnable");
        }
        function transferStarted() {
            samViewModel.activeTransfers += 1;
            samViewModel.startedTransfers += 1;
        }
        function transferFinished() {
            samViewModel.activeTransfers -= 1;
        }
    }

    QtObject {
        id: samCommands
        property bool running: false
        property bool lastSucceeded: true
        property string lastStatus: "succeeded"
        property string lastMessage: ""
        property var opened: []
        property var paths: []
        signal lastResultChanged
        function openWebPage(url) {
            samCommands.opened = samCommands.opened.concat([String(url)]);
            samCommands.lastResultChanged();
        }
        function openPath(path) {
            samCommands.paths = samCommands.paths.concat([String(path)]);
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

        // Owner 2026-11-30 (item 20): every test starts from the home tab, so each runs alone.
        function init() {
            if (area.count === 0)
                area.openTab(samViewModel.homeUrl, null);
        }

        function test_1_new_window_link_becomes_a_tab_and_the_close_mark_closes_it() {
            // The home tab comes from init().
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

        // Item 5: the refusal lands on the tab that asked, even with "Consulta" in front.
        function test_6_an_outside_window_open_is_refused_on_its_own_tab_while_consulta_is_shown() {
            const home = loadedPage(0, "Inicio teste");
            area.currentIndex = -1;
            home.view.runJavaScript("window.open('outside.html')");
            tryVerify(() => home.blockedUrl.endsWith("outside.html"), 20000, home.blockedUrl);
            compare(area.count, 1);
            area.currentIndex = 0;
            home.reload();
            tryCompare(home, "blockedUrl", "", 20000);
        }

        // Item 7: a saved files list failure is a notice of the area until the next load, not a
        // failed state of the tabs.
        function test_7_a_failed_saved_files_list_shows_as_a_notice_until_the_next_load() {
            const home = loadedPage(0, "Inicio teste");
            samViewModel.failRecord = true;
            home.view.save(folder + "/sam_quick_test_fail.mhtml");
            tryVerify(() => area.notice.indexOf("nao gravada") >= 0, 20000, area.notice);
            samViewModel.failRecord = false;
            verify(area.notice.startsWith("Baixado: "), area.notice);
            verify(!home.failed, home.statusText);
            compare(home.statusText, area.notice);
            home.reload();
            tryCompare(area, "notice", "", 20000);
            loadedPage(0, "Inicio teste");
            verify(!home.failed, home.statusText);
            samViewModel.lastError = "";
        }

        // Item 19: the hand-off failure names the system, not Windows (Linux has the tabs too).
        function test_8_a_failed_hand_off_names_the_system() {
            const home = loadedPage(0, "Inicio teste");
            samCommands.lastSucceeded = false;
            samCommands.lastStatus = "failed";
            home.openInBrowser();
            samCommands.lastSucceeded = true;
            samCommands.lastStatus = "succeeded";
            verify(home.errorText.indexOf("o sistema") >= 0, home.errorText);
            verify(home.errorText.indexOf("Windows") < 0, home.errorText);
            home.reload();
            compare(home.errorText, "");
        }

        function test_9a_zoom_keys_and_buttons_change_and_reset_the_zoom_of_the_tab_in_front() {
            const home = loadedPage(0, "Inicio teste");
            area.currentIndex = 0;
            compare(area.zoomFactor, 1.0);
            keySequence("Ctrl+=");
            compare(area.zoomFactor, 1.1);
            tryVerify(() => Math.abs(home.view.zoomFactor - 1.1) < 0.001, 5000, String(home.view.zoomFactor));
            keySequence("Ctrl+-");
            keySequence("Ctrl+-");
            compare(area.zoomFactor, 0.9);
            keySequence("Ctrl+0");
            compare(area.zoomFactor, 1.0);
            // With "Consulta" in front the keys do nothing.
            area.currentIndex = -1;
            keySequence("Ctrl+=");
            compare(area.zoomFactor, 1.0);
            area.currentIndex = 0;
            findChild(home, "samPageZoomInButton").click();
            const reset = findChild(home, "samPageZoomResetButton");
            compare(reset.text, "110%");
            reset.click();
            compare(area.zoomFactor, 1.0);
            tryVerify(() => Math.abs(home.view.zoomFactor - 1.0) < 0.001, 5000, String(home.view.zoomFactor));
        }

        function test_9b_a_saved_page_is_listed_and_opens_only_on_click_never_a_runnable_one() {
            const home = loadedPage(0, "Inicio teste");
            const before = area.downloads.length;
            const startedBefore = samViewModel.startedTransfers;
            home.view.save(folder + "/sam_quick_test_list.mhtml");
            tryVerify(() => area.downloads.length === before + 1 && area.downloads[before].done, 20000, String(area.downloads.length));
            const entry = area.downloads[before];
            verify(entry.ok, entry.stateText);
            verify(entry.path.endsWith("sam_quick_test_list.mhtml"), entry.path);
            // Counted while it wrote (item 9d), and nothing opened by itself.
            compare(samViewModel.startedTransfers, startedBefore + 1);
            compare(samViewModel.activeTransfers, 0);
            compare(samCommands.paths.indexOf(entry.path), -1);

            const button = findChild(home, "samDownloadsButton");
            compare(button.text, "Downloads (" + area.downloads.length + ")");
            button.click();
            const popup = findChild(area, "samDownloadsPopup");
            verify(popup !== null, "downloads popup");
            tryCompare(popup, "opened", true);
            const open = findChild(popup.contentItem, "samDownloadOpenButton_" + before);
            verify(open !== null && open.enabled, "Abrir of the saved page");
            open.click();
            compare(samCommands.paths[samCommands.paths.length - 1], entry.path);
            findChild(popup.contentItem, "samDownloadFolderButton_" + before).click();
            compare(samCommands.paths[samCommands.paths.length - 1], entry.folder);

            // A program or script offers only its folder.
            home.view.save(folder + "/sam_quick_test_runnable.mhtml");
            tryVerify(() => area.downloads.length === before + 2 && area.downloads[before + 1].done, 20000, String(area.downloads.length));
            verify(area.downloads[before + 1].ok, area.downloads[before + 1].stateText);
            const blocked = findChild(popup.contentItem, "samDownloadOpenButton_" + (before + 1));
            verify(blocked !== null, "Abrir of the runnable file");
            verify(!blocked.enabled, "Abrir of a runnable file is disabled");
            verify(findChild(popup.contentItem, "samDownloadFolderButton_" + (before + 1)).enabled);
            popup.close();
        }
    }
}
