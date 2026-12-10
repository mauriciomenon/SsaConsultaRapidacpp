pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

// SAM refresh options. Shared by the SAM dialog and the SAM tab of Preferencias; each field
// writes its preference when edited.
ColumnLayout {
    id: root

    required property var workflowViewModel
    // The least width of the name column: a page with other options above these (the SAM tab of
    // Preferencias) gives the width of its own names, so both columns of boxes line up.
    property real labelWidth: 0
    // The width the name column takes now: where the boxes begin, less the gap before them.
    readonly property real labelColumnWidth: intervalSpinBox.x - settingsGrid.columnSpacing

    spacing: Theme.gap

    component RowName: SettingsLabel {
        Layout.minimumWidth: root.labelWidth
    }

    // Owner 2026-12-09: the two sentences that stood above and below the options are a tip now
    // ("texto que deveriam estar em tooltip").
    AppCheckBox {
        objectName: "samRefreshEnabledCheck"
        text: "Habilitar atualização SAM"
        checked: root.workflowViewModel.samRefreshEnabled
        ToolTip.visible: hovered
        ToolTip.text: "Consulta REST por setor usando o coletor SAM local (projeto scrap_report). A atualização fica desabilitada por padrão e não armazena senha, token ou segredo."
        ToolTip.delay: 500
        onToggled: root.workflowViewModel.samRefreshEnabled = checked
    }
    AppCheckBox {
        text: "Executar automaticamente"
        enabled: root.workflowViewModel.samRefreshEnabled
        checked: root.workflowViewModel.samAutoRefreshEnabled
        onToggled: root.workflowViewModel.samAutoRefreshEnabled = checked
    }

    GridLayout {
        id: settingsGrid
        objectName: "samRefreshSettingsGrid"
        Layout.fillWidth: true
        columns: 2
        columnSpacing: Theme.gap
        rowSpacing: Theme.gap

        RowName {
            text: "Pasta do coletor SAM" // owner 2026-12-09 (was "Projeto scrap_report")
        }
        AppTextField {
            Layout.fillWidth: true
            text: root.workflowViewModel.samScrapReportRoot
            placeholderText: "/caminho/para/scrap_report"
            onEditingFinished: root.workflowViewModel.samScrapReportRoot = text
        }

        RowName {
            text: "Arquivo CA"
        }
        AppTextField {
            objectName: "samBaseUrlField"
            Layout.fillWidth: true
            text: root.workflowViewModel.samCaFile
            placeholderText: "/caminho/para/itaipu.pem"
            onEditingFinished: root.workflowViewModel.samCaFile = text
        }

        RowName {
            text: "URL base HTTPS"
        }
        AppTextField {
            Layout.fillWidth: true
            text: root.workflowViewModel.samBaseUrl
            placeholderText: "https://servidor/SAM/rest"
            onEditingFinished: root.workflowViewModel.samBaseUrl = text
        }

        RowName {
            text: "Setores executores"
        }
        AppTextField {
            Layout.fillWidth: true
            text: root.workflowViewModel.samExecutorSectors
            placeholderText: "IEE3,MEL4"
            onEditingFinished: root.workflowViewModel.samExecutorSectors = text
        }

        RowName {
            text: "Escopo"
        }
        // Owner 2026-12-09 (rule 20, agy and omp reviews): the scope is shown, never typed, so it
        // is plain text in the line of a box, not a box that looks like the editable ones.
        SettingsLabel {
            objectName: "samScopeValue"
            Layout.fillWidth: true
            Layout.minimumHeight: Theme.controlHeight
            verticalAlignment: Text.AlignVCenter
            text: root.workflowViewModel.samScope
            color: Theme.mutedText
            elide: Text.ElideRight
        }

        RowName {
            text: "Intervalo (minutos)"
        }
        AppSpinBox {
            id: intervalSpinBox
            objectName: "samIntervalSpinBox"
            from: 1
            to: 30000
            modelValue: root.workflowViewModel.samIntervalMinutes
            Layout.preferredWidth: Theme.settingsNumberWidth
            onValueModified: root.workflowViewModel.samIntervalMinutes = value
        }
    }
}
