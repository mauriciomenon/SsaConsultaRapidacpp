// Qt Quick Test for dialog screen texts and footer breathing room (owner 2026-12-15):
// WorkflowProgressDialog accented report/help terms, LogHistoryDialog singular/plural count
// label, and DataSetupWizard footer buttons keeping Theme.spacingLg from the dialog edges.
import QtQuick
import QtQuick.Controls
import QtTest
import SsaConsultaRapida
import "../components" as Components

Item {
    id: scene
    width: 900
    height: 700

    QtObject {
        id: workflowStub
        property var fileReportRows: []
        property var importSummaryRows: []
        property var reportIssues: []
        property url suggestedReportUrl: ""
        property string fileReportText: ""
        property bool canCancel: false

        signal reportSaved(bool succeeded)
        signal progressSessionStarted(string operationLabel)
        signal progressChanged(int percentage, string status, int currentFile, int totalFiles, string fileName)
        signal progressOutputLine(string line)
        signal progressErrorLine(string line)
        signal progressSessionFinished(bool succeeded, bool canceled, string title, string message)

        function availableWindowGeometry(window) {
            return Qt.rect(0, 0, 1280, 800);
        }
        function saveReport(file, text) {
        }
        function cancel() {
        }
    }

    Components.WorkflowProgressDialog {
        id: progressDialog
        workflowViewModel: workflowStub
    }

    ListModel {
        id: logsModel
        function entryText(index) {
            return index >= 0 && index < count ? get(index).message : "";
        }
        function allText() {
            return "";
        }
    }

    QtObject {
        id: logViewModelStub
        property var logs: logsModel
        function copyTextToClipboard(text) {
        }
    }

    Components.LogHistoryDialog {
        id: logDialog
        viewModel: logViewModelStub
        visible: false
    }

    Components.HelpDialog {
        id: helpDialog
        helpText: "Ajuda"
    }

    Components.AboutDialog {
        id: aboutDialog
    }

    QtObject {
        id: samRefreshStub
        property bool samRefreshEnabled: false
        property bool samAutoRefreshEnabled: false
        property bool running: false
        property string samScrapRoot: ""
        property string samCaFile: ""
        property string samApiBaseUrl: ""
        property string samExecutorSectors: ""
        property string samScopeName: "consulta"
        property int samRefreshIntervalMinutes: 30
    }

    Components.SamRefreshDialog {
        id: samRefreshDialog
        workflowViewModel: samRefreshStub
    }

    QtObject {
        id: dataSetupStub
        property int action: 0
        property bool running: false
        property string progressMessage: ""
        property bool canCancel: false
        property int destinationMode: 0
        property string destinationPath: "/dados/ssas.db"
        property string errorMessage: ""
        property string noticeMessage: ""

        function setAction(value) {
            action = value;
        }
        function setDestinationMode(value) {
            destinationMode = value;
        }
        function setCustomDestination(url) {
        }
        function setSourceDatabase(url) {
        }
        function setXlsxFiles(files) {
        }
        function cancel() {
        }
        function execute() {
        }
        function openConfiguredData() {
        }
    }

    ApplicationWindow {
        id: wizardHost
        width: 900
        height: 700
        visible: false

        Components.DataSetupWizard {
            id: dataSetupWizard
            viewModel: dataSetupStub
        }
    }

    TestCase {
        name: "DialogTextsAndFooters"
        when: windowShown

        function cleanup() {
            dataSetupWizard.close();
            tryVerify(() => !dataSetupWizard.visible, 5000);
            wizardHost.close();
            tryVerify(() => !wizardHost.visible, 5000);
            logDialog.close();
            tryVerify(() => !logDialog.visible, 5000);
            progressDialog.hide();
            logsModel.clear();
        }

        function visibleFooterButtons(row) {
            let buttons = [];
            for (let index = 0; index < row.children.length; ++index) {
                const child = row.children[index];
                if (child.visible && typeof child.text === "string" && child.text.length > 0)
                    buttons.push(child);
            }
            return buttons;
        }

        function verifyFooterButtonsMargins(dialog, row, expectedCount) {
            tryVerify(() => {
                const buttons = visibleFooterButtons(row);
                return buttons.length === expectedCount && !isPolishScheduled(dialog.footer) && !isPolishScheduled(row) && row.width > 0 && row.height > 0 && buttons.every(button => button.width > 0 && button.height > 0);
            }, 5000);
            const bg = dialog.background;
            verify(bg !== null && bg.width > 0 && bg.height > 0);
            const buttons = visibleFooterButtons(row);
            compare(buttons.length, expectedCount);
            for (const button of buttons) {
                const topLeft = button.mapToItem(bg, 0, 0);
                const bottomRight = button.mapToItem(bg, button.width, button.height);
                const leftGap = topLeft.x;
                const rightGap = bg.width - bottomRight.x;
                const bottomGap = bg.height - bottomRight.y;
                verify(leftGap >= Theme.spacingLg - 0.5, button.text + " left gap " + leftGap + " < " + Theme.spacingLg);
                verify(rightGap >= Theme.spacingLg - 0.5, button.text + " right gap " + rightGap + " < " + Theme.spacingLg);
                verify(bottomGap >= Theme.spacingLg - 0.5, button.text + " bottom gap " + bottomGap + " < " + Theme.spacingLg);
            }
            return buttons;
        }

        // Owner 2026-12-09 (rule 87): Esc leaves any box; on 2026-12-28 these four had no Esc.
        function test_escape_closes_the_help_about_log_and_sam_windows_data() {
            return [
                {
                    tag: "help",
                    dialog: helpDialog,
                    focused: "helpTextArea"
                },
                {
                    tag: "about",
                    dialog: aboutDialog,
                    focused: ""
                },
                {
                    tag: "log",
                    dialog: logDialog,
                    focused: "logHistoryDetail"
                },
                {
                    tag: "sam",
                    dialog: samRefreshDialog,
                    focused: ""
                }
            ];
        }

        function test_escape_closes_the_help_about_log_and_sam_windows(data) {
            data.dialog.show();
            data.dialog.requestActivate();
            tryVerify(() => data.dialog.active, 5000, "window active");
            // The text the user was selecting holds the keyboard.
            if (data.focused.length > 0)
                findChild(data.dialog, data.focused).forceActiveFocus();
            keyClick(Qt.Key_Escape);
            tryVerify(() => !data.dialog.visible, 5000, "window closed by Esc");
        }

        function test_workflow_progress_dialog_uses_accented_report_and_help_terms() {
            const terms = progressDialog.helpRows.map(row => row.term);
            verify(terms.indexOf("Sem alteração / SSAs sem alteração") >= 0);
            verify(terms.indexOf("Linhas descartadas sem número válido") >= 0);
            verify(terms.indexOf("SSAs sem descrição / SSAs sem data de cadastro") >= 0);
            verify(progressDialog.columnTitles.indexOf("Sem alteração") >= 0);
            verify(progressDialog.reportText().indexOf("\n\nRelatório por arquivo\n") >= 0);
        }

        function test_log_history_dialog_uses_singular_for_one_event_and_plural_for_many() {
            logDialog.show();
            tryVerify(() => logDialog.visible, 5000);
            const label = findChild(logDialog, "logHistoryCountLabel");
            verify(label !== null);

            logsModel.append({
                timestamp: "2026-12-15 10:00:00",
                severity: "Info",
                source: "App",
                message: "Evento 1"
            });
            compare(label.text, "Último evento (limite: 30)");

            logsModel.append({
                timestamp: "2026-12-15 10:01:00",
                severity: "Info",
                source: "App",
                message: "Evento 2"
            });
            logsModel.append({
                timestamp: "2026-12-15 10:02:00",
                severity: "Warning",
                source: "App",
                message: "Evento 3"
            });
            compare(label.text, "Últimos 3 eventos (limite: 30)");
        }

        // Pictures of 2026-12-28: a long event ran out of the list with no sign of the cut.
        function test_long_event_of_the_log_ends_in_dots_in_the_list() {
            logDialog.show();
            tryVerify(() => logDialog.visible, 5000);
            const message = "orphan derivation cleanup workflow adapter is unavailable ".repeat(4);
            logsModel.append({
                timestamp: "2026-12-28 10:03:00",
                severity: "Error",
                source: "Workflow",
                message: message
            });
            const list = findChild(logDialog, "logHistoryList");
            tryVerify(() => list.itemAtIndex(0) !== null);
            const lines = list.itemAtIndex(0).contentItem.children;
            tryVerify(() => lines[1].truncated === true);
            compare(lines[0].text, "2026-12-28 10:03:00  [Error] Workflow");
            verify(!lines[0].truncated);
            verify(lines[1].width <= list.width);
        }

        function test_data_setup_wizard_footer_buttons_keep_theme_margin_from_edges() {
            wizardHost.show();
            tryVerify(() => wizardHost.visible, 5000);
            dataSetupWizard.openOptional();
            tryVerify(() => dataSetupWizard.opened && dataSetupWizard.background.width >= 700 && dataSetupWizard.background.height >= 500, 5000);

            const row = findChild(dataSetupWizard.footer, "dataSetupFooterRow");
            verify(row !== null);

            const page1Buttons = verifyFooterButtonsMargins(dataSetupWizard, row, 2);
            const nextFromPage1 = page1Buttons.find(button => button.text === "Avançar");
            verify(nextFromPage1 !== undefined);
            nextFromPage1.clicked();

            const page2Buttons = verifyFooterButtonsMargins(dataSetupWizard, row, 3);
            const nextFromPage2 = page2Buttons.find(button => button.text === "Avançar");
            verify(nextFromPage2 !== undefined);
            nextFromPage2.clicked();

            const page3Buttons = verifyFooterButtonsMargins(dataSetupWizard, row, 3);
            compare(page3Buttons.map(button => button.text), ["Voltar", "Cancelar", "Executar"]);
        }
    }
}
