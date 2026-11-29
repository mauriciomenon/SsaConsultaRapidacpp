// SAM page inside the app (P126): the SAM site in a Qt WebView and a bar to go back, reload,
// hand the page to the browser (print, download) and read the load state. A page on another
// host is stopped and offered to the browser. The window holds it now; the main window later.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtWebView
import SsaConsultaRapida

Item {
    id: root
    objectName: "samPage"

    required property var links
    readonly property string title: page.title
    property url lastSamUrl
    property string blockedUrl: ""
    property string errorText: ""
    readonly property string statusText: root.blockedUrl.length > 0 ? "Fora do SAM, nao aberto aqui: " + root.blockedUrl + " - use Abrir no navegador" : root.errorText.length > 0 ? "Erro ao carregar: " + root.errorText : page.loading ? "Carregando " + page.loadProgress + "%" : page.url.toString()

    function load(url) {
        root.blockedUrl = "";
        root.errorText = "";
        page.url = url;
    }

    function reload() {
        if (root.blockedUrl.length > 0) {
            root.load(root.lastSamUrl);
            return;
        }
        root.errorText = "";
        page.reload();
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.margins: Theme.gap
            spacing: Theme.gap

            ActionButton {
                objectName: "samPageBackButton"
                text: "Voltar"
                secondary: true
                enabled: page.canGoBack
                onClicked: page.goBack()
            }
            ActionButton {
                objectName: "samPageReloadButton"
                text: "Recarregar"
                secondary: true
                onClicked: root.reload()
            }
            ActionButton {
                objectName: "samPageBrowserButton"
                text: "Abrir no navegador"
                onClicked: root.links.openInBrowser(root.blockedUrl.length > 0 ? root.blockedUrl : page.url)
            }
            Label {
                objectName: "samPageStatus"
                Layout.fillWidth: true
                text: root.statusText
                elide: Text.ElideRight
                color: root.blockedUrl.length > 0 || root.errorText.length > 0 ? Theme.dangerStrong : Theme.mutedText
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeBody
            }
        }

        WebView {
            id: page
            Layout.fillWidth: true
            Layout.fillHeight: true

            // Qt WebView cannot cancel a navigation, so a page on another host is stopped as
            // soon as its URL shows up.
            onUrlChanged: {
                if (root.links.isOutsideSam(page.url)) {
                    root.blockedUrl = page.url.toString();
                    page.stop();
                    return;
                }
                root.blockedUrl = "";
                if (page.url.toString().startsWith("http"))
                    root.lastSamUrl = page.url;
            }
            onLoadingChanged: function (request) {
                if (request.status === WebView.LoadFailedStatus)
                    root.errorText = request.errorString;
                else if (request.status === WebView.LoadStartedStatus)
                    root.errorText = "";
            }
        }
    }
}
