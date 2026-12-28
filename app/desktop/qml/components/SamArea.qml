// SAM tabs of the main window (P126): one web profile kept on disk for the SAM login, the open
// tabs, one zoom for all of them, and the downloads, which go to the downloads folder, into the
// saved files history and into this session's downloads list. A link that opens a new window
// becomes a new tab. Contract: docs/contracts/gui-behavior.md.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtWebEngine
import SsaConsultaRapida

Item {
    id: root
    objectName: "samArea"

    required property var viewModel
    required property var commands
    // UiSettingsViewModel: the saved page mode and zoom of the SAM browser (owner 2026-12-08,
    // items 17 and 19).
    required property var ui
    // SamReportsViewModel (activity B); without it the SAM bar has no reports button.
    property var reportsViewModel: null
    // -1 shows the search; 0 or more shows that SAM tab.
    property int currentIndex: -1
    property string notice: ""
    // The folder name of the SAM profile on disk; tests use their own.
    property string profileName: "sam"
    readonly property int count: tabList.count
    readonly property alias tabModel: tabList
    // Null while another window of this program holds the SAM profile folder; tried again on the
    // next tab, so closing that window is enough.
    property var profile: null
    // Zoom of every SAM tab, 25% to 500% (the WebEngineView range), saved as a whole percent.
    readonly property real zoomFactor: root.ui.samZoomPercent / 100
    // Owner 2026-12-07 (P153): the pages are dark under a dark theme and light under a light one
    // (the theme's own isDark). Owner 2026-12-08 (items 17 and 19): that is the saved page mode
    // "theme"; "light" and "dark" keep the pages so under any theme. Design recommendation, no
    // owner answer on it: the bar switch saves the opposite of what shows ("light" or "dark"),
    // and "theme" comes back in Preferencias.
    readonly property bool pageDark: root.ui.samPageMode === "theme" ? Theme.dark : root.ui.samPageMode === "dark"
    // This session's downloads and saved PDFs, oldest first, as {id, download, name, folder,
    // path, done, ok, stateText, openable}. The list only offers to open them; nothing opens by
    // itself.
    property var downloads: []
    property bool openPending: false

    Component.onCompleted: root.profile = profilePrototype.instance()

    // A report of the reports popup opens its page in a new SAM tab, as SAM > Abrir SAM does.
    Connections {
        target: root.reportsViewModel

        function onOpenReportRequested(url) {
            reportsPopup.close();
            root.openTab(url, null);
        }
    }

    function pageAt(index) {
        return pages.itemAt(index) as SamPage;
    }

    function openTab(url, request) {
        if (root.profile === null)
            root.profile = profilePrototype.instance();
        tabList.append({
            "title": "Página do SAM"
        });
        const index = tabList.count - 1;
        const page = root.pageAt(index);
        if (page === null)
            return;
        if (request !== null && page.view !== null)
            page.adopt(request);
        else
            page.load(url);
        if (request === null || request.destination !== WebEngineNewWindowRequest.InNewBackgroundTab)
            root.currentIndex = index;
    }

    function closeTab(index) {
        if (index < 0 || index >= tabList.count)
            return;
        tabList.remove(index);
        // Rule of every tab bar here (owner 2026-11-25, P74, and 2026-12-03, A12-A14): the tab in
        // front gives way to its left neighbour, "Consulta" for the first SAM tab; closing another
        // tab keeps the one in front, whose index shifts when it sat to the right.
        if (root.currentIndex >= index)
            root.currentIndex -= 1;
    }

    // A whole percent, so steps of 5% up and down come back to the start (owner 2026-12-09: steps of 5%); the view model keeps it
    // inside the range and saves it.
    function setZoom(factor) {
        root.ui.samZoomPercent = Math.round(factor * 100);
    }

    // A saved file or its folder, through the OpenPath command; a refusal shows in the bar.
    function openSaved(path) {
        root.openPending = true;
        root.commands.openPath(path);
    }

    // External audit 2026-11-30 (lot 3 ordered by the owner); design choice from the audit, not
    // asked to the owner (the number 100 too): the list keeps the last 100. Only finished entries
    // leave it: a running one must be found again when it ends, or its transfer would never stop
    // counting.
    // Whether a finished file opens here is checked once, when it is listed or ends, not by every
    // row each time the list is built (audit 2026-12-01 night, N5).
    function withOpenable(entry) {
        entry.openable = entry.done === true && entry.ok === true && root.viewModel.canOpenFile(entry.path);
        return entry;
    }

    function listSaved(entry) {
        const list = root.downloads.concat([root.withOpenable(entry)]);
        while (list.length > 100) {
            const finished = list.findIndex(saved => saved.done);
            if (finished < 0)
                break;
            list.splice(finished, 1);
        }
        root.downloads = list;
    }

    function replaceSaved(index, entry) {
        const list = root.downloads.slice();
        list[index] = root.withOpenable(entry);
        root.downloads = list;
    }

    WebEngineProfilePrototype {
        id: profilePrototype
        storageName: root.profileName
        // Owner 2026-12-09 ("abrir sam no programa e fechar ele e voltar segundos depois reseta o
        // login, nao tem cookie nao?"; then "d) sim"): the session cookies of the SAM are kept
        // on disk too, so the login survives closing the SAM area and the program.
        persistentCookiesPolicy: WebEngineProfile.ForcePersistentCookies
    }

    ListModel {
        id: tabList
    }

    // The zoom keys act only while a SAM tab is in front, not on "Consulta".
    Shortcut {
        sequences: ["Ctrl++", "Ctrl+="]
        enabled: root.visible && root.currentIndex >= 0
        onActivated: root.setZoom(root.zoomFactor + 0.05)
    }
    Shortcut {
        sequence: "Ctrl+-"
        enabled: root.visible && root.currentIndex >= 0
        onActivated: root.setZoom(root.zoomFactor - 0.05)
    }
    Shortcut {
        sequence: "Ctrl+0"
        enabled: root.visible && root.currentIndex >= 0
        onActivated: root.setZoom(root.ui.samDefaultZoomPercent / 100)
    }

    // The file is on disk even when its line in the saved files list is not: the failure joins
    // the notice while it still shows that file.
    Connections {
        target: root.viewModel
        function onSavedFileRecorded(filePath, error) {
            if (error.length > 0 && root.notice === "Baixado: " + filePath)
                root.notice += "; " + error;
        }
    }

    // Downloads: only from the SAM (or a page saved here), to the profile's downloads folder.
    // Each accepted one counts as a write in progress until it ends, however it ends.
    Connections {
        target: root.profile
        function onDownloadRequested(download) {
            if (!download.isSavePageDownload && !root.viewModel.isSamPage(download.url)) {
                download.cancel();
                root.notice = "Download fora do SAM recusado: " + download.url + " - use Abrir no navegador";
                return;
            }
            download.accept();
            root.viewModel.transferStarted();
            root.listSaved({
                "id": download.id,
                "download": download,
                "name": download.downloadFileName,
                "folder": download.downloadDirectory,
                "path": "",
                "done": false,
                "ok": false,
                "stateText": ""
            });
            root.notice = "Baixando " + download.downloadFileName;
        }
        function onDownloadFinished(download) {
            const index = root.downloads.findIndex(entry => entry.id === download.id && !entry.done);
            // A refused download was never listed nor counted.
            if (index < 0)
                return;
            root.viewModel.transferFinished();
            const entry = root.downloads[index];
            const completed = download.state === WebEngineDownloadRequest.DownloadCompleted;
            let path = "";
            if (completed) {
                path = root.viewModel.recordDownload(download.url, download.downloadDirectory, download.downloadFileName);
                if (root.reportsViewModel !== null)
                    root.reportsViewModel.noteDownload(path);
                // The line of the saved files list is written on a worker: a failure joins this
                // notice when it arrives (onSavedFileRecorded).
                root.notice = "Baixado: " + path;
            } else if (download.state !== WebEngineDownloadRequest.DownloadCancelled) {
                root.notice = "Download não concluído: " + download.downloadFileName + " (" + download.interruptReasonString + ")";
            }
            root.replaceSaved(index, {
                "id": entry.id,
                "download": null,
                "name": entry.name,
                "folder": entry.folder,
                "path": path,
                "done": true,
                "ok": completed,
                "stateText": completed ? "Concluído" : download.state === WebEngineDownloadRequest.DownloadCancelled ? "Cancelado" : "Não concluído: " + download.interruptReasonString
            });
        }
    }

    Connections {
        target: root.commands
        function onLastResultChanged() {
            if (!root.openPending)
                return;
            root.openPending = false;
            if (!root.commands.lastSucceeded)
                root.notice = root.commands.lastStatus === "rejected" ? "Não abriu: tipo de arquivo que o programa não abre, ou pasta fora das permitidas" : "Não abriu: o sistema não abriu o arquivo";
        }
    }

    StackLayout {
        anchors.fill: parent
        currentIndex: Math.max(root.currentIndex, 0)

        Repeater {
            id: pages
            model: tabList

            delegate: SamPage {
                id: tab
                required property int index
                viewModel: root.viewModel
                commands: root.commands
                profile: root.profile
                areaNotice: root.notice
                zoomFactor: root.zoomFactor
                defaultZoomFactor: root.ui.samDefaultZoomPercent / 100
                dark: root.pageDark
                downloadCount: root.downloads.length
                reportsEnabled: root.reportsViewModel !== null
                // A closing tab changes its title too; only a live row is renamed.
                onTitleChanged: {
                    if (tab.index >= 0 && tab.index < tabList.count)
                        tabList.setProperty(tab.index, "title", tab.title);
                }
                onNavigationStarted: root.notice = ""
                onNewTabRequested: function (request) {
                    root.openTab("", request);
                }
                onCloseRequested: root.closeTab(tab.index)
                onZoomRequested: function (factor) {
                    root.setZoom(factor);
                }
                onDarkToggleRequested: root.ui.samPageMode = root.pageDark ? "light" : "dark"
                onDownloadsRequested: function (trigger) {
                    downloadsPopup.openFor(trigger);
                }
                onReportsRequested: function (trigger) {
                    reportsPopup.openFor(trigger);
                }
                onPdfSaved: function (filePath) {
                    root.listSaved({
                        "id": -1,
                        "download": null,
                        "name": filePath.split(/[\\/]/).pop(),
                        "folder": root.profile.downloadPath,
                        "path": filePath,
                        "done": true,
                        "ok": true,
                        "stateText": "PDF salvo"
                    });
                }
            }
        }
    }

    // A popup of the SAM bar (AGENTS popup pattern: anchored under the button that opened it, in
    // the window overlay, size from its content, clamped to the window).
    component BarPopup: Popup {
        id: barPopup
        property Item trigger: null
        padding: Theme.spacingSm
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        function resolvePopupGeometry() {
            const overlayRoot = Overlay.overlay;
            if (overlayRoot === null || barPopup.trigger === null)
                return null;
            const origin = barPopup.trigger.mapToItem(overlayRoot, 0, 0);
            const popupWidth = Math.min(barPopup.implicitWidth, overlayRoot.width - Theme.popupMargin * 2);
            const popupHeight = Theme.clampedPopupHeight(overlayRoot.height, barPopup.implicitHeight, 0);
            return {
                x: Theme.clampedPopupX(overlayRoot.width, origin.x + barPopup.trigger.width, popupWidth),
                y: Theme.clampedPopupY(overlayRoot.height, origin.y, barPopup.trigger.height, popupHeight),
                width: popupWidth,
                height: popupHeight
            };
        }

        function updateGeometry() {
            const geometry = barPopup.resolvePopupGeometry();
            if (geometry === null)
                return;
            barPopup.x = geometry.x;
            barPopup.y = geometry.y;
            barPopup.width = geometry.width;
            barPopup.height = geometry.height;
        }

        function openFor(item) {
            const overlayRoot = Overlay.overlay;
            if (item === null || overlayRoot === null)
                return;
            barPopup.trigger = item;
            barPopup.parent = overlayRoot;
            barPopup.updateGeometry();
            barPopup.open();
        }

        // The rows can measure their text between openFor() and the popup becoming visible, a
        // change the handlers below then skip: measured once more when open (2026-11-30).
        onOpened: barPopup.updateGeometry()
        // A row added or changed while open changes the content size.
        onImplicitWidthChanged: {
            if (barPopup.visible)
                barPopup.updateGeometry();
        }
        onImplicitHeightChanged: {
            if (barPopup.visible)
                barPopup.updateGeometry();
        }
        onClosed: barPopup.trigger = null

        background: Rectangle {
            color: Theme.panel
            border.color: Theme.border
            border.width: 1
            radius: Theme.radius
        }
    }

    // Activity B (B-R3a): the SAM reports by family; "Abrir" opens the report page in a SAM tab.
    BarPopup {
        id: reportsPopup
        objectName: "samReportsPopup"

        contentItem: SamReportsPanel {
            viewModel: root.reportsViewModel
        }
    }

    // This session's downloads and PDFs.
    BarPopup {
        id: downloadsPopup
        objectName: "samDownloadsPopup"

        contentItem: ScrollView {
            id: downloadsScroll
            clip: true
            // External audit 2026-11-30 (lot 3 ordered by the owner); design choice from the
            // audit, not asked to the owner: the rows take the popup width (the popup is as wide
            // as its content, clamped to the window), so a long name is cut, never scrolled
            // sideways.
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

            ColumnLayout {
                width: downloadsScroll.availableWidth
                spacing: Theme.spacingSm

                Label {
                    visible: root.downloads.length === 0
                    text: "Nenhum download nesta sessão"
                    color: Theme.mutedText
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeBody
                }
                Repeater {
                    // Rows only while open: each new download rebuilt every row (and its file
                    // check) even with the popup closed; 121 downloads took 124 s in tests (T1).
                    model: downloadsPopup.visible ? root.downloads : []

                    delegate: RowLayout {
                        id: row
                        required property var modelData
                        required property int index
                        // Only a listed document type opens here; anything else, its folder.
                        readonly property bool openable: row.modelData.openable === true
                        Layout.fillWidth: true
                        spacing: Theme.spacingSm

                        // The name takes what the state and buttons leave, cut in the middle.
                        Label {
                            objectName: "samDownloadName_" + row.index
                            Layout.fillWidth: true
                            text: row.modelData.name
                            textFormat: Text.PlainText
                            elide: Text.ElideMiddle
                            color: Theme.text
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeBody
                        }
                        Label {
                            objectName: "samDownloadState_" + row.index
                            text: !row.modelData.done ? (row.modelData.download.totalBytes > 0 ? "Baixando " + Math.round(100 * row.modelData.download.receivedBytes / row.modelData.download.totalBytes) + "%" : "Baixando") : row.modelData.ok && !row.openable ? row.modelData.stateText + " (tipo que o programa não abre: só a pasta)" : row.modelData.stateText
                            textFormat: Text.PlainText
                            color: Theme.mutedText
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeBody
                        }
                        ActionButton {
                            objectName: "samDownloadOpenButton_" + row.index
                            text: "Abrir"
                            secondary: true
                            enabled: row.openable && !root.commands.running
                            onClicked: root.openSaved(row.modelData.path)
                        }
                        ActionButton {
                            objectName: "samDownloadFolderButton_" + row.index
                            text: "Abrir pasta"
                            secondary: true
                            enabled: !root.commands.running
                            onClicked: root.openSaved(row.modelData.folder)
                        }
                    }
                }
            }
        }
    }
}
