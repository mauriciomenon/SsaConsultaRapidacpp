// One SAM tab (P126): the SAM site in a WebEngineView under a browser-style bar (back, forward,
// reload, address, zoom, dark or light page, the downloads list, hand-off to the system browser). A page outside the
// SAM site is refused before it loads and offered to the browser; printing saves a PDF to the
// downloads folder.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtWebEngine
import SsaConsultaRapida

Item {
    id: root
    objectName: "samPage"

    required property var viewModel
    required property var commands
    required property var profile
    // Download notice of the SAM area, shared by its tabs.
    property string areaNotice: ""
    // This tab's own notice (a printed PDF).
    property string pageNotice: ""
    // One zoom for all SAM tabs, kept by the SAM area.
    property real zoomFactor: 1.0
    // Owner 2026-12-09: the zoom a reset goes back to, the default of the SAM area (90%).
    property real defaultZoomFactor: 1.0
    // How many files the SAM area lists in its downloads popup.
    property int downloadCount: 0
    // The SAM area has the SAM reports list (activity B): the bar shows its button.
    property bool reportsEnabled: false
    // Owner 2026-12-07 (P153): the page drawn dark by the native dark mode of Qt WebEngine; the
    // SAM area chooses it for all its tabs.
    property bool dark: false
    property url requestedUrl
    property url lastSamUrl
    // Owner 2026-12-09 (P157 item 5, "o navegador interno demorou muito para abrir"): how long
    // the last page took to load, also written to the log; -1 before the first one.
    property int lastLoadMs: -1
    property double loadStartedAt: 0
    readonly property double openedAt: Date.now()
    property url printedUrl
    property string blockedUrl: ""
    property string errorText: ""
    property bool handOffPending: false
    // One print at a time per tab: a second window.print waits for the first PDF.
    property bool printing: false
    readonly property WebEngineView view: pageLoader.item as WebEngineView
    readonly property string title: root.view !== null && root.view.title.length > 0 ? root.view.title : "Página do SAM"
    readonly property string notice: root.pageNotice.length > 0 ? root.pageNotice : root.areaNotice
    // 2026-11-30 (owner, item 7): a failed saved files list shows as a notice of the tab that
    // saved, not as a failed state of every tab.
    readonly property bool failed: root.profile === null || root.blockedUrl.length > 0 || root.errorText.length > 0
    readonly property string statusText: root.profile === null ? "O SAM já está aberto em outra janela deste programa: feche-a e abra a aba de novo" : root.blockedUrl.length > 0 ? "Fora do SAM, não aberto aqui: " + root.blockedUrl + " - use Abrir no navegador" : root.errorText.length > 0 ? root.errorText : root.view === null ? "" : root.view.loading ? "Carregando " + root.view.loadProgress + "%" : root.notice.length > 0 ? root.notice : root.view.url.toString()

    signal newTabRequested(var request)
    signal closeRequested
    signal navigationStarted
    signal zoomRequested(real factor)
    signal downloadsRequested(Item trigger)
    signal reportsRequested(Item trigger)
    signal darkToggleRequested
    signal pdfSaved(string filePath)

    function load(url) {
        root.blockedUrl = "";
        root.errorText = "";
        root.pageNotice = "";
        root.requestedUrl = url;
        if (root.view !== null)
            root.view.url = url;
    }

    // The page of a link that opens a new window. Qt takes the page over after the handler of the
    // request returns, and tells Chromium that a view became visible only when it was hidden at
    // that moment. Without it the process of the page stays at idle priority until the page
    // arrives: with the processors busy, the tab of the tests stayed empty for over 20 s (2026-12-24).
    function adopt(request) {
        root.view.visible = false;
        root.view.acceptAsNewWindow(request);
        Qt.callLater(root.showAdopted);
    }

    function showAdopted() {
        if (root.view !== null)
            root.view.visible = true;
    }

    // Back to the last SAM page that finished loading, else the page asked for, else the home.
    function reload() {
        if (root.view === null)
            return;
        if (root.blockedUrl.length > 0 || root.view.url.toString().length === 0) {
            root.load(root.lastSamUrl.toString().length > 0 ? root.lastSamUrl : root.requestedUrl.toString().length > 0 ? root.requestedUrl : root.viewModel.homeUrl);
            return;
        }
        root.errorText = "";
        root.view.reload();
    }

    function openInBrowser() {
        if (root.commands.running || root.view === null)
            return;
        root.handOffPending = true;
        root.commands.openWebPage(root.blockedUrl.length > 0 ? root.blockedUrl : root.view.url);
    }

    // A tab closed while printing never gets its PDF result: the count of writes still ends.
    Component.onDestruction: {
        if (root.printing)
            root.viewModel.transferFinished();
    }

    // The PDF is on disk even when its line in the saved files list is not: the failure joins
    // the notice while it still shows that file.
    Connections {
        target: root.viewModel
        function onSavedFileRecorded(filePath, error) {
            if (error.length > 0 && root.pageNotice === "PDF salvo em " + filePath)
                root.pageNotice += "; " + error;
        }
    }

    // The browser hand-off runs through the command view model; its refusal shows on this bar.
    Connections {
        target: root.commands
        function onLastResultChanged() {
            if (!root.handOffPending)
                return;
            root.handOffPending = false;
            if (!root.commands.lastSucceeded)
                root.errorText = root.commands.lastStatus === "rejected" ? "Não abriu no navegador: só abre endereço http ou https" : "Não abriu no navegador: o sistema não abriu o endereço";
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: Theme.spacingSm
            Layout.rightMargin: Theme.spacingSm
            // The button boxes keep off the tab above and the line below.
            Layout.topMargin: Theme.spacingSm
            Layout.bottomMargin: Theme.spacingSm
            spacing: 2

            IconButton {
                objectName: "samPageBackButton"
                symbol: "arrow-left"
                hint: "Voltar"
                enabled: root.view !== null && root.view.canGoBack
                onClicked: root.view.goBack()
            }
            IconButton {
                objectName: "samPageForwardButton"
                symbol: "arrow-right"
                hint: "Avançar"
                enabled: root.view !== null && root.view.canGoForward
                onClicked: root.view.goForward()
            }
            IconButton {
                objectName: "samPageReloadButton"
                symbol: "reload"
                hint: "Recarregar"
                enabled: root.view !== null
                onClicked: root.reload()
            }
            Label {
                objectName: "samPageStatus"
                Layout.fillWidth: true
                Layout.leftMargin: Theme.spacingSm
                text: root.statusText
                textFormat: Text.PlainText
                elide: Text.ElideRight
                color: root.failed ? Theme.dangerStrong : Theme.mutedText
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeBody
            }
            IconButton {
                objectName: "samPageZoomOutButton"
                symbol: "minus"
                hint: "Diminuir zoom"
                onClicked: root.zoomRequested(root.zoomFactor - 0.05)
            }
            // The percent is a label; a click on it still puts the zoom back to 100%.
            Label {
                objectName: "samPageZoomResetButton"
                leftPadding: Theme.spacingSm
                rightPadding: Theme.spacingSm
                text: Math.round(root.zoomFactor * 100) + "%"
                color: Theme.text
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeBody
                ToolTip.visible: zoomHover.hovered
                ToolTip.text: "Voltar a " + Math.round(root.defaultZoomFactor * 100) + "% (Ctrl+0)"
                ToolTip.delay: Theme.toolTipDelayMs

                HoverHandler {
                    id: zoomHover
                }
                TapHandler {
                    onTapped: root.zoomRequested(root.defaultZoomFactor)
                }
            }
            IconButton {
                objectName: "samPageZoomInButton"
                symbol: "plus"
                hint: "Aumentar zoom"
                onClicked: root.zoomRequested(root.zoomFactor + 0.05)
            }
            // The hint names what a click does: the page in the other look.
            IconButton {
                objectName: "samPageDarkButton"
                Layout.leftMargin: Theme.gap
                symbol: "contrast"
                hint: root.dark ? "Página clara" : "Página escura"
                onClicked: root.darkToggleRequested()
            }
            IconButton {
                id: reportsButton
                objectName: "samReportsButton"
                Layout.leftMargin: Theme.gap
                visible: root.reportsEnabled
                symbol: "list"
                hint: "Relatórios do SAM"
                onClicked: root.reportsRequested(reportsButton)
            }
            IconButton {
                id: downloadsButton
                objectName: "samDownloadsButton"
                Layout.leftMargin: root.reportsEnabled ? 0 : Theme.gap
                symbol: "download"
                hint: "Downloads"
                onClicked: root.downloadsRequested(downloadsButton)
            }
            Label {
                objectName: "samDownloadsCount"
                visible: root.downloadCount > 0
                text: String(root.downloadCount)
                color: Theme.mutedText
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeMicro
            }
            IconButton {
                objectName: "samPageBrowserButton"
                Layout.leftMargin: Theme.gap
                symbol: "external"
                hint: "Abrir no navegador"
                enabled: root.view !== null && !root.commands.running
                onClicked: root.openInBrowser()
            }
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 1
            color: Theme.borderSoft
        }

        Loader {
            id: pageLoader
            Layout.fillWidth: true
            Layout.fillHeight: true
            active: root.profile !== null
            // A tab opened while another window held the profile gets its page when it can.
            onLoaded: {
                if (root.requestedUrl.toString().length > 0)
                    root.view.url = root.requestedUrl;
            }

            sourceComponent: WebEngineView {
                id: webView
                profile: root.profile
                zoomFactor: root.zoomFactor
                // Attachments go to the downloads folder; a PDF does not open in a viewer here.
                settings.pdfViewerEnabled: false
                settings.forceDarkMode: root.dark

                // 2026-11-30 (owner, item 9b): iframes are not checked; only the main frame.
                onNavigationRequested: function (request) {
                    if (!request.isMainFrame)
                        return;
                    if (root.viewModel.isSamPage(request.url)) {
                        root.blockedUrl = "";
                        return;
                    }
                    request.reject();
                    root.blockedUrl = request.url.toString();
                }
                // A new window off the SAM opens no tab: this page names it for the browser
                // (audit 2026-11-30, item 5, fixed under the owner's
                // go-ahead of 2026-11-30: the page that asked, whichever tab is in front).
                onNewWindowRequested: function (request) {
                    if (!root.viewModel.isSamPage(request.requestedUrl)) {
                        root.blockedUrl = request.requestedUrl.toString();
                        return;
                    }
                    root.newTabRequested(request);
                }
                onWindowCloseRequested: root.closeRequested()
                // Only a page that finished loading is where Recarregar goes back to: a SAM
                // address that redirects off the SAM would refuse again. A certificate refusal
                // keeps its own message over the load failure that follows it.
                onLoadingChanged: function (info) {
                    if (info.status === WebEngineView.LoadStartedStatus) {
                        root.errorText = "";
                        root.pageNotice = "";
                        root.loadStartedAt = Date.now();
                        root.navigationStarted();
                        return;
                    }
                    if (root.loadStartedAt > 0) {
                        // The address without its query, which may carry the session.
                        const first = root.lastLoadMs < 0;
                        root.lastLoadMs = Date.now() - root.loadStartedAt;
                        console.info("SAM tab: " + (info.status === WebEngineView.LoadSucceededStatus ? "loaded" : "not loaded") + " in " + root.lastLoadMs + " ms" + (first ? " (" + (Date.now() - root.openedAt) + " ms after the tab opened)" : "") + ": " + info.url.toString().split("?")[0]);
                    }
                    if (info.status === WebEngineView.LoadFailedStatus && root.blockedUrl.length === 0 && root.errorText.length === 0) {
                        root.errorText = "Erro ao carregar: " + info.errorString;
                    } else if (info.status === WebEngineView.LoadSucceededStatus && root.viewModel.isSamPage(info.url) && info.url.toString() !== "about:blank") {
                        root.lastSamUrl = info.url;
                    }
                }
                onCertificateError: function (error) {
                    error.rejectCertificate();
                    root.errorText = "Certificado do site recusado: " + error.description;
                }
                // P132 (c), owner 2026-12-01: the SAM logs in by its own form, so a server's
                // password request (HTTP 401) is refused here and named in the bar, without the
                // WebEngine dialog. A proxy password keeps the WebEngine dialog.
                onAuthenticationDialogRequested: function (request) {
                    // The QML name is AuthenticationDialogRequest (plugins.qmltypes); the docs'
                    // WebEngineAuthenticationDialogRequest is undefined at run time.
                    if (request.type !== AuthenticationDialogRequest.AuthenticationTypeHTTP)
                        return;
                    request.accepted = true;
                    request.dialogReject();
                    root.errorText = "Pedido de senha do site recusado: " + request.url + " - use Abrir no navegador";
                }
                onPrintRequested: {
                    // External audit 2026-11-30 (lot 3 ordered by the owner); design choice from
                    // the audit, not asked to the owner: a second request says why nothing happens.
                    if (root.printing) {
                        root.pageNotice = "Já há um PDF sendo gerado nesta aba: aguarde ele terminar";
                        return;
                    }
                    root.printing = true;
                    root.viewModel.transferStarted();
                    root.printedUrl = webView.url;
                    webView.printToPdf(root.viewModel.pdfFilePath(root.profile.downloadPath, webView.title));
                }
                onPdfPrintingFinished: function (filePath, success) {
                    root.printing = false;
                    root.viewModel.transferFinished();
                    if (!success) {
                        root.errorText = "PDF não gravado: " + filePath;
                        return;
                    }
                    root.viewModel.recordSavedFile("pdf", root.printedUrl, filePath);
                    // The line is written on a worker: a failure joins this notice when it
                    // arrives (onSavedFileRecorded).
                    root.pageNotice = "PDF salvo em " + filePath;
                    root.pdfSaved(filePath);
                }
            }
        }
    }
}
