// Outros tab of Preferencias (owner 2026-12-09: "Importar planilhas" and "Padroes globais" in one
// tab). The import part: how the spreadsheet import reads and writes, each value with its default
// beside it (owner 2026-12-03, A31). The global defaults (owner 2026-12-03, A33, A34): every option
// back to the default of the program after a confirmation, or the options read from a file; the
// view model copies the current file before it writes.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import SsaConsultaRapida

Rectangle {
    id: root
    required property var viewModel
    // N11: each default in the format of its own box ("1.000" with the Portuguese locale), as the
    // box shows the value; "1000" beside "1.000" read as two numbers.
    readonly property string rowsPerChunkDefault: rowsPerChunkInput.textFromValue(1000, rowsPerChunkInput.locale)
    readonly property string busyWaitDefault: busyWaitInput.textFromValue(3000, busyWaitInput.locale)
    readonly property string rowsPerChunkHelp: "Linhas da planilha lidas de cada vez. Mais linhas: menos pausas e mais memoria. Menos linhas: menos memoria. Padrao: " + root.rowsPerChunkDefault + "."
    readonly property string busyWaitHelp: "Quanto a importacao espera quando o banco esta ocupado por outro programa. Padrao: " + root.busyWaitDefault + " ms."

    color: Theme.surface
    border.color: Theme.border
    radius: Theme.radius

    // The name of a part of the tab, as in the SAM tab (PreferencesSamTab.qml).
    component PartName: SettingsLabel {
        color: Theme.mutedText
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.cardPadding
        spacing: Theme.cardGap

        PartName {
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
                ToolTip.delay: 500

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
                    ToolTip.delay: 500
                    onValueModified: root.viewModel.actions.workflows.importRowsPerChunk = value
                }
                Label {
                    objectName: "preferencesImportRowsPerChunkDefault"
                    text: "Padrao: " + root.rowsPerChunkDefault
                    color: Theme.mutedText
                    font.pixelSize: Theme.fontSizeBody
                }
            }

            SettingsLabel {
                text: "Espera SQLite (ms)"
                ToolTip.visible: busyWaitLabelHover.hovered
                ToolTip.text: root.busyWaitHelp
                ToolTip.delay: 500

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
                    ToolTip.delay: 500
                    onValueModified: root.viewModel.actions.workflows.importSqliteBusyWaitMs = value
                }
                Label {
                    objectName: "preferencesImportBusyWaitDefault"
                    text: "Padrao: " + root.busyWaitDefault
                    color: Theme.mutedText
                    font.pixelSize: Theme.fontSizeBody
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: Theme.borderSoft
        }

        PartName {
            text: "Padroes globais"
        }

        RowLayout {
            spacing: Theme.gap

            // Owner 2026-12-09: the red sentence that stood above the buttons is the tip of
            // "Restaurar tudo..." now ("texto que deveriam estar em tooltip").
            ActionButton {
                id: restoreEverythingButton
                objectName: "preferencesRestoreEverything"
                text: "Restaurar tudo..."
                danger: true
                ToolTip.visible: hovered
                ToolTip.text: "Volta todas as opcoes ao padrao do programa. Antes, o arquivo atual e copiado. Filtros salvos e Atualizacao do SAM nao mudam."
                ToolTip.delay: 500
                onClicked: Theme.openPopupAt(restoreConfirm, Overlay.overlay, restoreEverythingButton, 0, restoreEverythingButton.height)
            }
            ActionButton {
                objectName: "preferencesImportFrom"
                text: "Recuperar de arquivo..."
                onClicked: importFromDialog.open()
            }
        }
        // The result shows in the footer of the window (Claude choice 2026-12-07, not asked to
        // the owner; the one-line footer message was kept by the owner on 2026-12-08, item 22).

        // Keeps both parts at the top of the card.
        Item {
            Layout.fillHeight: true
        }
    }

    // Opens under "Restaurar tudo...", kept inside the window.
    Dialog {
        id: restoreConfirm
        objectName: "preferencesRestoreConfirm"
        modal: true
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
                font.pixelSize: Theme.fontSizeLabel
            }

            RowLayout {
                spacing: Theme.gap

                ActionButton {
                    objectName: "preferencesRestoreCancel"
                    text: "Cancelar"
                    onClicked: restoreConfirm.close()
                }
                ActionButton {
                    objectName: "preferencesRestoreAccept"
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
}
