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
    readonly property int count: tabList.count
    readonly property alias tabModel: tabList
    // Null when another window of this program already holds the SAM profile folder. Made once the
    // prototype has its storage name, so the profile is the one kept on disk.
    property var profile: null

    Component.onCompleted: root.profile = profilePrototype.instance()

    function openTab(url, request) {
        tabList.append({
            "title": "Pagina do SAM"
        });
        const index = tabList.count - 1;
        const page = root.pageAt(index);
        if (request !== null && page.view !== null)
            page.view.acceptAsNewWindow(request);
        else
            page.load(url);
        if (request === null || request.destination !== WebEngineNewWindowRequest.InNewBackgroundTab)
            root.currentIndex = index;
    }

    function pageAt(index) {
        return pages.itemAt(index) as SamPage;
    }

    function closeTab(index) {
        tabList.remove(index);
        if (tabList.count === 0)
            root.currentIndex = -1;
        else if (root.currentIndex >= tabList.count)
            root.currentIndex = tabList.count - 1;
        else if (root.currentIndex > index)
            root.currentIndex -= 1;
    }

    // The folder name of the SAM profile on disk; tests use their own.
    property string profileName: "sam"

    WebEngineProfilePrototype {
        id: profilePrototype
        storageName: root.profileName
    }

    ListModel {
        id: tabList
    }

    Connections {
        target: root.profile
        function onDownloadRequested(download) {
            download.accept();
            root.notice = "Baixando " + download.downloadFileName + " em " + download.downloadDirectory;
        }
        function onDownloadFinished(download) {
            const filePath = download.downloadDirectory + "/" + download.downloadFileName;
            if (download.state !== WebEngineDownloadRequest.DownloadCompleted) {
                root.notice = "Download nao concluido: " + download.downloadFileName + " (" + download.interruptReasonString + ")";
                return;
            }
            root.viewModel.recordSavedFile("download", download.url, filePath);
            root.notice = "Baixado: " + filePath;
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
                notice: root.notice
                onTitleChanged: tabList.setProperty(tab.index, "title", tab.title)
                onNewTabRequested: function (request) {
                    root.openTab("", request);
                }
                onCloseRequested: root.closeTab(tab.index)
            }
        }
    }
}
