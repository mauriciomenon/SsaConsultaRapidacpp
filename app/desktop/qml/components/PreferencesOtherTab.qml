// Outros tab of Preferencias (owner 2026-12-09: "Importar planilhas" and "Padroes globais";
// owner 2026-12-17/18, P191: "Resolucao de problemas"). The import part: how the spreadsheet
// import reads and writes, each value with its default beside it (owner 2026-12-03, A31). The
// global defaults (owner 2026-12-03, A33, A34): every option back to the default of the program
// after a confirmation, or the options read from a file; the view model copies the current file
// before it writes. Troubleshooting: replace SAM relation report with preview, full reimport,
// database compaction and write-lock check.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import SsaConsultaRapida

Rectangle {
    id: root
    objectName: "preferencesOtherTab"
    required property var viewModel
    property var pendingReplacementFiles: []
    // The questions of this tab live with the window, not with the tab: another tab may be in front
    // when the answer of a preview comes.
    readonly property bool windowShown: root.Window.window !== null && root.Window.window.visible
    readonly property int troubleshootingColumns: 2
    readonly property int separatorThickness: 1
    // N11: each default in the format of its own box ("1.000" with the Portuguese locale), as the
    // box shows the value; "1000" beside "1.000" read as two numbers.
    readonly property string rowsPerChunkDefault: rowsPerChunkInput.textFromValue(1000, rowsPerChunkInput.locale)
    readonly property string busyWaitDefault: busyWaitInput.textFromValue(3000, busyWaitInput.locale)
    readonly property string rowsPerChunkHelp: "Linhas da planilha lidas de cada vez. Mais linhas: menos pausas e mais memória. Menos linhas: menos memória. Padrão: " + root.rowsPerChunkDefault + "."
    readonly property string busyWaitHelp: "Quanto a importação espera quando o banco está ocupado por outro programa. Padrão: " + root.busyWaitDefault + " ms."
    // Owner 2026-12-09: buttons of the global defaults row share one width, the widest
    // implicitWidth of the group.
    readonly property int globalButtonWidth: Math.ceil(Math.max(restoreEverythingButton.implicitWidth, importFromButton.implicitWidth))
    // Owner 2026-12-17/18 (P191): troubleshooting buttons share one width in a 2x2 grid so all
    // labels stay single-line and untruncated across all font sizes.
    readonly property int troubleshootingButtonWidth: Math.ceil(Math.max(replaceDerivationsButton.implicitWidth, rescanFullButton.implicitWidth, compactDatabaseButton.implicitWidth, checkWriteLockButton.implicitWidth))

    color: Theme.surface
    border.color: Theme.border
    radius: Theme.radius

    function requestDerivationsReplacementPreview(files) {
        if (!files || files.length === 0)
            return;
        const selected = [];
        for (let index = 0; index < files.length; ++index)
            selected.push(files[index]);
        root.pendingReplacementFiles = selected;
        root.viewModel.actions.workflows.previewReplaceDerivations(selected);
    }

    onWindowShownChanged: {
        if (root.windowShown)
            return;
        root.pendingReplacementFiles = [];
        // As in RestoreListConfirm: closing the window answers "Cancelar".
        restoreConfirm.close();
    }

    Connections {
        target: root.viewModel.actions.workflows

        function onDerivationsReplacementPreviewed(kept, added, removed, removedSample, reportsRetired, removedByType) {
            if (!root.windowShown || root.pendingReplacementFiles.length === 0)
                return;
            // Through root: Connections is not an item, so its own Overlay.overlay is null (2026-12-26:
            // the dialog took the button as its host and opened 200 x 200 with its content outside).
            replaceDerivationsConfirm.openPreview(root.Overlay.overlay, replaceDerivationsButton, kept, added, removed, removedSample, reportsRetired, removedByType);
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.cardPadding
        spacing: Theme.cardGap

        SettingsPartTitle {
            objectName: "preferencesImportTitle"
            text: "Importar planilhas"
        }

        GridLayout {
            columns: 2
            columnSpacing: Theme.gap
            rowSpacing: Theme.gap

            SettingsLabel {
                text: "Linhas por lote"
                ToolTip.visible: rowsPerChunkLabelHover.hovered
                ToolTip.text: root.rowsPerChunkHelp
                ToolTip.delay: Theme.toolTipDelayMs

                HoverHandler {
                    id: rowsPerChunkLabelHover
                }
            }
            RowLayout {
                spacing: Theme.gap

                AppSpinBox {
                    id: rowsPerChunkInput
                    objectName: "preferencesImportRowsPerChunk"
                    from: 1
                    to: 1000
                    modelValue: root.viewModel.actions.workflows.importRowsPerChunk
                    stepSize: 1
                    Layout.preferredWidth: Theme.settingsNumberWidth
                    ToolTip.visible: hovered
                    ToolTip.text: root.rowsPerChunkHelp
                    ToolTip.delay: Theme.toolTipDelayMs
                    onValueModified: root.viewModel.actions.workflows.importRowsPerChunk = value
                }
                // Owner 2026-12-09: keep the same font family and body size as the option labels.
                SettingsLabel {
                    objectName: "preferencesImportRowsPerChunkDefault"
                    text: "Padrão: " + root.rowsPerChunkDefault
                    color: Theme.mutedText
                }
            }

            SettingsLabel {
                text: "Espera SQLite (ms)"
                ToolTip.visible: busyWaitLabelHover.hovered
                ToolTip.text: root.busyWaitHelp
                ToolTip.delay: Theme.toolTipDelayMs

                HoverHandler {
                    id: busyWaitLabelHover
                }
            }
            RowLayout {
                spacing: Theme.gap

                AppSpinBox {
                    id: busyWaitInput
                    objectName: "preferencesImportBusyWait"
                    from: 0
                    to: 3000
                    modelValue: root.viewModel.actions.workflows.importSqliteBusyWaitMs
                    stepSize: 5
                    Layout.preferredWidth: Theme.settingsNumberWidth
                    ToolTip.visible: hovered
                    ToolTip.text: root.busyWaitHelp
                    ToolTip.delay: Theme.toolTipDelayMs
                    onValueModified: root.viewModel.actions.workflows.importSqliteBusyWaitMs = value
                }
                // Owner 2026-12-09: keep the same font family and body size as the option labels.
                SettingsLabel {
                    objectName: "preferencesImportBusyWaitDefault"
                    text: "Padrão: " + root.busyWaitDefault
                    color: Theme.mutedText
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: Theme.borderSoft
        }

        SettingsPartTitle {
            objectName: "preferencesGlobalDefaultsTitle"
            text: "Padrões globais"
        }

        RowLayout {
            spacing: Theme.gap

            // Owner 2026-12-09: the red sentence that stood above the buttons is the tip of
            // "Restaurar tudo..." now ("texto que deveriam estar em tooltip").
            ActionButton {
                id: restoreEverythingButton
                objectName: "preferencesRestoreEverything"
                Layout.preferredWidth: root.globalButtonWidth
                Layout.minimumWidth: root.globalButtonWidth
                text: "Restaurar tudo..."
                danger: true
                ToolTip.visible: hovered
                ToolTip.text: "Volta todas as opções ao padrão do programa. Antes, o arquivo atual é copiado. Filtros salvos e Atualização do SAM não mudam."
                ToolTip.delay: Theme.toolTipDelayMs
                onClicked: Theme.openPopupAt(restoreConfirm, Overlay.overlay, restoreEverythingButton, 0, restoreEverythingButton.height)
            }
            ActionButton {
                id: importFromButton
                objectName: "preferencesImportFrom"
                Layout.preferredWidth: root.globalButtonWidth
                Layout.minimumWidth: root.globalButtonWidth
                text: "Recuperar de arquivo..."
                onClicked: importFromDialog.open()
            }
        }
        // The result shows in the footer of the window (design choice 2026-12-07, not asked to
        // the owner; the one-line footer message was kept by the owner on 2026-12-08, item 22).

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: root.separatorThickness
            color: Theme.borderSoft
        }

        SettingsPartTitle {
            objectName: "preferencesTroubleshootingTitle"
            text: "Resolução de problemas"
        }

        GridLayout {
            id: troubleshootingButtons
            objectName: "preferencesTroubleshootingButtons"
            columns: root.troubleshootingColumns
            columnSpacing: Theme.gap
            rowSpacing: Theme.gap

            ActionButton {
                id: replaceDerivationsButton
                objectName: "preferencesReplaceDerivations"
                Layout.preferredWidth: root.troubleshootingButtonWidth
                Layout.minimumWidth: root.troubleshootingButtonWidth
                text: "Substituir relações..."
                enabled: !root.viewModel.actions.workflows.running
                ToolTip.visible: hovered
                ToolTip.text: "Troca as relações do relatório de relações do SAM pelas do arquivo escolhido. Antes mostra o que sai."
                ToolTip.delay: Theme.toolTipDelayMs
                onClicked: replaceDerivationsFileDialog.open()
            }
            ActionButton {
                id: rescanFullButton
                objectName: "preferencesRescanFull"
                Layout.preferredWidth: root.troubleshootingButtonWidth
                Layout.minimumWidth: root.troubleshootingButtonWidth
                text: "Reimportar tudo..."
                enabled: !root.viewModel.actions.workflows.running
                ToolTip.visible: hovered
                ToolTip.text: rescanFullConfirmDialog.messageText
                ToolTip.delay: Theme.toolTipDelayMs
                onClicked: rescanFullConfirmDialog.open()
            }
            ActionButton {
                id: compactDatabaseButton
                objectName: "preferencesCompactDatabase"
                Layout.preferredWidth: root.troubleshootingButtonWidth
                Layout.minimumWidth: root.troubleshootingButtonWidth
                text: "Compactar banco..."
                enabled: !root.viewModel.actions.workflows.running
                ToolTip.visible: hovered
                ToolTip.text: compactDatabaseConfirmDialog.messageText
                ToolTip.delay: Theme.toolTipDelayMs
                onClicked: compactDatabaseConfirmDialog.open()
            }
            ActionButton {
                id: checkWriteLockButton
                objectName: "preferencesCheckWriteLock"
                Layout.preferredWidth: root.troubleshootingButtonWidth
                Layout.minimumWidth: root.troubleshootingButtonWidth
                text: "Verificar trava do banco"
                enabled: !root.viewModel.actions.workflows.running
                ToolTip.visible: hovered
                ToolTip.text: "Diz se outra gravação usa o banco agora e qual processo a faz. Uma trava deixada por um programa que fechou é liberada."
                ToolTip.delay: Theme.toolTipDelayMs
                onClicked: root.viewModel.actions.workflows.checkWriteLock()
            }
        }

        // Keeps all parts at the top of the card.
        Item {
            Layout.fillHeight: true
        }
    }

    // Opens under "Restaurar tudo...", kept inside the window.
    Dialog {
        id: restoreConfirm
        objectName: "preferencesRestoreConfirm"
        modal: true
        focus: true
        padding: Theme.cardPadding

        background: Rectangle {
            color: Theme.panelRaised
            border.color: Theme.border
            radius: Theme.radius
        }

        contentItem: ColumnLayout {
            spacing: Theme.cardGap

            Label {
                text: "Restaurar tudo?"
                color: Theme.text
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeLabel
            }

            RowLayout {
                id: restoreConfirmButtons
                // Owner 2026-12-09: buttons of the confirmation row share one width.
                readonly property int buttonWidth: Math.ceil(Math.max(restoreCancelButton.implicitWidth, restoreAcceptButton.implicitWidth))

                spacing: Theme.gap

                ActionButton {
                    id: restoreCancelButton
                    objectName: "preferencesRestoreCancel"
                    Layout.preferredWidth: restoreConfirmButtons.buttonWidth
                    Layout.minimumWidth: restoreConfirmButtons.buttonWidth
                    text: "Cancelar"
                    onClicked: restoreConfirm.close()
                }
                ActionButton {
                    id: restoreAcceptButton
                    objectName: "preferencesRestoreAccept"
                    Layout.preferredWidth: restoreConfirmButtons.buttonWidth
                    Layout.minimumWidth: restoreConfirmButtons.buttonWidth
                    text: "Restaurar"
                    danger: true
                    onClicked: {
                        root.viewModel.preferenceFlow.restoreEverything();
                        restoreConfirm.close();
                    }
                }
            }
        }
    }

    FileDialog {
        id: importFromDialog
        objectName: "preferencesImportFromFileDialog"
        title: "Recuperar de arquivo"
        fileMode: FileDialog.OpenFile
        nameFilters: ["JSON (*.json)"]

        onAccepted: root.viewModel.preferenceFlow.importFrom(importFromDialog.selectedFile)
    }

    ReplaceDerivationsConfirmDialog {
        id: replaceDerivationsConfirm
        objectName: "preferencesReplaceDerivationsConfirm"
        onAccepted: {
            const files = root.pendingReplacementFiles;
            root.pendingReplacementFiles = [];
            if (files.length > 0)
                root.viewModel.actions.workflows.replaceDerivations(files);
        }
        onRejected: root.pendingReplacementFiles = []
    }

    RescanFullConfirmDialog {
        id: rescanFullConfirmDialog
        objectName: "preferencesRescanFullConfirmDialog"
        acceptObjectName: "preferencesRescanFullConfirmAccept"
        cancelObjectName: "preferencesRescanFullConfirmCancel"
        onAccepted: root.viewModel.actions.workflows.rescanFull()
    }

    CompactDatabaseConfirmDialog {
        id: compactDatabaseConfirmDialog
        objectName: "preferencesCompactDatabaseConfirmDialog"
        acceptObjectName: "preferencesCompactDatabaseConfirmAccept"
        cancelObjectName: "preferencesCompactDatabaseConfirmCancel"
        onAccepted: root.viewModel.actions.workflows.compactDatabase()
    }

    FileDialog {
        id: replaceDerivationsFileDialog
        objectName: "preferencesReplaceDerivationsFileDialog"
        title: "Substituir relações"
        fileMode: FileDialog.OpenFiles
        nameFilters: ["Relatório de relações do SAM (SSAs Derivadas e Relacionadas*.xlsx)"]

        onAccepted: root.requestDerivationsReplacementPreview(replaceDerivationsFileDialog.selectedFiles)
    }
}
