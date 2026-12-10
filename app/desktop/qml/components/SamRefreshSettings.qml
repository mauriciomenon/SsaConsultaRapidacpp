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
    // The width of the two Nao/Sim boxes: the SAM tab of Preferencias gives the width of its
    // "Pagina" box (owner 2026-12-10, P158 e).
    property real choiceWidth: Theme.settingsNumberWidth
    // The width the name column takes now: where the boxes begin, less the gap before them.
    readonly property real labelColumnWidth: intervalRow.x - settingsGrid.columnSpacing
    readonly property var yesNoLabels: ["Não", "Sim"]

    spacing: Theme.gap

    component RowName: SettingsLabel {
        Layout.minimumWidth: root.labelWidth
    }

    // Owner 2026-12-10 (P158 e, E2): the two switches are Nao/Sim boxes in the grid, name left
    // and box right ("Viram caixas de selecao Nao/Sim, na grade").
    GridLayout {
        id: settingsGrid
        objectName: "samRefreshSettingsGrid"
        Layout.fillWidth: true
        columns: 2
        columnSpacing: Theme.gap
        rowSpacing: Theme.gap

        RowName {
            text: "Habilitar atualização SAM"
        }
        // Owner 2026-12-09: the two sentences that stood above and below the options are a tip
        // ("texto que deveriam estar em tooltip"); 2026-12-10 (P158 g, G1): without the internal
        // name of the collector.
        AppComboBox {
            objectName: "samRefreshEnabledCheck"
            Layout.preferredWidth: root.choiceWidth
            model: root.yesNoLabels
            currentIndex: root.workflowViewModel.samRefreshEnabled ? 1 : 0
            ToolTip.visible: hovered
            ToolTip.text: "Consulta REST por setor usando o coletor SAM local. A atualização fica desabilitada por padrão e não armazena senha, token ou segredo."
            ToolTip.delay: 500
            onActivated: index => root.workflowViewModel.samRefreshEnabled = index === 1
        }

        // Dimmed with its box while the refresh is off, as the check box text was.
        RowName {
            enabled: root.workflowViewModel.samRefreshEnabled
            color: enabled ? Theme.text : Theme.mutedText
            text: "Executar automaticamente"
        }
        AppComboBox {
            objectName: "samAutoRefreshCombo"
            Layout.preferredWidth: root.choiceWidth
            enabled: root.workflowViewModel.samRefreshEnabled
            model: root.yesNoLabels
            currentIndex: root.workflowViewModel.samAutoRefreshEnabled ? 1 : 0
            onActivated: index => root.workflowViewModel.samAutoRefreshEnabled = index === 1
        }

        RowName {
            text: "Pasta do coletor SAM" // owner 2026-12-09 (was "Projeto scrap_report")
        }
        // Owner 2026-12-10 (P158 g, G1): the example without "scrap_report"; the text is the
        // one the questionnaire proposed (Claude's, the owner wrote no other).
        AppTextField {
            objectName: "samCollectorFolderField"
            Layout.fillWidth: true
            text: root.workflowViewModel.samScrapReportRoot
            placeholderText: "/caminho/para/coletor_sam"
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
        // Owner 2026-12-10 (P158 f, F2): 30 minutes by default (was 30000), shown beside the box
        // as Zoom shows its default.
        RowLayout {
            id: intervalRow
            spacing: Theme.gap

            AppSpinBox {
                objectName: "samIntervalSpinBox"
                from: 1
                to: 30000
                modelValue: root.workflowViewModel.samIntervalMinutes
                Layout.preferredWidth: Theme.settingsNumberWidth
                onValueModified: root.workflowViewModel.samIntervalMinutes = value
            }
            SettingsLabel {
                objectName: "samIntervalDefault"
                color: Theme.mutedText
                text: "Padrão: 30"
            }
        }
    }
}
