// Qt Quick Test of the SAM reports panel (activity B, B-R3a): each row under its family, the open
// button off for a report without a page, and a click that asks to open the report by its key.
import QtQuick
import QtTest
import "../components" as Components

// The panel sits beside the TestCase, not inside it: a TestCase is invisible and its children get
// no mouse events.
Item {
    id: scene
    width: 420
    height: 360

    // The shape of SamReportsViewModel: the families of report rows and the open request.
    QtObject {
        id: reportsModel
        property string lastOpened: ""
        property var families: [
            {
                "name": "Emissao",
                "reports": [
                    {
                        "key": "aprovacao_emissao",
                        "family": "Emissao",
                        "title": "SSAs Pendentes de Aprovacao na Emissao",
                        "main": true,
                        "ready": true,
                        "importable": false,
                        "lastDownload": "03/12/2026 09:07"
                    }
                ]
            },
            {
                "name": "Execucao",
                "reports": [
                    {
                        "key": "execucao_parcial",
                        "family": "Execucao",
                        "title": "SSAs Pendentes com Execucao Parcial",
                        "main": false,
                        "ready": false,
                        "importable": false,
                        "lastDownload": ""
                    },
                    {
                        "key": "executadas",
                        "family": "Execucao",
                        "title": "SSAs Executadas",
                        "main": true,
                        "ready": true,
                        "importable": true,
                        "lastDownload": ""
                    }
                ]
            }
        ]
        function openReport(key) {
            reportsModel.lastOpened = key;
        }
    }

    Components.SamReportsPanel {
        id: panel
        anchors.fill: parent
        viewModel: reportsModel
    }

    TestCase {
        name: "SamReportsPanel"
        when: windowShown

        function init() {
            reportsModel.lastOpened = "";
        }

        function found(name) {
            const item = findChild(panel, name);
            verify(item !== null, name);
            return item;
        }

        // Not "top": the TestCase already has a property of that name.
        function topOf(name) {
            return found(name).mapToItem(panel, 0, 0).y;
        }

        function test_rows_sit_under_their_family() {
            compare(found("samReportsHeader").text, "Relatorios do SAM");
            compare(found("samReportFamily_Emissao").text, "Emissao");
            compare(found("samReportFamily_Execucao").text, "Execucao");
            verify(topOf("samReportsHeader") < topOf("samReportFamily_Emissao"));
            verify(topOf("samReportFamily_Emissao") < topOf("samReportRow_aprovacao_emissao"));
            verify(topOf("samReportRow_aprovacao_emissao") < topOf("samReportFamily_Execucao"));
            verify(topOf("samReportFamily_Execucao") < topOf("samReportRow_execucao_parcial"));
            verify(topOf("samReportRow_execucao_parcial") < topOf("samReportRow_executadas"));
            // The main reports are the bold ones.
            verify(found("samReportTitle_executadas").font.bold);
            verify(!found("samReportTitle_execucao_parcial").font.bold);
            compare(found("samReportLastDownload_aprovacao_emissao").text, "03/12/2026 09:07");
            verify(!found("samReportLastDownload_executadas").visible);
        }

        function test_open_is_off_for_a_report_without_a_page() {
            const off = found("samReportOpenButton_execucao_parcial");
            verify(!off.enabled);
            compare(off.hint, "Sem endereco");
            compare(off.symbol, "external");
            const on = found("samReportOpenButton_executadas");
            verify(on.enabled);
            compare(on.hint, "Abrir");
            mouseClick(off);
            compare(reportsModel.lastOpened, "");
        }

        function test_click_asks_to_open_the_report_by_its_key() {
            mouseClick(found("samReportOpenButton_executadas"));
            compare(reportsModel.lastOpened, "executadas");
            mouseClick(found("samReportOpenButton_aprovacao_emissao"));
            compare(reportsModel.lastOpened, "aprovacao_emissao");
        }
    }
}
