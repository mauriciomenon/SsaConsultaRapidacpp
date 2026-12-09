// Analises tab of Preferencias (owner 2026-12-08, item 18; item 19: what changes on the Analises
// window is kept and shown here). The window and this tab change the same choices
// (UiSettingsViewModel.analyticsOptions); the two periods at opening are set here only. A draft
// like the other tabs: "Aplicar" saves it.
// The lists repeat the ones of the window (AnalyticsDashboard.qml, AnalyticsCustomAnalysis.qml);
// tst_CustomAnalysisForm.qml compares the ones of the custom analysis.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

Rectangle {
    id: root
    required property var viewModel

    color: Theme.surface
    border.color: Theme.border
    radius: Theme.radius

    // Owner 2026-12-09: every yes/no option is a selection box whose index matches 0/1.
    readonly property var yesNoLabels: ["Não", "Sim"]
    // Owner 2026-12-09: every choice of the tab is a selection box of one shared width, the widest
    // of all lists in the tab.
    readonly property int choiceWidth: {
        let widest = 0;
        for (const item of choicesGrid.children) {
            if (item.ownWidth !== undefined)
                widest = Math.max(widest, item.ownWidth);
        }
        return widest;
    }

    // One choice of a list (key of ports::kAnalyticsOptions). An inline component sees no id of
    // this file: ui and the shared width come in.
    component Choice: AppComboBox {
        id: choice
        required property var ui
        required property string key
        required property int sharedWidth
        // As wide as its longest text.
        readonly property int ownWidth: {
            if (choiceMetrics.font.family !== choice.font.family || choiceMetrics.font.pixelSize !== choice.font.pixelSize)
                return choice.implicitWidth;
            const texts = choice.model.map(text => choiceMetrics.advanceWidth(text));
            return Math.ceil(Math.max(...texts)) + 2 + 2 * (choice.leftPadding + choice.rightPadding);
        }

        Layout.preferredWidth: Math.max(choice.ownWidth, choice.sharedWidth)
        Layout.minimumWidth: Math.max(choice.ownWidth, choice.sharedWidth)
        currentIndex: choice.ui.analyticsOptions[choice.key]
        onActivated: index => choice.ui.setAnalyticsOption(choice.key, index)

        FontMetrics {
            id: choiceMetrics
            font: choice.font
        }
    }

    Flickable {
        id: analyticsScroll
        anchors.fill: parent
        anchors.margins: Theme.cardPadding
        contentHeight: analyticsColumn.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {
            policy: analyticsScroll.contentHeight > analyticsScroll.height ? ScrollBar.AlwaysOn : ScrollBar.AsNeeded
        }

        ColumnLayout {
            id: analyticsColumn
            width: analyticsScroll.width
            spacing: Theme.cardGap

            GridLayout {
                id: choicesGrid
                columns: 2
                columnSpacing: Theme.gap
                rowSpacing: Theme.gap

                SettingsLabel {
                    text: "Aba ao abrir"
                }
                Choice {
                    objectName: "preferencesAnalyticsTab"
                    sharedWidth: root.choiceWidth
                    ui: root.viewModel.ui
                    key: "tab"
                    model: ["Painel do relatório", "Análise customizada"]
                    ToolTip.visible: hovered
                    ToolTip.text: "A última aba usada na janela de Análises."
                    ToolTip.delay: 500
                }

                SettingsPartTitle {
                    objectName: "preferencesAnalyticsDashboardTitle"
                    Layout.columnSpan: 2
                    Layout.topMargin: Theme.gap
                    lineGap: Theme.gap
                    text: "Painel do relatório"
                }

                SettingsLabel {
                    text: "Período ao abrir"
                }
                Choice {
                    objectName: "preferencesAnalyticsDashboardPeriod"
                    sharedWidth: root.choiceWidth
                    ui: root.viewModel.ui
                    key: "dashboard_period"
                    model: ["Último mês civil completo", "Ano até agora", "Último mês ISO completo"]
                }

                SettingsPartTitle {
                    objectName: "preferencesAnalyticsCustomTitle"
                    Layout.columnSpan: 2
                    Layout.topMargin: Theme.gap
                    lineGap: Theme.gap
                    text: "Análise customizada"
                }

                SettingsLabel {
                    text: "Período ao abrir"
                }
                Choice {
                    objectName: "preferencesAnalyticsCustomPeriod"
                    sharedWidth: root.choiceWidth
                    ui: root.viewModel.ui
                    key: "custom_period"
                    model: ["Último mês", "Mês atual até agora", "Últimos 12 meses", "Ano até agora"]
                }

                // Owner 2026-12-09: the calendar is always shown and the dates always open to a
                // pick, so nothing is left to keep for them here ("calendar_visible" stays in the
                // file, unused).

                SettingsLabel {
                    text: "Métrica"
                }
                Choice {
                    objectName: "preferencesAnalyticsMetric"
                    sharedWidth: root.choiceWidth
                    ui: root.viewModel.ui
                    key: "metric"
                    model: ["Cadastradas", "Executadas", "Atenção parcial", "SPG", "APG", "APL", "Pendentes", "Emitidas", "Prazo das pendentes"]
                }

                // Owner 2026-12-09: the names of the Analises form ("Granularidade no tempo",
                // "Granularidade do grafico" for the former "Quebra").
                SettingsLabel {
                    text: "Granularidade no tempo"
                }
                Choice {
                    objectName: "preferencesAnalyticsGrain"
                    sharedWidth: root.choiceWidth
                    ui: root.viewModel.ui
                    key: "grain"
                    model: ["Acumulado no período", "Separado por semana ISO", "Separado por mês ISO"]
                }

                // Owner 2026-12-09: no mixing of check boxes and selection boxes; the three
                // breakdown choices are three selection boxes on three lines.
                SettingsLabel {
                    Layout.columnSpan: 2
                    Layout.topMargin: Theme.spacingSm
                    text: "Granularidade do gráfico"
                }

                SettingsLabel {
                    text: "Divisão"
                }
                Choice {
                    objectName: "preferencesAnalyticsBreakdownDivision"
                    sharedWidth: root.choiceWidth
                    ui: root.viewModel.ui
                    key: "breakdown_division"
                    model: root.yesNoLabels
                }

                SettingsLabel {
                    text: "Setor"
                }
                Choice {
                    objectName: "preferencesAnalyticsBreakdownSector"
                    sharedWidth: root.choiceWidth
                    ui: root.viewModel.ui
                    key: "breakdown_sector"
                    model: root.yesNoLabels
                }

                SettingsLabel {
                    text: "Pessoa"
                }
                Choice {
                    objectName: "preferencesAnalyticsBreakdownPerson"
                    sharedWidth: root.choiceWidth
                    ui: root.viewModel.ui
                    key: "breakdown_person"
                    model: root.yesNoLabels
                }

                SettingsLabel {
                    text: "Papel da pessoa"
                }
                Choice {
                    objectName: "preferencesAnalyticsPersonRole"
                    sharedWidth: root.choiceWidth
                    ui: root.viewModel.ui
                    key: "person_role"
                    model: ["Solicitante", "Planejamento/programação", "Execução"]
                }

                SettingsLabel {
                    text: "Ordenação"
                }
                Choice {
                    objectName: "preferencesAnalyticsCategorySort"
                    sharedWidth: root.choiceWidth
                    ui: root.viewModel.ui
                    key: "category_sort"
                    model: ["Ordem padrão", "Setor alfabético"]
                }

                SettingsLabel {
                    text: "Legenda"
                }
                Choice {
                    objectName: "preferencesAnalyticsLegend"
                    sharedWidth: root.choiceWidth
                    ui: root.viewModel.ui
                    key: "legend"
                    model: ["No gráfico", "Separada por setor", "Separada por divisão", "Separada geral (A-Z)"]
                }

                SettingsLabel {
                    text: "Relatórios rápidos"
                }
                Choice {
                    objectName: "preferencesAnalyticsQuickReports"
                    sharedWidth: root.choiceWidth
                    ui: root.viewModel.ui
                    key: "quick_reports"
                    model: ["Juntos", "Por período"]
                }

                // Owner 2026-12-09: no mixing of check boxes and selection boxes; every chart
                // option is a selection box of the same shared width.
                SettingsLabel {
                    Layout.columnSpan: 2
                    Layout.topMargin: Theme.spacingSm
                    text: "Gráfico"
                }

                SettingsLabel {
                    text: "Ocultar categorias sem ocorrências"
                }
                Choice {
                    objectName: "preferencesAnalyticsHideZeroCategories"
                    sharedWidth: root.choiceWidth
                    ui: root.viewModel.ui
                    key: "hide_zero_categories"
                    model: root.yesNoLabels
                }

                SettingsLabel {
                    text: "Ocultar séries sem ocorrências"
                }
                Choice {
                    objectName: "preferencesAnalyticsHideZeroSeries"
                    sharedWidth: root.choiceWidth
                    ui: root.viewModel.ui
                    key: "hide_zero_series"
                    model: root.yesNoLabels
                }

                SettingsLabel {
                    text: "Incluir pessoas sem ocorrências"
                }
                Choice {
                    objectName: "preferencesAnalyticsIncludeEmptyPeople"
                    sharedWidth: root.choiceWidth
                    ui: root.viewModel.ui
                    key: "include_empty_people"
                    model: root.yesNoLabels
                }

                SettingsLabel {
                    text: "Listar valores zero"
                }
                Choice {
                    objectName: "preferencesAnalyticsListZeroValues"
                    sharedWidth: root.choiceWidth
                    ui: root.viewModel.ui
                    key: "list_zero_values"
                    model: root.yesNoLabels
                }

                SettingsLabel {
                    text: "Mostrar tabela"
                }
                Choice {
                    objectName: "preferencesAnalyticsChartTable"
                    sharedWidth: root.choiceWidth
                    ui: root.viewModel.ui
                    key: "chart_table"
                    model: root.yesNoLabels
                }
            }
        }
    }
}
