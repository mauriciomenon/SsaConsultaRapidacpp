// One SAM tab (P126): the SAM site in a WebEngineView under a browser-style bar (back, forward,
// reload, address, hand-off to the system browser). A page outside the SAM site is refused before
// it loads and offered to the browser; printing saves a PDF to the downloads folder.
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
    property url requestedUrl
    property url lastSamUrl
    property url printedUrl
    property string blockedUrl: ""
    property string errorText: ""
    property bool handOffPending: false
    readonly property WebEngineView view: pageLoader.item as WebEngineView
    readonly property string title: root.view !== null && root.view.title.length > 0 ? root.view.title : "Pagina do SAM"
    readonly property string notice: root.pageNotice.length > 0 ? root.pageNotice : root.areaNotice
    readonly property bool failed: root.profile === null || root.blockedUrl.length > 0 || root.errorText.length > 0 || root.viewModel.lastError.length > 0
    readonly property string statusText: root.profile === null ? "O SAM ja esta aberto em outra janela deste programa: feche-a e abra a aba de novo" : root.blockedUrl.length > 0 ? "Fora do SAM, nao aberto aqui: " + root.blockedUrl + " - use Abrir no navegador" : root.errorText.length > 0 ? root.errorText : root.viewModel.lastError.length > 0 ? root.viewModel.lastError : root.view === null ? "" : root.view.loading ? "Carregando " + root.view.loadProgress + "%" : root.notice.length > 0 ? root.notice : root.view.url.toString()

    signal newTabRequested(var request)
    signal closeRequested
    signal navigationStarted

    function load(url) {
        root.blockedUrl = "";
        root.errorText = "";
        root.requestedUrl = url;
        if (root.view !== null)
            root.view.url = url;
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

    // The browser hand-off runs through the command view model; its refusal shows on this bar.
    Connections {
        target: root.commands
        function onLastResultChanged() {
            if (!root.handOffPending)
                return;
            root.handOffPending = false;
            if (!root.commands.lastSucceeded)
                root.errorText = root.commands.lastStatus === "rejected" ? "Nao abriu no navegador: so abre endereco http ou https" : "Nao abriu no navegador: o Windows nao abriu o endereco";
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: Theme.spacingSm
            Layout.rightMargin: Theme.spacingSm
            spacing: 2

            ToolButton {
                objectName: "samPageBackButton"
                text: String.fromCharCode(0x2190)
                flat: true
                enabled: root.view !== null && root.view.canGoBack
                Accessible.name: "Voltar"
                ToolTip.visible: hovered
                ToolTip.text: "Voltar"
                onClicked: root.view.goBack()
            }
            ToolButton {
                objectName: "samPageForwardButton"
                text: String.fromCharCode(0x2192)
                flat: true
                enabled: root.view !== null && root.view.canGoForward
                Accessible.name: "Avancar"
                ToolTip.visible: hovered
                ToolTip.text: "Avancar"
                onClicked: root.view.goForward()
            }
            ToolButton {
                objectName: "samPageReloadButton"
                text: String.fromCharCode(0x21bb)
                flat: true
                enabled: root.view !== null
                Accessible.name: "Recarregar"
                ToolTip.visible: hovered
                ToolTip.text: "Recarregar"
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
            ToolButton {
                objectName: "samPageBrowserButton"
                text: "Abrir no navegador"
                flat: true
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

            sourceComponent: WebEngineView {
                id: webView
                profile: root.profile
                // Attachments go to the downloads folder; a PDF does not open in a viewer here.
                settings.pdfViewerEnabled: false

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
                onNewWindowRequested: function (request) {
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
                        root.navigationStarted();
                    } else if (info.status === WebEngineView.LoadFailedStatus && root.blockedUrl.length === 0 && root.errorText.length === 0) {
                        root.errorText = "Erro ao carregar: " + info.errorString;
                    } else if (info.status === WebEngineView.LoadSucceededStatus && root.viewModel.isSamPage(info.url) && info.url.toString() !== "about:blank") {
                        root.lastSamUrl = info.url;
                    }
                }
                onCertificateError: function (error) {
                    error.rejectCertificate();
                    root.errorText = "Certificado do site recusado: " + error.description;
                }
                onPrintRequested: {
                    root.printedUrl = webView.url;
                    webView.printToPdf(root.viewModel.pdfFilePath(root.profile.downloadPath, webView.title));
                }
                onPdfPrintingFinished: function (filePath, success) {
                    if (!success) {
                        root.errorText = "PDF nao gravado: " + filePath;
                        return;
                    }
                    root.viewModel.recordSavedFile("pdf", root.printedUrl, filePath);
                    root.pageNotice = "PDF salvo em " + filePath;
                }
            }
        }
    }
}
