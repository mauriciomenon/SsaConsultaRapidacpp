// Importar planilhas tab of Preferencias: how the spreadsheet import reads and writes, each value
// with its default beside it (owner 2026-12-03, A31).
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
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

    component SettingsLabel: Label {
        color: Theme.text
        font.bold: true
        font.pixelSize: Theme.fontSizeLabel
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.cardPadding
        spacing: Theme.cardGap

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
                    Layout.preferredWidth: 120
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
                    Layout.preferredWidth: 120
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

        // Keeps the default buttons at the bottom of the card.
        Item {
            Layout.fillHeight: true
        }
    }
}
