// Progress and report window of an import or maintenance workflow: current file and percentage
// with cancel, then the summary, the per-file report, errors and warnings, and the log.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import SsaConsultaRapida

ApplicationWindow {
    id: root
    required property var workflowViewModel
    // Maximum share of the report table width taken by fixed status/counter columns,
    // leaving the remainder for the file name column.
    readonly property real fixedColumnsMaxWidthRatio: 0.76
    // Maximum height of the issues list relative to the dialog height so the file table keeps room.
    readonly property real issuesMaxHeightRatio: 0.17
    // Owner rule 38: a fixed width never cuts the text.
    readonly property int headerButtonWidth: 84
    readonly property int logPreferredHeight: 120
    readonly property int cancelButtonWidth: 180
    readonly property int closeButtonWidth: 100
    readonly property string cancelRequestedText: "Cancelamento solicitado"
    property string operationLabel: ""
    property string statusText: ""
    property string currentFileName: ""
    property int currentFile: 0
    property int totalFiles: 0
    property int percentage: 0
    property bool cancelRequested: false
    property bool terminal: false
    property string terminalLabel: ""
    property url logFileUrl
    property string reportFeedback: ""
    property var fullOutput: []
    // push() on a var array does not notify bindings; this flag does, without copying the log.
    property bool hasOutput: false
    property var fullErrors: []
    readonly property var fileRows: workflowViewModel.fileReportRows
    readonly property var summaryRows: workflowViewModel.importSummaryRows
    readonly property var detailSummaryRows: summaryRows.filter(row => !row.key)
    readonly property var keySummaryRows: summaryRows.filter(row => row.key)
    readonly property var issueRows: terminal ? workflowViewModel.reportIssues : fullErrors
    property bool logExpanded: false
    property bool helpVisible: false
    readonly property var helpRows: [
        {
            term: "Status",
            text: "OK: a planilha foi lida e gravada. Ignorado: o arquivo não é uma planilha de SSA; nada foi gravado e isso não é erro. Erro: a planilha não pode ser usada; o motivo aparece em Erros e avisos."
        },
        {
            term: "Novas / SSAs novas",
            text: "SSAs que não existiam no banco e foram incluídas."
        },
        {
            term: "Atualizadas / SSAs atualizadas",
            text: "SSAs que já existiam e tiveram algum dado alterado pela planilha."
        },
        {
            term: "Verificadas / SSAs verificadas",
            text: "SSAs com os mesmos dados do banco; foi registrada apenas a planilha mais recente como origem."
        },
        {
            term: "Sem alteração / SSAs sem alteração",
            text: "SSAs com os mesmos dados do banco; nada foi gravado."
        },
        {
            term: "Linha com \"-\" nos contadores",
            text: "Planilha de derivadas: o resultado aparece como ligações aceitas e descartadas."
        },
        {
            term: "Arquivos examinados",
            text: "Arquivos encontrados para esta importação."
        },
        {
            term: "Aplicados",
            text: "Planilhas lidas e gravadas no banco."
        },
        {
            term: "Ignorados",
            text: "Arquivos que não são planilhas de SSA reconhecidas, por exemplo com cabeçalho diferente. Nada foi gravado."
        },
        {
            term: "Rejeitados",
            text: "Planilhas não gravadas porque a importação foi desfeita por erro em outro arquivo, ou porque o arquivo não pode ser usado. Podem ser importadas de novo."
        },
        {
            term: "Falharam",
            text: "Planilhas com erro de leitura ou de gravação."
        },
        {
            term: "Pendentes",
            text: "Planilhas deixadas para a próxima importação, por exemplo porque mudaram durante a leitura."
        },
        {
            term: "Linhas lidas",
            text: "Linhas de dados lidas nas planilhas, incluindo as descartadas."
        },
        {
            term: "Linhas descartadas sem número válido",
            text: "Linhas com número de SSA inválido. Não foram gravadas."
        },
        {
            term: "SSAs sem descrição / SSAs sem data de cadastro",
            text: "SSAs gravadas normalmente, mas com esse campo vazio na planilha."
        },
        {
            term: "Linhas puladas",
            text: "Linhas sem número de SSA, como continuações de reprogramação, ou de abas não reconhecidas. Não foram gravadas."
        },
        {
            term: "Linhas duplicadas",
            text: "A mesma SSA apareceu mais de uma vez nesta importação. Vale a versão mais recente."
        },
        {
            term: "Conflitos",
            text: "Duas planilhas com a mesma data trouxeram dados diferentes para a mesma SSA. Foi mantida a versão mais completa; os casos ficam no log."
        },
        {
            term: "SSAs abertas mais novas que STE/SCA",
            text: "A planilha traz como aberta uma SSA que o banco já tem como finalizada (STE) ou cancelada (SCA), com data posterior. A SSA continua finalizada ou cancelada e a situação aberta é ignorada. Em geral indica planilha antiga ou com data errada; as SSAs e os arquivos aparecem em Erros e avisos (quando são muitas, as demais ficam no log)."
        },
        {
            term: "Arquivos consolidados",
            text: "Planilhas movidas para a pasta de processadas depois da importação."
        },
        {
            term: "Arquivos preservados",
            text: "Arquivos mantidos na pasta de entrada para a próxima importação, por exemplo após um cancelamento."
        },
        {
            term: "Total de SSAs",
            text: "Linhas válidas de SSA lidas nas planilhas desta importação. Uma SSA repetida em mais de uma planilha conta mais de uma vez."
        },
        {
            term: "SSAs no banco antes / SSAs no banco depois",
            text: "Quantidade de SSAs no banco no início e no fim da importação."
        },
        {
            term: "Derivações ativas",
            text: "Importação só de planilhas de derivadas: relações entre SSAs ativas no banco depois dela."
        },
        {
            term: "Tempo total",
            text: "Duração da importação inteira."
        }
    ]
    property rect availableGeometry
    property bool geometryInitialized: false
    property int maxLogLines: 4000
    property int logTrimBatch: 500
    // Tempo, size and modification time stay in the exported report only.
    readonly property var columnTitles: ["Status", "Arquivo", "Novas", "Atualizadas", "Verificadas", "Sem alteração"]
    readonly property var columnKeys: ["status", "fileName", "inserted", "updated", "verified", "unchanged"]
    // Every text of the Status column (fileReportRow, WorkflowCommandViewModel.cpp). The column is
    // as wide as the widest of them and its title, so its width never follows the rows and none
    // is cut while columnWidth() does not scale the fixed columns down (a narrow window).
    readonly property var statusTexts: ["OK", "Ignorado", "Erro"]
    readonly property var columnSizes: {
        // advanceWidth() is a call and registers no dependency: reading the font redoes the sizes
        // when the font size option changes with the window alive.
        void reportMetrics.font;
        return columnTitles.map((title, index) => index === 1 ? 0 : root.widestText(index === 0 ? root.statusTexts.concat([title]) : [title]) + Theme.gap * 3);
    }
    readonly property real fixedColumnsWidth: columnSizes.reduce((total, value) => total + value, 0)
    signal copyTextRequested(string text)
    function widestText(texts) {
        return Math.ceil(Math.max(...texts.map(text => reportMetrics.advanceWidth(text))));
    }
    function reportText() {
        const summary = root.summaryRows.map(row => row.label + ": " + row.value).join("\n");
        return root.title + "\n\nResumo\n" + summary + "\n\nRelatório por arquivo\n" + root.workflowViewModel.fileReportText + "\n\nErros e avisos\n" + root.issueRows.join("\n") + "\n\nLog completo\n" + root.fullOutput.join("\n") + "\n" + root.fullErrors.join("\n") + "\n";
    }
    // The filename owns the remaining space; numeric columns share header metrics.
    function columnWidth(index, viewWidth) {
        const scale = Math.min(1, viewWidth * root.fixedColumnsMaxWidthRatio / root.fixedColumnsWidth);
        return index === 1 ? viewWidth - root.fixedColumnsWidth * scale : root.columnSizes[index] * scale;
    }
    function visibleText(value) {
        return String(value).replace(/\|/g, " ");
    }
    modality: Qt.NonModal
    // Not a transient of the main window: a transient stays above its owner, and during an import
    // the main window could not come in front (owner 2026-12-16: "deveria permitir o uso normal").
    // It opens centered on centerWindow instead, as AnalyticsWindow does without an owner.
    transientParent: null
    property Window centerWindow: null
    flags: Qt.Window | Qt.WindowTitleHint | Qt.WindowSystemMenuHint | Qt.WindowMinMaxButtonsHint | Qt.WindowCloseButtonHint
    minimumWidth: Math.min(640, availableGeometry.width)
    minimumHeight: Math.min(480, availableGeometry.height)
    color: Theme.panelRaised
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontSizeBody // the texts with no size of their own
    title: (terminal ? terminalLabel : operationLabel) + (totalFiles > 0 ? " - " + currentFile + "/" + totalFiles : "")
    FontMetrics {
        id: reportMetrics
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeLabel
        font.bold: true
    }
    function resolveWindowGeometry() {
        const available = root.workflowViewModel.availableWindowGeometry(root);
        if (available.width <= 0 || available.height <= 0)
            return false;
        const targetWidth = Math.min(root.geometryInitialized ? root.width : 1120, available.width);
        const targetHeight = Math.min(root.geometryInitialized ? root.height : 700, available.height);
        const owner = root.centerWindow;
        const centerX = owner ? owner.x + owner.width / 2 : available.x + available.width / 2;
        const centerY = owner ? owner.y + owner.height / 2 : available.y + available.height / 2;
        const targetX = root.geometryInitialized ? root.x : centerX - targetWidth / 2;
        const targetY = root.geometryInitialized ? root.y : centerY - targetHeight / 2;
        root.availableGeometry = available;
        root.width = targetWidth;
        root.height = targetHeight;
        root.x = Math.max(available.x, Math.min(targetX, available.x + available.width - root.width));
        root.y = Math.max(available.y, Math.min(targetY, available.y + available.height - root.height));
        root.geometryInitialized = true;
        return true;
    }
    function open() {
        // Without a transient parent the window would open on the primary screen; it belongs on
        // the screen of the window it centers on (review 2026-12-16).
        if (root.centerWindow !== null && !root.geometryInitialized)
            root.screen = root.centerWindow.screen;
        if (!resolveWindowGeometry())
            return;
        show();
        raise();
        requestActivate();
        Qt.callLater(root.resolveWindowGeometry);
    }
    onScreenChanged: if (root.geometryInitialized)
        root.resolveWindowGeometry()
    Connections {
        target: root.screen
        function onDesktopGeometryChanged() {
            if (root.geometryInitialized)
                root.resolveWindowGeometry();
        }
    }
    onClosing: function (close) {
        close.accepted = false;
        hide();
    }
    function appendOutput(rawLine) {
        if (rawLine.length === 0)
            return;
        const lines = rawLine.replace(/\r\n?|[\u2028\u2029]/g, "\n").split("\n");
        for (const line of lines)
            outputModel.append({
                lineText: root.visibleText(line)
            });
        if (outputModel.count > root.maxLogLines + root.logTrimBatch)
            outputModel.remove(0, outputModel.count - root.maxLogLines);
        Qt.callLater(() => outputView.positionViewAtEnd());
    }
    function beginSession(label) {
        operationLabel = label;
        statusText = label;
        currentFileName = "";
        currentFile = 0;
        totalFiles = 0;
        percentage = 0;
        cancelRequested = false;
        terminal = false;
        terminalLabel = "";
        outputModel.clear();
        reportFeedback = "";
        fullOutput = [];
        hasOutput = false;
        fullErrors = [];
        logExpanded = true;
        helpVisible = false;
        open();
    }
    header: RowLayout {
        spacing: Theme.gap
        Label {
            objectName: "workflowProgressTitle"
            Layout.fillWidth: true
            textFormat: Text.PlainText
            text: root.visibleText(root.title)
            color: Theme.text
            font.bold: true
            font.pixelSize: Theme.fontSizeTitle
            padding: Theme.spacingLg
            bottomPadding: Theme.gap
            elide: Text.ElideRight
        }
        ActionButton {
            objectName: "workflowProgressCopyButton"
            Layout.topMargin: Theme.gap
            text: "Copiar"
            implicitWidth: Math.max(root.headerButtonWidth, Math.ceil(implicitContentWidth + leftPadding + rightPadding))
            implicitHeight: Math.max(28, Theme.controlHeight - Theme.gap)
            Layout.maximumWidth: implicitWidth
            Layout.maximumHeight: implicitHeight
            enabled: root.hasOutput || root.terminal
            onClicked: root.copyTextRequested(root.reportText())
        }
        ActionButton {
            objectName: "workflowProgressExportButton"
            Layout.topMargin: Theme.gap
            text: "Exportar"
            implicitWidth: Math.max(root.headerButtonWidth, Math.ceil(implicitContentWidth + leftPadding + rightPadding))
            implicitHeight: Math.max(28, Theme.controlHeight - Theme.gap)
            Layout.maximumWidth: implicitWidth
            Layout.maximumHeight: implicitHeight
            enabled: root.hasOutput || root.terminal
            onClicked: {
                reportSaveDialog.selectedFile = root.workflowViewModel.suggestedReportUrl;
                reportSaveDialog.open();
            }
        }
        ActionButton {
            objectName: "workflowProgressHelpButton"
            Layout.rightMargin: Theme.spacingLg
            Layout.topMargin: Theme.gap
            text: root.helpVisible ? "Voltar" : "Ajuda"
            implicitWidth: Math.max(root.headerButtonWidth, Math.ceil(implicitContentWidth + leftPadding + rightPadding))
            implicitHeight: Math.max(28, Theme.controlHeight - Theme.gap)
            Layout.maximumWidth: implicitWidth
            Layout.maximumHeight: implicitHeight
            enabled: root.terminal
            onClicked: root.helpVisible = !root.helpVisible
        }
    }
    FileDialog {
        id: reportSaveDialog
        objectName: "workflowProgressSaveDialog"
        title: "Exportar relatório"
        fileMode: FileDialog.SaveFile
        defaultSuffix: "txt"
        nameFilters: ["Texto (*.txt)"]
        selectedFile: root.workflowViewModel.suggestedReportUrl
        // Written on a worker; onReportSaved below shows the result.
        onAccepted: root.workflowViewModel.saveReport(selectedFile, root.reportText())
    }
    ColumnLayout {
        id: mainColumn
        anchors.fill: parent
        anchors.margins: Theme.spacingLg
        spacing: Theme.gap
        Label {
            objectName: "workflowProgressStatus"
            visible: !root.terminal || root.reportFeedback.length > 0
            Layout.fillWidth: true
            textFormat: Text.PlainText
            text: root.visibleText(root.reportFeedback.length > 0 ? root.reportFeedback : root.terminal ? root.terminalLabel : root.statusText)
            color: Theme.text
            font.pixelSize: Theme.fontSizeBody
            elide: Text.ElideRight
        }
        Label {
            objectName: "workflowProgressFile"
            Layout.fillWidth: true
            textFormat: Text.PlainText
            text: root.visibleText(root.currentFileName)
            color: Theme.mutedText
            font.pixelSize: Theme.fontSizeLabel
            elide: Text.ElideMiddle
            visible: !root.terminal && text.length > 0
        }
        WorkflowProgressBar {
            objectName: "workflowProgressBar"
            Layout.fillWidth: true
            value: root.percentage
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            // The help and the log of a finished run show in here too, also with nothing to report.
            visible: root.terminal && (root.fileRows.length > 0 || root.summaryRows.length > 0 || root.issueRows.length > 0 || root.helpVisible || root.logExpanded)
            spacing: Theme.gap * 2
            Rectangle {
                visible: root.summaryRows.length > 0
                Layout.preferredWidth: Math.min(260, root.width * 0.24)
                Layout.fillHeight: true
                color: Theme.panel
                border.color: Theme.borderSoft
                radius: Theme.radius
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: Theme.gap
                    spacing: Theme.gap
                    Label {
                        text: "Resumo"
                        color: Theme.text
                        font.bold: true
                        font.pixelSize: Theme.fontSizeTitle
                    }
                    ListView {
                        id: summaryView
                        objectName: "workflowProgressSummary"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        model: root.detailSummaryRows
                        clip: true
                        reuseItems: true
                        boundsBehavior: Flickable.StopAtBounds
                        ScrollBar.vertical: ScrollBar {}
                        delegate: RowLayout {
                            id: summaryRow
                            required property var modelData
                            width: summaryView.width - Theme.gap
                            height: Math.max(Theme.controlHeight - Theme.gap, summaryLabel.implicitHeight + Theme.gap)
                            spacing: Theme.gap
                            Label {
                                id: summaryLabel
                                Layout.fillWidth: true
                                textFormat: Text.PlainText
                                text: root.visibleText(summaryRow.modelData.label)
                                color: Theme.mutedText
                                font.pixelSize: Theme.fontSizeLabel
                                wrapMode: Text.WordWrap
                            }
                            Label {
                                textFormat: Text.PlainText
                                text: root.visibleText(summaryRow.modelData.value)
                                color: Theme.text
                                font.bold: true
                                font.pixelSize: Theme.fontSizeLabel
                                horizontalAlignment: Text.AlignRight
                            }
                        }
                    }
                    // The key facts stay at the bottom of the panel, below a separator.
                    Rectangle {
                        objectName: "workflowProgressKeySeparator"
                        visible: root.keySummaryRows.length > 0
                        Layout.fillWidth: true
                        implicitHeight: 1
                        color: Theme.border
                    }
                    Repeater {
                        model: root.keySummaryRows
                        delegate: RowLayout {
                            id: keyRow
                            required property var modelData
                            objectName: "workflowProgressKeyRow"
                            Layout.fillWidth: true
                            Layout.rightMargin: Theme.gap
                            spacing: Theme.gap
                            Label {
                                Layout.fillWidth: true
                                textFormat: Text.PlainText
                                text: root.visibleText(keyRow.modelData.label)
                                color: Theme.text
                                font.pixelSize: Theme.fontSizeLabel
                                wrapMode: Text.WordWrap
                            }
                            Label {
                                textFormat: Text.PlainText
                                text: root.visibleText(keyRow.modelData.value)
                                color: Theme.text
                                font.bold: true
                                font.pixelSize: Theme.fontSizeBody
                                horizontalAlignment: Text.AlignRight
                            }
                        }
                    }
                }
            }
            ColumnLayout {
                id: rightColumn
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: Theme.gap
                Label {
                    visible: root.helpVisible || root.fileRows.length > 0 || root.logExpanded
                    text: root.helpVisible ? "O que significa cada campo" : root.logExpanded ? "Log da execução" : "Relatório por arquivo"
                    color: Theme.text
                    font.bold: true
                    font.pixelSize: Theme.fontSizeTitle
                }
                ListView {
                    id: helpView
                    objectName: "workflowProgressHelp"
                    visible: root.helpVisible
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    model: root.helpRows
                    clip: true
                    spacing: Theme.gap
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar {}
                    delegate: ColumnLayout {
                        id: helpRow
                        required property var modelData
                        width: helpView.width - Theme.gap * 2
                        spacing: 2
                        Label {
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
                            text: helpRow.modelData.term
                            color: Theme.text
                            font.bold: true
                            font.pixelSize: Theme.fontSizeLabel
                            wrapMode: Text.WordWrap
                        }
                        Label {
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
                            text: helpRow.modelData.text
                            color: Theme.mutedText
                            font.pixelSize: Theme.fontSizeLabel
                            wrapMode: Text.WordWrap
                        }
                    }
                }
                Rectangle {
                    visible: !root.logExpanded && !root.helpVisible
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    color: Theme.panel
                    border.color: Theme.borderSoft
                    clip: true
                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: Theme.listFrameInset
                        spacing: 0
                        Rectangle {
                            objectName: "workflowProgressTableHeader"
                            Layout.fillWidth: true
                            implicitHeight: Theme.controlHeight
                            color: Theme.tableHeader
                            Row {
                                anchors.fill: parent
                                Repeater {
                                    model: root.columnTitles
                                    delegate: Label {
                                        required property int index
                                        required property string modelData
                                        width: root.columnWidth(index, tableView.rowWidth)
                                        height: Theme.controlHeight
                                        text: modelData
                                        color: Theme.text
                                        font.bold: true
                                        font.pixelSize: Theme.fontSizeLabel
                                        leftPadding: Theme.gap
                                        rightPadding: Theme.gap
                                        horizontalAlignment: index < 2 ? Text.AlignLeft : Text.AlignRight
                                        verticalAlignment: Text.AlignVCenter
                                        elide: Text.ElideRight
                                    }
                                }
                            }
                            Rectangle {
                                anchors.bottom: parent.bottom
                                width: parent.width
                                height: 1
                                color: Theme.border
                            }
                        }
                        ListView {
                            id: tableView
                            objectName: "workflowProgressTable"
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            implicitWidth: 0
                            contentWidth: width
                            model: root.fileRows
                            clip: true
                            reuseItems: true
                            boundsBehavior: Flickable.StopAtBounds
                            flickableDirection: Flickable.VerticalFlick
                            // Rows and header leave room for the scrollbar so it never covers a column.
                            readonly property real rowWidth: width - (tableScrollBar.policy === ScrollBar.AlwaysOn ? tableScrollBar.width : 0)
                            ScrollBar.vertical: ScrollBar {
                                id: tableScrollBar
                                objectName: "workflowProgressTableScrollBar"
                                policy: tableView.contentHeight > tableView.height ? ScrollBar.AlwaysOn : ScrollBar.AsNeeded
                                // P206: a bar that stops being needed leaves at once; the 0.65 s fade of
                                // the style covered the numbers of the last column.
                                visible: policy === ScrollBar.AlwaysOn
                            }
                            delegate: Rectangle {
                                id: fileRow
                                objectName: "workflowReportRow"
                                required property var modelData
                                required property int index
                                readonly property var rowData: modelData
                                readonly property bool derivadas: rowData.inserted === "-"
                                width: tableView.rowWidth
                                height: Math.max(Theme.controlHeight, derivadasDetail.visible ? derivadasDetail.implicitHeight : 0)
                                color: index % 2 === 0 ? Theme.panel : Theme.rowAlt
                                Row {
                                    anchors.fill: parent
                                    Repeater {
                                        model: fileRow.derivadas ? root.columnKeys.slice(0, 2) : root.columnKeys
                                        delegate: Label {
                                            id: cell
                                            required property int index
                                            required property string modelData
                                            objectName: index === 0 ? "workflowReportStatus" : index === 1 ? "workflowReportFileName" : "workflowReportCounter"
                                            width: root.columnWidth(index, tableView.rowWidth)
                                            height: fileRow.height
                                            textFormat: Text.PlainText
                                            text: root.visibleText(fileRow.rowData[modelData])
                                            color: Theme.text
                                            font.bold: index === 0 && fileRow.rowData.status === "Erro"
                                            font.pixelSize: Theme.fontSizeLabel
                                            leftPadding: Theme.gap
                                            rightPadding: Theme.gap
                                            horizontalAlignment: index < 2 ? Text.AlignLeft : Text.AlignRight
                                            verticalAlignment: Text.AlignVCenter
                                            elide: index === 1 ? Text.ElideMiddle : Text.ElideRight
                                        }
                                    }
                                    Label {
                                        id: derivadasDetail
                                        objectName: "workflowReportDerivadasDetail"
                                        visible: fileRow.derivadas
                                        width: tableView.rowWidth - root.columnWidth(0, tableView.rowWidth) - root.columnWidth(1, tableView.rowWidth)
                                        height: fileRow.height
                                        text: root.visibleText(fileRow.rowData.detail)
                                        textFormat: Text.PlainText
                                        color: Theme.text
                                        font.pixelSize: Theme.fontSizeLabel
                                        leftPadding: Theme.gap
                                        rightPadding: Theme.gap
                                        verticalAlignment: Text.AlignVCenter
                                        wrapMode: Text.Wrap
                                    }
                                }
                                HoverHandler {
                                    id: rowHover
                                }
                                ToolTip.visible: rowHover.hovered
                                ToolTip.text: root.visibleText(fileRow.rowData.fileName + (fileRow.rowData.detail.length > 0 ? "\n" + fileRow.rowData.detail : ""))
                                ToolTip.delay: Theme.toolTipDelayMs
                                Accessible.role: Accessible.Row
                                Accessible.name: root.visibleText(fileRow.rowData.fileName + " " + fileRow.rowData.status)
                            }
                        }
                    }
                }
                Label {
                    objectName: "workflowProgressErrorLabel"
                    text: "Erros e avisos"
                    color: Theme.text
                    font.bold: true
                    font.pixelSize: Theme.fontSizeLabel
                    visible: root.issueRows.length > 0 && !root.logExpanded && !root.helpVisible
                }
                ListView {
                    id: issuesView
                    objectName: "workflowProgressErrors"
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(contentHeight, root.height * root.issuesMaxHeightRatio)
                    visible: root.issueRows.length > 0 && !root.logExpanded && !root.helpVisible
                    // P144: no rows while hidden. During a run the list is hidden (the log is
                    // open) and each warning line replaces the whole array, with no cap.
                    model: issuesView.visible ? root.issueRows : []
                    clip: true
                    reuseItems: true
                    boundsBehavior: Flickable.StopAtBounds
                    // The bar stays in sight while lines are below the fold (P204: the line that
                    // names an SSA comes last).
                    ScrollBar.vertical: ScrollBar {
                        objectName: "workflowProgressIssuesScrollBar"
                        policy: issuesView.contentHeight > issuesView.height ? ScrollBar.AlwaysOn : ScrollBar.AsNeeded
                        visible: policy === ScrollBar.AlwaysOn
                    }
                    delegate: TextEdit {
                        required property string modelData
                        objectName: "workflowProgressIssueLine"
                        width: issuesView.width - Theme.gap
                        height: implicitHeight + Theme.gap
                        readOnly: true
                        selectByMouse: true
                        textFormat: TextEdit.PlainText
                        text: root.visibleText(modelData)
                        color: Theme.text
                        selectedTextColor: Theme.accentText
                        selectionColor: Theme.accent
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeLabel
                        wrapMode: TextEdit.Wrap
                    }
                }
            }
        }
        ActionButton {
            objectName: "workflowProgressLogToggle"
            text: (root.logExpanded ? "Ocultar log" : "Mostrar log") + " (" + outputModel.count + " linhas)"
            secondary: true
            implicitHeight: Math.max(28, Theme.controlHeight - Theme.gap)
            onClicked: {
                root.helpVisible = false;
                root.logExpanded = !root.logExpanded;
            }
        }
        ListView {
            id: outputView
            objectName: "workflowProgressOutput"
            // Finished runs show the log in the report area, next to the summary.
            parent: root.terminal ? rightColumn : mainColumn
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredHeight: root.logPreferredHeight
            visible: root.logExpanded && !root.helpVisible
            model: ListModel {
                id: outputModel
            }
            clip: true
            reuseItems: true
            contentWidth: width
            boundsBehavior: Flickable.StopAtBounds
            flickableDirection: Flickable.VerticalFlick
            ScrollBar.vertical: ScrollBar {
                objectName: "workflowProgressOutputScrollBar"
                policy: outputView.contentHeight > outputView.height ? ScrollBar.AlwaysOn : ScrollBar.AsNeeded
                visible: policy === ScrollBar.AlwaysOn
            }
            delegate: TextEdit {
                required property string lineText
                objectName: "workflowProgressLogLine"
                width: outputView.width - Theme.gap * 2
                height: Math.max(Theme.controlHeight - Theme.gap, implicitHeight)
                readOnly: true
                selectByMouse: true
                textFormat: TextEdit.PlainText
                text: lineText
                color: Theme.mutedText
                selectedTextColor: Theme.accentText
                selectionColor: Theme.accent
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeLabel
                wrapMode: TextEdit.Wrap
                verticalAlignment: TextEdit.AlignVCenter
            }
        }
    }
    footer: Item {
        implicitHeight: cancelButton.implicitHeight + Theme.spacingLg
        // P155: hidden Text lays the label out as the button draws it; TextMetrics measured short.
        Text {
            id: cancelRequestedLabel
            visible: false
            textFormat: Text.PlainText
            font: cancelButton.font
            text: root.cancelRequestedText
        }
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: Theme.spacingLg
            anchors.rightMargin: Theme.spacingLg
            spacing: Theme.gap
            ActionButton {
                id: cancelButton
                objectName: "workflowProgressCancelButton"
                text: root.cancelRequested ? root.cancelRequestedText : "Cancelar"
                enabled: !root.terminal && !root.cancelRequested && root.workflowViewModel.canCancel
                visible: !root.terminal
                implicitWidth: Math.max(root.cancelButtonWidth, Math.ceil(cancelRequestedLabel.implicitWidth) + leftPadding + rightPadding)
                onClicked: {
                    if (root.terminal || root.cancelRequested)
                        return;
                    root.cancelRequested = true;
                    root.statusText = root.cancelRequestedText;
                    root.workflowViewModel.cancel();
                }
            }
            Item {
                Layout.fillWidth: true
            }
            ActionButton {
                objectName: "workflowProgressCloseButton"
                text: "Fechar"
                implicitWidth: Math.max(root.closeButtonWidth, Math.ceil(implicitContentWidth + leftPadding + rightPadding))
                onClicked: root.close()
            }
        }
    }
    Connections {
        target: root.workflowViewModel
        function onReportSaved(succeeded) {
            root.reportFeedback = succeeded ? "Relatório salvo" : "Falha ao salvar o relatório";
        }
        function onProgressSessionStarted(operationLabel) {
            root.beginSession(operationLabel);
        }
        function onProgressChanged(percentage, status, currentFile, totalFiles, fileName) {
            root.percentage = percentage;
            root.currentFile = currentFile;
            root.totalFiles = totalFiles;
            root.currentFileName = fileName;
            if (!root.cancelRequested)
                root.statusText = status;
        }
        function onProgressOutputLine(line) {
            root.fullOutput.push(line);
            root.hasOutput = true;
            root.appendOutput(line);
        }
        function onProgressErrorLine(line) {
            root.fullErrors = root.fullErrors.concat(line);
            root.appendOutput(line);
        }
        function onProgressSessionFinished(succeeded, canceled, title, message) {
            root.terminal = true;
            root.terminalLabel = title;
            root.percentage = succeeded ? 100 : root.percentage;
            root.statusText = message;
            root.reportFeedback = "";
            root.logExpanded = false;
        }
    }
}
