// File and confirmation dialogs of the main window: load another database, export CSV, export
// and import filters, import XLSX and derivadas spreadsheets.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Dialogs
import SsaConsultaRapida

Item {
    id: root
    objectName: "fileWorkflowDialogs"
    required property var viewModel
    property var pendingDerivadasFiles: []

    function openExportResults() {
        Theme.openExportDialog(exportDialog, "ssas", "csv");
    }

    function openExportFilters() {
        Theme.openExportDialog(exportFiltersDialog, "filtros", "json");
    }

    function openImportFilters() {
        importFiltersDialog.open();
    }

    function openImportData() {
        importDataDialog.open();
    }

    function openImportDerivations() {
        derivadasDialog.open();
    }

    function openDatabase() {
        databaseDialog.open();
    }

    function requestDerivadasImport(files) {
        const requiresLegacyConverter = files.some(file => file.toString().toLowerCase().endsWith(".xls"));
        // An XLS still waiting for its answer gives way to the files chosen now.
        root.pendingDerivadasFiles = requiresLegacyConverter ? files : [];
        if (requiresLegacyConverter) {
            // The LibreOffice lookup runs on a worker; the dialog opens on its answer.
            root.viewModel.actions.workflows.checkLegacyDerivadasConverter();
            return;
        }
        root.viewModel.actions.workflows.importDerivations(files);
    }

    Connections {
        target: root.viewModel.actions.workflows

        function onLegacyDerivadasConverterChecked(available) {
            if (root.pendingDerivadasFiles.length === 0)
                return;
            if (!available) {
                root.pendingDerivadasFiles = [];
                legacyDerivadasUnavailableDialog.open();
                return;
            }
            legacyDerivadasPreflightDialog.open();
        }
    }

    Connections {
        target: root.viewModel.databaseSwitch

        function onErrorMessageChanged() {
            if (root.viewModel.databaseSwitch.errorMessage.length > 0)
                databaseErrorDialog.open();
        }
    }

    MessageDialog {
        id: databaseErrorDialog
        objectName: "databaseErrorDialog"
        title: "Não foi possível carregar o banco"
        text: root.viewModel.databaseSwitch.errorMessage
    }

    FileDialog {
        id: databaseDialog
        objectName: "databaseFileDialog"
        title: "Carregar outro banco"
        currentFolder: root.viewModel.databaseSwitch.currentFolder
        fileMode: FileDialog.OpenFile
        nameFilters: ["Banco SQLite (*.db *.sqlite *.sqlite3)", "Todos os arquivos (*)"]

        onAccepted: root.viewModel.databaseSwitch.openDatabase(databaseDialog.selectedFile)
    }

    FileDialog {
        id: exportDialog
        objectName: "exportResultsFileDialog"
        title: "Exportar CSV"
        fileMode: FileDialog.SaveFile
        nameFilters: ["CSV (*.csv)"]

        onAccepted: root.viewModel.actions.exports.exportFilteredList(exportDialog.selectedFile)
    }

    FileDialog {
        id: exportFiltersDialog
        objectName: "exportFiltersFileDialog"
        title: "Exportar filtros"
        fileMode: FileDialog.SaveFile
        nameFilters: ["JSON (*.json)"]

        onAccepted: root.viewModel.preferenceFlow.exportFilterPreset(exportFiltersDialog.selectedFile)
    }

    FileDialog {
        id: importFiltersDialog
        objectName: "importFiltersFileDialog"
        title: "Importar filtros"
        fileMode: FileDialog.OpenFile
        nameFilters: ["JSON (*.json)"]

        onAccepted: root.viewModel.preferenceFlow.importFilterPreset(importFiltersDialog.selectedFile)
    }

    FileDialog {
        id: importDataDialog
        objectName: "importDataFileDialog"
        title: "Importar XLSX externo"
        fileMode: FileDialog.OpenFiles
        nameFilters: ["Planilhas XLSX (*.xlsx)"]

        onAccepted: root.viewModel.actions.workflows.importExternalFiles(importDataDialog.selectedFiles)
    }

    FileDialog {
        id: derivadasDialog
        objectName: "derivadasFileDialog"
        title: "Importar derivadas"
        fileMode: FileDialog.OpenFiles
        nameFilters: ["Derivadas (*.csv *.txt *.tsv *.xlsx *.xlsm)", "XLS legado - requer LibreOffice (*.xls)"]

        onAccepted: root.requestDerivadasImport(derivadasDialog.selectedFiles)
    }

    MessageDialog {
        id: legacyDerivadasPreflightDialog
        objectName: "legacyDerivadasPreflightDialog"
        title: "Importar XLS legado"
        text: "A importação XLS legado requer LibreOffice instalado. Confirmar a conversão explícita?"
        buttons: MessageDialog.Ok | MessageDialog.Cancel

        onAccepted: {
            root.viewModel.actions.workflows.importDerivations(root.pendingDerivadasFiles);
            root.pendingDerivadasFiles = [];
        }
        onRejected: root.pendingDerivadasFiles = []
    }

    MessageDialog {
        id: legacyDerivadasUnavailableDialog
        objectName: "legacyDerivadasUnavailableDialog"
        title: "LibreOffice não encontrado"
        text: "A importação XLS legado não pode iniciar porque o executável LibreOffice soffice não foi encontrado."
        buttons: MessageDialog.Ok
    }
}
