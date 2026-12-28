// Offscreen tests of the SAM tabs (P126) on local pages: a new-window link and window.open become
// tabs, window.close and the close mark close them, an outside link is refused and handed to the
// browser, "Consulta" shows the search, a saved page reaches the saved files list and the
// downloads list, the zoom keys and the failure notices; owner 2026-12-07 (P153): the dark pages
// follow the theme and one switch, and a globe opens a new tab; owner 2026-12-08 (items 17 and 19):
// the switch and the zoom are the saved options of Preferencias. P140 (c): a form posted into a new
// window keeps its POST data, the page's own window.print saves a PDF, and a second window with the
// SAM profile in use says so. The title of the "Consulta" tab has the color and the font of the
// theme. Each test runs alone too: init() opens the home tab when none is open, and the runner
// removes the saved pages at the end.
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
            // P132 (c): the runner's local 401 server stands for a SAM page that asks a password;
            // P140 (c): its POST page stands for a SAM page a form posts to.
            return text === "about:blank" || (text.startsWith("file:") && !text.endsWith("outside.html")) || (authPageUrl.length > 0 && text.startsWith(authPageUrl)) || (postPageUrl.length > 0 && text.startsWith(postPageUrl));
        }
        function ssaUrl(number) {
            return "";
        }
        // Into the temp folder, never the profile's downloads folder (the user's Downloads), and
        // the runner removes it at the end.
        function pdfFilePath(folder, title) {
            return decodeURIComponent(String(StandardPaths.writableLocation(StandardPaths.TempLocation)).replace(/^file:\/\/(\/(?=[A-Za-z]:))?/, "")) + "/sam_quick_test.pdf";
        }
        signal savedFileRecorded(string filePath, string error)
        // Owner 2026-12-04: like the real one, the line is answered later, from the event loop,
        // after the caller set its notice.
        function recordSavedFile(kind, sourceUrl, filePath) {
            const failed = samViewModel.failRecord;
            Qt.callLater(() => {
                samViewModel.lastError = failed ? "Lista de arquivos do SAM nao gravada (detalhes no log)" : "";
                if (!failed)
                    samViewModel.saved = samViewModel.saved.concat([kind + " " + filePath]);
                samViewModel.savedFileRecorded(filePath, samViewModel.lastError);
            });
        }
        function recordDownload(sourceUrl, directory, fileName) {
            const path = directory + "/" + fileName;
            samViewModel.recordSavedFile("download", sourceUrl, path);
            return path;
        }
        // The real rule (SamPageViewModel over the real SamSite, from the runner), never a copy.
        function canOpenFile(path) {
            return realSamPage.canOpenFile(path);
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

    // Stand-in of SamReportsViewModel (activity B): one report that opens the home page.
    QtObject {
        id: reportsStandIn
        property var families: [
            {
                "name": "Familia teste",
                "reports": [
                    {
                        "key": "r1",
                        "family": "Familia teste",
                        "title": "Relatorio teste",
                        "main": true,
                        "ready": true,
                        "importable": false,
                        "note": "",
                        "lastDownload": ""
                    }
                ]
            }
        ]
        property var noted: []
        signal openReportRequested(string url)
        function openReport(key) {
            reportsStandIn.openReportRequested(String(samViewModel.homeUrl));
        }
        function noteDownload(path) {
            reportsStandIn.noted = reportsStandIn.noted.concat([path]);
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
        // The real UiSettingsViewModel, from the runner: the saved page mode and zoom.
        ui: realUiSettings
        profileName: "sam_quick_test"
    }

    // P140 (c): a second window of this program, on the SAM profile the area above holds.
    Component {
        id: secondWindowArea

        SamArea {
            viewModel: samViewModel
            commands: samCommands
            ui: realUiSettings
            profileName: area.profileName
        }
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

        // Audit 2026-11-30, item 20 (reviewer), fixed under the owner's go-ahead
        // of 2026-11-30: every test starts from the home tab, so each runs alone.
        // External audit 2026-11-30 (lot 3 ordered by the owner); design choice from the audit,
        // not asked to the owner: and from a clean state: one tab, no downloads, zoom 100%,
        // no notice and the stand-ins as new, so no test depends on the one before it.
        function init() {
            while (area.count > 1)
                area.closeTab(area.count - 1);
            if (area.count === 0)
                area.openTab(samViewModel.homeUrl, null);
            area.currentIndex = 0;
            // Audit 2026-12-01 (M2) + 2026-12-02 (A4): the home tab starts clean as well, on the
            // home page with no refusal, error, notice or stale transfer flags left behind.
            const home = area.pageAt(0);
            if (home !== null) {
                home.pageNotice = "";
                home.printing = false;
                home.handOffPending = false;
                const onHome = home.view !== null && !home.view.loading && String(home.view.url) === String(samViewModel.homeUrl);
                home.lastSamUrl = onHome ? samViewModel.homeUrl : "";
                if (!onHome || home.blockedUrl.length > 0 || home.errorText.length > 0)
                    home.load(samViewModel.homeUrl);
            }
            area.downloads = [];
            area.notice = "";
            area.setZoom(1);
            realUiSettings.samPageMode = "theme";
            samViewModel.saved = [];
            samViewModel.lastError = "";
            samViewModel.failRecord = false;
            samViewModel.activeTransfers = 0;
            samViewModel.startedTransfers = 0;
            samCommands.opened = [];
            samCommands.paths = [];
            samCommands.lastSucceeded = true;
            samCommands.lastStatus = "succeeded";
        }

        function test_1_new_window_link_becomes_a_tab_and_the_close_mark_closes_it() {
            // The home tab comes from init().
            const home = loadedPage(0, "Inicio teste");
            compare(area.currentIndex, 0);
            // P132 (l), owner 2026-12-01: these 5 waits went from the 5 s default to 20 s, as the
            // other waits of this file (one failure on a cold start, not reproduced in 40 runs).
            tryCompare(bar, "currentIndex", 1, 20000);

            home.view.runJavaScript("document.getElementById('blank').click()");
            tryCompare(area, "count", 2, 20000);
            compare(area.currentIndex, 1);
            loadedPage(1, "Relatorio teste");
            tryCompare(bar, "currentIndex", 2, 20000);

            // The real close mark inside the tab, not the area function.
            const closeMark = findChild(bar, "closeSamTabButton_1");
            verify(closeMark !== null, "close mark of tab 1");
            // P200: the drawing of the search tabs, in the theme colors; it was a letter in the
            // text color of Windows.
            compare(closeMark.symbol, "close");
            closeMark.click();
            compare(area.count, 1);
            compare(area.currentIndex, 0);
            tryCompare(bar, "currentIndex", 1, 20000);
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

        // P132 (c), owner 2026-12-01: a site password request (HTTP 401) opens no dialog; the bar
        // names it and "Abrir no navegador" hands that address to the browser.
        function test_8b_a_site_password_request_is_refused_and_named_in_the_bar() {
            verify(authPageUrl.length > 0, "the runner has no local 401 server");
            const home = loadedPage(0, "Inicio teste");
            home.load(authPageUrl);
            // The home page comes back even when a check fails, so the next tests start there.
            try {
                tryVerify(() => home.errorText.startsWith("Pedido de senha do site recusado: " + authPageUrl), 20000, "bar: " + home.errorText);
                verify(home.errorText.endsWith(" - use Abrir no navegador"), "bar: " + home.errorText);
                verify(home.failed, "status: " + home.statusText);
                compare(home.statusText, home.errorText);
                home.openInBrowser();
                compare(samCommands.opened.length, 1);
                verify(samCommands.opened[0].startsWith(authPageUrl), "browser got: " + samCommands.opened[0]);
            } finally {
                home.load(samViewModel.homeUrl);
                loadedPage(0, "Inicio teste");
            }
            compare(home.errorText, "");
        }

        function test_9a_zoom_keys_and_buttons_change_and_reset_the_zoom_of_the_tab_in_front() {
            const home = loadedPage(0, "Inicio teste");
            area.currentIndex = 0;
            compare(area.zoomFactor, 1.0);
            // Owner 2026-12-09: steps of 5% (were 10%) and a reset to the default of 90% (was 100%).
            keySequence("Ctrl+=");
            compare(area.zoomFactor, 1.05);
            tryVerify(() => Math.abs(home.view.zoomFactor - 1.05) < 0.001, 5000, String(home.view.zoomFactor));
            keySequence("Ctrl+-");
            keySequence("Ctrl+-");
            compare(area.zoomFactor, 0.95);
            keySequence("Ctrl+0");
            compare(area.zoomFactor, 0.9);
            // With "Consulta" in front the keys do nothing.
            area.currentIndex = -1;
            keySequence("Ctrl+=");
            compare(area.zoomFactor, 0.9);
            area.currentIndex = 0;
            findChild(home, "samPageZoomInButton").click();
            const reset = findChild(home, "samPageZoomResetButton");
            compare(reset.text, "95%");
            // 2026-12-03 (owner, AreasLab section 7): the percent is a label now; a click still resets.
            mouseClick(reset);
            compare(area.zoomFactor, 0.9);
            tryVerify(() => Math.abs(home.view.zoomFactor - 0.9) < 0.001, 5000, String(home.view.zoomFactor));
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
            // 2026-12-03 (owner, AreasLab section 7): the count sits beside the icon button.
            compare(findChild(home, "samDownloadsCount").text, String(area.downloads.length));
            button.click();
            const popup = findChild(area, "samDownloadsPopup");
            verify(popup !== null, "downloads popup");
            tryCompare(popup, "opened", true, 20000);
            const open = findChild(popup.contentItem, "samDownloadOpenButton_" + before);
            verify(open !== null && open.enabled, "Abrir of the saved page");
            open.click();
            compare(samCommands.paths[samCommands.paths.length - 1], entry.path);
            findChild(popup.contentItem, "samDownloadFolderButton_" + before).click();
            compare(samCommands.paths[samCommands.paths.length - 1], entry.folder);

            // A program or script offers only its folder (a page saved under a program's name:
            // the real rule refuses ".exe", while ".mhtml" is a type it opens).
            home.view.save(folder + "/sam_quick_test_runnable.exe");
            tryVerify(() => area.downloads.length === before + 2 && area.downloads[before + 1].done, 20000, String(area.downloads.length));
            verify(area.downloads[before + 1].ok, area.downloads[before + 1].stateText);
            const blocked = findChild(popup.contentItem, "samDownloadOpenButton_" + (before + 1));
            verify(blocked !== null, "Abrir of the runnable file");
            verify(!blocked.enabled, "Abrir of a runnable file is disabled");
            verify(findChild(popup.contentItem, "samDownloadFolderButton_" + (before + 1)).enabled);
            popup.close();
        }

        // External audit 2026-11-30 (lot 3 ordered by the owner); design choice from the audit,
        // not asked to the owner: a long file name is cut in the middle and the buttons stay
        // inside the popup.
        function test_9c_a_long_file_name_is_cut_and_the_buttons_stay_in_the_popup() {
            const home = loadedPage(0, "Inicio teste");
            const name = "sam_quick_test_" + "relatorio_muito_longo_".repeat(6) + "fim.mhtml";
            home.view.save(folder + "/" + name);
            tryVerify(() => area.downloads.length === 1 && area.downloads[0].done, 20000, String(area.downloads.length));
            findChild(home, "samDownloadsButton").click();
            const popup = findChild(area, "samDownloadsPopup");
            tryCompare(popup, "opened", true, 20000);
            const label = findChild(popup.contentItem, "samDownloadName_0");
            const folderButton = findChild(popup.contentItem, "samDownloadFolderButton_0");
            verify(label !== null && folderButton !== null, "name and folder button of the row");
            // The layout settles in its polish, after the popup opens.
            const right = () => folderButton.mapToItem(popup.contentItem, folderButton.width, 0).x;
            tryVerify(() => label.truncated && right() <= popup.contentItem.width + 0.5, 5000, "name " + label.width + " of " + label.implicitWidth + ", folder button ends at " + right() + ", popup content is " + popup.contentItem.width);
            popup.close();
        }

        // External audit 2026-11-30 (lot 3 ordered by the owner); design choice from the audit,
        // not asked to the owner (the number 100 too): the list keeps the last 100 and never
        // drops a running one, whose end must still find it.
        function test_9e_the_downloads_list_keeps_the_last_100_and_never_a_running_one() {
            area.listSaved({
                "id": 1,
                "download": {
                    "totalBytes": 0,
                    "receivedBytes": 0
                },
                "name": "baixando.pdf",
                "folder": folder,
                "path": "",
                "done": false,
                "ok": false,
                "stateText": ""
            });
            for (let i = 0; i < 120; ++i)
                area.listSaved({
                    "id": -1,
                    "download": null,
                    "name": "pdf" + i + ".pdf",
                    "folder": folder,
                    "path": folder + "/pdf" + i + ".pdf",
                    "done": true,
                    "ok": true,
                    "stateText": "PDF salvo"
                });
            compare(area.downloads.length, 100);
            compare(area.downloads[0].name, "baixando.pdf");
            compare(area.downloads[1].name, "pdf21.pdf");
            compare(area.downloads[99].name, "pdf119.pdf");
        }

        // External audit 2026-11-30 (lot 3 ordered by the owner); design choice from the audit,
        // not asked to the owner: a second PDF request while one is being written says so
        // instead of doing nothing in silence.
        function test_9d_a_second_pdf_request_while_one_is_written_shows_a_notice() {
            const home = loadedPage(0, "Inicio teste");
            home.view.printRequested();
            home.view.printRequested();
            verify(home.pageNotice.startsWith("Já há um PDF sendo gerado"), home.pageNotice);
            tryVerify(() => !home.printing, 20000, "PDF still being written");
            verify(home.pageNotice.startsWith("PDF salvo em "), home.pageNotice + " / " + home.errorText);
            compare(samViewModel.activeTransfers, 0);
        }

        // Owner 2026-12-03 (activity B): the reports button shows only with the reports list; a
        // report opens its page in a new SAM tab and a finished download is noted for the list.
        function test_9g_the_reports_button_opens_a_report_and_notes_the_downloads() {
            const home = loadedPage(0, "Inicio teste");
            verify(!findChild(home, "samReportsButton").visible, "no reports button without the list");
            area.reportsViewModel = reportsStandIn;
            const button = findChild(home, "samReportsButton");
            verify(button.visible, "reports button with the list");
            const tabsBefore = area.count;
            button.click();
            const popup = findChild(area, "samReportsPopup");
            tryCompare(popup, "opened", true, 20000);
            const open = findChild(popup.contentItem, "samReportOpenButton_r1");
            verify(open !== null, "open button of the report");
            open.click();
            tryCompare(popup, "visible", false, 5000);
            tryCompare(area, "count", tabsBefore + 1, 5000);
            loadedPage(tabsBefore, "Inicio teste");
            area.closeTab(tabsBefore);
            home.view.save(folder + "/sam_quick_test_relatorio.mhtml");
            tryVerify(() => reportsStandIn.noted.length === 1, 20000, String(reportsStandIn.noted));
            verify(reportsStandIn.noted[0].endsWith("sam_quick_test_relatorio.mhtml"), reportsStandIn.noted[0]);
            area.reportsViewModel = null;
        }

        // Audit 2026-12-02 (A4): loading a URL (even the current one) clears any stale page notice.
        function test_9f_loading_same_url_clears_page_notice() {
            const home = loadedPage(0, "Inicio teste");
            home.pageNotice = "Aviso anterior";
            compare(home.notice, "Aviso anterior");
            home.load(samViewModel.homeUrl);
            compare(home.pageNotice, "");
            compare(home.notice, "");
        }

        // Owner 2026-12-07 (P153): every tab is dark under a dark theme and light under a light
        // one. That the switch of any tab turns all of them over is a design choice 2026-12-07,
        // not asked to the owner. Owner 2026-12-08 (items 17 and 19): the page mode is saved and
        // a change on screen saves. Design recommendation (report X6, no owner answer on it):
        // the switch writes the saved page mode ("light" or "dark"), which holds under any theme;
        // before, it was an inversion that a theme change still flipped.
        function test_9h_the_tabs_follow_the_theme_and_one_switch_turns_them_all_over() {
            const theme = Theme.themeName;
            area.openTab(samViewModel.homeUrl, null);
            const home = loadedPage(0, "Inicio teste");
            const second = loadedPage(1, "Inicio teste");
            Theme.themeName = "ssa-dark";
            verify(Theme.dark, "ssa-dark is a dark theme");
            verify(home.dark && second.dark, "dark theme, dark pages");
            verify(home.view.settings.forceDarkMode && second.view.settings.forceDarkMode, "native dark mode");

            findChild(second, "samPageDarkButton").click();
            verify(!home.dark && !second.dark, "the switch turns every tab");
            verify(!home.view.settings.forceDarkMode, "native dark mode off");
            compare(realUiSettings.samPageMode, "light");

            Theme.themeName = "classico";
            verify(!Theme.dark, "classico is a light theme");
            verify(!home.dark && !second.dark, "always light: light pages under a light theme too");
            findChild(home, "samPageDarkButton").click();
            compare(realUiSettings.samPageMode, "dark");
            verify(home.dark && second.dark, "always dark: dark pages under a light theme");
            realUiSettings.samPageMode = "theme";
            verify(!home.dark && !second.dark, "light theme, light pages");
            Theme.themeName = theme;
        }

        // Owner 2026-12-08 (items 17 and 19): the zoom of the SAM bar is the saved option, a value
        // set in Preferencias zooms the tabs. Design recommendation (report X6, no owner answer on
        // it): the option stays in the range of the web view.
        // Owner 2026-12-09 (P157 item 5): a loaded page knows how long it took (also in the log).
        function test_9k_a_loaded_page_records_its_load_time() {
            const home = loadedPage(0, "Inicio teste");
            tryVerify(() => home.lastLoadMs >= 0, 5000, String(home.lastLoadMs));
            verify(home.lastLoadMs < 20000, String(home.lastLoadMs));
        }

        function test_9j_the_zoom_of_the_bar_is_the_saved_option() {
            const home = loadedPage(0, "Inicio teste");
            area.currentIndex = 0;
            findChild(home, "samPageZoomInButton").click();
            // Owner 2026-12-09: one step is 5% (was 10%).
            compare(realUiSettings.samZoomPercent, 105);
            realUiSettings.samZoomPercent = 150;
            compare(area.zoomFactor, 1.5);
            tryVerify(() => Math.abs(home.view.zoomFactor - 1.5) < 0.001, 5000, String(home.view.zoomFactor));
            area.setZoom(9);
            compare(area.zoomFactor, 5);
            area.setZoom(0.01);
            compare(area.zoomFactor, 0.25);
        }

        // Owner 2026-12-07 (P153): a globe after the last SAM tab opens the SAM home in a new tab
        // in front; a "+" there would read as the new search tab.
        function test_9i_the_globe_after_the_last_tab_opens_the_home_in_a_new_tab() {
            loadedPage(0, "Inicio teste");
            const globe = findChild(bar, "newSamTabButton");
            verify(globe !== null, "globe button");
            compare(globe.symbol, "globe");
            const lastTabEnd = name => {
                const tab = findChild(bar, name);
                return tab === null ? -1 : tab.mapToItem(bar, 0, 0).x + tab.width;
            };
            tryVerify(() => globe.mapToItem(bar, 0, 0).x >= lastTabEnd("samTabButton_0"), 20000, "globe after tab 0");
            const tab = findChild(bar, "samTabButton_0");
            const globeMiddle = globe.mapToItem(bar, 0, globe.height / 2).y;
            const tabMiddle = tab.mapToItem(bar, 0, tab.height / 2).y;
            verify(Math.abs(globeMiddle - tabMiddle) <= 1, "globe in the middle of the tab row: " + globeMiddle + " vs " + tabMiddle);

            mouseClick(globe);
            compare(area.count, 2);
            compare(area.currentIndex, 1);
            loadedPage(1, "Inicio teste");
            tryVerify(() => globe.mapToItem(bar, 0, 0).x >= lastTabEnd("samTabButton_1"), 20000, "globe after tab 1");
            tryCompare(bar, "currentIndex", 2, 20000);
        }

        // P140 (c), P132 (i): a form that posts into a new window opens a new SAM tab that keeps
        // its POST data (the tab takes the request); a new load of the address would be a GET.
        // The name must not end in "_data": Qt Quick Test takes such a function as a data table
        // and never runs it.
        function test_9l_a_form_posted_to_a_new_window_opens_a_tab_that_keeps_the_posted_fields() {
            verify(postPageUrl.length > 0, "the runner has no local server for the POST test");
            // The form sits on the runner's own page: a file: page may not reach the network
            // (Qt WebEngine's localContentCanAccessRemoteUrls is off; measured: ERR_NETWORK_ACCESS_DENIED).
            loadedPage(0, "Inicio teste").load(postPageUrl);
            const home = loadedPage(0, "GET");
            home.view.runJavaScript("(function () { const form = document.createElement('form'); form.method = 'post'; form.target = '_blank'; form.action = '" + postPageUrl + "'; const field = document.createElement('input'); field.type = 'hidden'; field.name = 'ssa'; field.value = '202600001'; form.appendChild(field); document.body.appendChild(form); form.submit(); })()");
            tryCompare(area, "count", 2, 20000);
            // The runner's page is titled with the method and body it got.
            const posted = loadedPage(1, "POST ssa=202600001");
            verify(String(posted.view.url).startsWith(postPageUrl), String(posted.view.url));
            verify(!posted.failed, posted.statusText);
        }

        // P132 (i) (j): the page's own window.print() saves the PDF, lists it and ends its count of
        // writes. A print button of the page calls it, and so does a Ctrl+P the page binds: the
        // program binds no Ctrl+P, and Qt WebEngine asks to print only on window.print() (its PDF
        // viewer, the other source, is off in the SAM tabs).
        function test_9m_window_print_of_the_page_saves_a_pdf_and_lists_it() {
            const home = loadedPage(0, "Inicio teste");
            home.view.runJavaScript("window.print()");
            tryVerify(() => home.pageNotice.startsWith("PDF salvo em "), 20000, "notice: " + home.pageNotice + " / " + home.errorText);
            verify(!home.printing, "PDF still being written");
            compare(samViewModel.startedTransfers, 1);
            compare(samViewModel.activeTransfers, 0);
            compare(area.downloads.length, 1);
            const entry = area.downloads[0];
            compare(entry.stateText, "PDF salvo");
            verify(entry.path.endsWith("sam_quick_test.pdf"), entry.path);
            compare(home.pageNotice, "PDF salvo em " + entry.path);
            tryVerify(() => samViewModel.saved.indexOf("pdf " + entry.path) >= 0, 20000, String(samViewModel.saved));
        }

        // P140 (c), P132 (i): a second window of this program cannot use the SAM profile the first
        // one holds: its tab loads no page and says so in the bar, also after a new tab tried the
        // profile again, and the first window keeps its profile and page.
        function test_9n_a_second_window_with_the_profile_in_use_says_so_in_its_tab() {
            const home = loadedPage(0, "Inicio teste");
            const second = createTemporaryObject(secondWindowArea, host);
            verify(second !== null, "second SAM area");
            compare(second.profile, null);
            second.openTab(samViewModel.homeUrl, null);
            compare(second.count, 1);
            compare(second.profile, null);
            const page = second.pageAt(0);
            verify(page !== null, "tab of the second area");
            compare(page.view, null);
            verify(page.failed, page.statusText);
            compare(page.statusText, "O SAM já está aberto em outra janela deste programa: feche-a e abra a aba de novo");
            verify(area.profile !== null, "the first area keeps its profile");
            verify(!home.failed, home.statusText);
        }

        // 2026-12-24: a new-window tab left empty for over 20 s on a busy computer. Chromium hears
        // that the page became visible only when its view is hidden while Qt takes the page over;
        // the first loadingChanged of the new view comes from that take-over.
        // External review 2026-12-28: the tab opened without the profile stayed blank after the
        // profile came.
        function test_9n2_a_tab_opened_without_the_profile_loads_its_page_when_it_comes() {
            const second = createTemporaryObject(secondWindowArea, host);
            verify(second !== null);
            second.profile = null;
            second.openTab(samViewModel.homeUrl, null);
            const page = second.pageAt(0);
            compare(page.view, null);
            second.profile = area.profile;
            tryVerify(() => page.view !== null && String(page.view.url) === String(samViewModel.homeUrl), 20000);
        }

        // External review 2026-12-28: the tab that took the place of the closed one came to the
        // front; the rule of the owner is the left neighbour (P74).
        function test_9n3_closing_the_tab_in_front_shows_its_left_neighbour() {
            area.openTab(samViewModel.homeUrl, null);
            area.openTab(samViewModel.homeUrl, null);
            compare(area.count, 3);
            area.currentIndex = 1;
            area.closeTab(1);
            compare(area.currentIndex, 0);
            area.currentIndex = 1;
            area.closeTab(0);
            compare(area.currentIndex, 0);
            area.openTab(samViewModel.homeUrl, null);
            area.currentIndex = 0;
            area.closeTab(0);
            compare(area.currentIndex, -1);
            compare(area.count, 1);
        }

        function test_9o_a_new_window_tab_is_taken_over_hidden_and_then_shown() {
            const home = loadedPage(0, "Inicio teste");
            const visibleAtLoad = [];
            const watchNewTab = () => {
                if (area.count !== 2)
                    return;
                const view = area.pageAt(1).view;
                view.loadingChanged.connect(() => visibleAtLoad.push(view.visible));
            };
            area.countChanged.connect(watchNewTab);
            try {
                home.view.runJavaScript("document.getElementById('blank').click()");
                const page = loadedPage(1, "Relatorio teste");
                verify(visibleAtLoad.length > 1, "take-over and load: " + visibleAtLoad);
                compare(visibleAtLoad[0], false);
                compare(visibleAtLoad[visibleAtLoad.length - 1], true);
                verify(page.view.visible, "the page of the new tab shows");
            } finally {
                area.countChanged.disconnect(watchNewTab);
            }
        }

        // Finding 2026-12-24, not asked by the owner (seen while checking item 31 of the
        // code review; measured on an offscreen capture of the main window under a dark theme:
        // title #010101 on a tab #3d4857). The "Consulta" tab left its title to the style, which
        // draws it in the button text color of the system and in the font of the application.
        // Every other tab of the program draws its title in the text color and the body font of
        // the theme (UI rule 42), as the SAM tab beside it does.
        function test_9p_the_consulta_tab_title_has_the_color_and_the_font_of_the_theme() {
            const theme = Theme.themeName;
            loadedPage(0, "Inicio teste");
            const consulta = findChild(bar, "samSearchTabButton");
            verify(consulta !== null, "the Consulta tab");
            const title = consulta.contentItem;
            compare(title.text, "Consulta");
            try {
                for (const name of ["ssa-dark", "classico"]) {
                    Theme.themeName = name;
                    verify(Qt.colorEqual(title.color, Theme.text), name + ": the title is " + title.color + ", the text of the theme is " + Theme.text);
                }
            } finally {
                Theme.themeName = theme;
            }
            compare(title.font.family, Theme.fontFamily);
            compare(title.font.pixelSize, Theme.fontSizeBody);
        }

        // External review 2026-12-24: test_9p reads the size under the normal font only, where
        // the body size of the theme is also the size of the application font (12 px), so a
        // fixed 12 passed it.
        function test_9q_the_consulta_tab_title_follows_the_font_size_option() {
            const size = Theme.fontSize;
            loadedPage(0, "Inicio teste");
            const title = findChild(bar, "samSearchTabButton").contentItem;
            try {
                Theme.fontSize = "normal";
                const normal = title.font.pixelSize;
                Theme.fontSize = "largest";
                verify(Theme.fontSizeBody > normal, "the largest body font, " + Theme.fontSizeBody + " px, is bigger than " + normal + " px");
                compare(title.font.pixelSize, Theme.fontSizeBody);
            } finally {
                Theme.fontSize = size;
            }
        }
    }
}
