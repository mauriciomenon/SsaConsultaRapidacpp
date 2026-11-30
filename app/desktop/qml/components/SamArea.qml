// SAM tabs of the main window (P126): one web profile kept on disk for the SAM login, the open
// tabs, and the downloads, which go to the downloads folder and into the saved files history. A
// link that opens a new window becomes a new tab. Contract: docs/contracts/gui-behavior.md.
pragma ComponentBehavior: Bound

import QtQuick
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

    Component.onCompleted: root.profile = profilePrototype.instance()

    function pageAt(index) {
        return pages.itemAt(index) as SamPage;
    }

    function openTab(url, request) {
        // A new window off the SAM opens no tab: the page that asked names it for the browser.
        if (request !== null && !root.viewModel.isSamPage(request.requestedUrl)) {
            const opener = root.pageAt(root.currentIndex);
            if (opener !== null)
                opener.blockedUrl = request.requestedUrl.toString();
            return;
        }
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

    WebEngineProfilePrototype {
        id: profilePrototype
        storageName: root.profileName
    }

    ListModel {
        id: tabList
    }

    // Downloads: only from the SAM (or a page saved here), to the profile's downloads folder.
    Connections {
        target: root.profile
        function onDownloadRequested(download) {
            if (!download.isSavePageDownload && !root.viewModel.isSamPage(download.url)) {
                download.cancel();
                root.notice = "Download fora do SAM recusado: " + download.url + " - use Abrir no navegador";
                return;
            }
            download.accept();
            root.notice = "Baixando " + download.downloadFileName;
        }
        function onDownloadFinished(download) {
            if (download.state !== WebEngineDownloadRequest.DownloadCompleted) {
                if (download.state !== WebEngineDownloadRequest.DownloadCancelled)
                    root.notice = "Download nao concluido: " + download.downloadFileName + " (" + download.interruptReasonString + ")";
                return;
            }
            root.notice = "Baixado: " + root.viewModel.recordDownload(download.url, download.downloadDirectory, download.downloadFileName);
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
            }
        }
    }
}
