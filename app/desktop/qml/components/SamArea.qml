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
    // Zoom of every SAM tab, 25% to 500% (the WebEngineView range); not kept after the session.
    property real zoomFactor: 1.0
    // This session's downloads and saved PDFs, oldest first, as {id, download, name, folder,
    // path, done, ok, stateText}. The list only offers to open them; nothing opens by itself.
    property var downloads: []
    property bool openPending: false

    Component.onCompleted: root.profile = profilePrototype.instance()

    function pageAt(index) {
        return pages.itemAt(index) as SamPage;
    }

    function openTab(url, request) {
        if (root.profile === null)
            root.profile = profilePrototype.instance();
        tabList.append({
            "title": "Pagina do SAM"
        });
        const index = tabList.count - 1;
        const page = root.pageAt(index);
        if (page === null)
            return;
        if (request !== null && page.view !== null)
            page.view.acceptAsNewWindow(request);
        else
            page.load(url);
        if (request === null || request.destination !== WebEngineNewWindowRequest.InNewBackgroundTab)
            root.currentIndex = index;
    }

    function closeTab(index) {
        if (index < 0 || index >= tabList.count)
            return;
        tabList.remove(index);
        if (tabList.count === 0)
            root.currentIndex = -1;
        else if (root.currentIndex >= tabList.count)
            root.currentIndex = tabList.count - 1;
        else if (root.currentIndex > index)
            root.currentIndex -= 1;
    }

    // Two decimals, so ten steps up and ten down come back to 100%.
    function setZoom(factor) {
        root.zoomFactor = Math.round(Math.min(5, Math.max(0.25, factor)) * 100) / 100;
    }

    // A saved file or its folder, through the OpenPath command; a refusal shows in the bar.
    function openSaved(path) {
        root.openPending = true;
        root.commands.openPath(path);
    }

    function listSaved(entry) {
        root.downloads = root.downloads.concat([entry]);
    }

    function replaceSaved(index, entry) {
        const list = root.downloads.slice();
        list[index] = entry;
        root.downloads = list;
    }

    WebEngineProfilePrototype {
        id: profilePrototype
        storageName: root.profileName
    }

    ListModel {
        id: tabList
    }

    // The zoom keys act only while a SAM tab is in front, not on "Consulta".
    Shortcut {
        sequences: ["Ctrl++", "Ctrl+="]
        enabled: root.visible && root.currentIndex >= 0
        onActivated: root.setZoom(root.zoomFactor + 0.1)
    }
    Shortcut {
        sequence: "Ctrl+-"
        enabled: root.visible && root.currentIndex >= 0
        onActivated: root.setZoom(root.zoomFactor - 0.1)
    }
    Shortcut {
        sequence: "Ctrl+0"
        enabled: root.visible && root.currentIndex >= 0
        onActivated: root.setZoom(1)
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
                // The file is on disk even when its line in the saved files list is not.
                root.notice = "Baixado: " + path + (root.viewModel.lastError.length > 0 ? "; " + root.viewModel.lastError : "");
            } else if (download.state !== WebEngineDownloadRequest.DownloadCancelled) {
                root.notice = "Download nao concluido: " + download.downloadFileName + " (" + download.interruptReasonString + ")";
            }
            root.replaceSaved(index, {
                "id": entry.id,
                "download": null,
                "name": entry.name,
                "folder": entry.folder,
                "path": path,
                "done": true,
                "ok": completed,
                "stateText": completed ? "Concluido" : download.state === WebEngineDownloadRequest.DownloadCancelled ? "Cancelado" : "Nao concluido: " + download.interruptReasonString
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
                root.notice = root.commands.lastStatus === "rejected" ? "Nao abriu: programa, script ou pasta fora das permitidas" : "Nao abriu: o sistema nao abriu o arquivo";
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
                downloadCount: root.downloads.length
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
                onDownloadsRequested: function (trigger) {
                    downloadsPopup.openFor(trigger);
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

    // This session's downloads and PDFs (AGENTS popup pattern: anchored under the button that
    // opened it, in the window overlay, size from its content, clamped to the window).
    Popup {
        id: downloadsPopup
        objectName: "samDownloadsPopup"
        property Item trigger: null
        padding: Theme.spacingSm
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        function resolvePopupGeometry() {
            const overlayRoot = Overlay.overlay;
            if (overlayRoot === null || downloadsPopup.trigger === null)
                return null;
            const origin = downloadsPopup.trigger.mapToItem(overlayRoot, 0, 0);
            const popupWidth = Math.min(downloadsPopup.implicitWidth, overlayRoot.width - Theme.popupMargin * 2);
            const popupHeight = Theme.clampedPopupHeight(overlayRoot.height, downloadsPopup.implicitHeight, 0);
            return {
                x: Theme.clampedPopupX(overlayRoot.width, origin.x + downloadsPopup.trigger.width, popupWidth),
                y: Theme.clampedPopupY(overlayRoot.height, origin.y, downloadsPopup.trigger.height, popupHeight),
                width: popupWidth,
                height: popupHeight
            };
        }

        function updateGeometry() {
            const geometry = downloadsPopup.resolvePopupGeometry();
            if (geometry === null)
                return;
            downloadsPopup.x = geometry.x;
            downloadsPopup.y = geometry.y;
            downloadsPopup.width = geometry.width;
            downloadsPopup.height = geometry.height;
        }

        function openFor(item) {
            const overlayRoot = Overlay.overlay;
            if (item === null || overlayRoot === null)
                return;
            downloadsPopup.trigger = item;
            downloadsPopup.parent = overlayRoot;
            downloadsPopup.updateGeometry();
            downloadsPopup.open();
        }

        // A download added or finished while open changes the content size.
        onImplicitWidthChanged: {
            if (downloadsPopup.visible)
                downloadsPopup.updateGeometry();
        }
        onImplicitHeightChanged: {
            if (downloadsPopup.visible)
                downloadsPopup.updateGeometry();
        }
        onClosed: downloadsPopup.trigger = null

        background: Rectangle {
            color: Theme.panel
            border.color: Theme.border
            border.width: 1
            radius: Theme.radius
        }

        contentItem: ScrollView {
            clip: true

            ColumnLayout {
                spacing: Theme.spacingSm

                Label {
                    visible: root.downloads.length === 0
                    text: "Nenhum download nesta sessao"
                    color: Theme.mutedText
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeBody
                }
                Repeater {
                    model: root.downloads

                    delegate: RowLayout {
                        id: row
                        required property var modelData
                        required property int index
                        // A program or script is never opened here, only its folder.
                        readonly property bool openable: row.modelData.ok && root.viewModel.canOpenFile(row.modelData.path)
                        spacing: Theme.spacingSm

                        Label {
                            text: row.modelData.name
                            textFormat: Text.PlainText
                            color: Theme.text
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeBody
                        }
                        Label {
                            objectName: "samDownloadState_" + row.index
                            text: !row.modelData.done ? (row.modelData.download.totalBytes > 0 ? "Baixando " + Math.round(100 * row.modelData.download.receivedBytes / row.modelData.download.totalBytes) + "%" : "Baixando") : row.modelData.ok && !row.openable ? row.modelData.stateText + " (programa ou script: so a pasta)" : row.modelData.stateText
                            textFormat: Text.PlainText
                            color: Theme.mutedText
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeBody
                        }
                        Button {
                            objectName: "samDownloadOpenButton_" + row.index
                            text: "Abrir"
                            enabled: row.openable && !root.commands.running
                            onClicked: root.openSaved(row.modelData.path)
                        }
                        Button {
                            objectName: "samDownloadFolderButton_" + row.index
                            text: "Abrir pasta"
                            enabled: !root.commands.running
                            onClicked: root.openSaved(row.modelData.folder)
                        }
                    }
                }
            }
        }
    }
}
