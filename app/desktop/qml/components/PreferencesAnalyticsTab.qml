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

    // Owner rule 81 (agy review 2026-12-09: "7 larguras distintas"): every choice of the tab has
    // the width of the widest text of all of them, so the boxes keep one size.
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
            void choiceMetrics.font; // advanceWidth() alone is no binding dependency
            const texts = choice.model.map(text => choiceMetrics.advanceWidth(text));
            return Math.ceil(Math.max(...texts)) + 2 + 2 * (choice.leftPadding + choice.rightPadding);
        }

        Layout.preferredWidth: Math.max(choice.ownWidth, choice.sharedWidth)
        currentIndex: choice.ui.analyticsOptions[choice.key]
        onActivated: index => choice.ui.setAnalyticsOption(choice.key, index)

        FontMetrics {
            id: choiceMetrics
            font: choice.font
        }
    }

    // One yes or no choice.
    component Check: AppCheckBox {
        id: check
        required property var ui
        required property string key

        checked: check.ui.analyticsOptions[check.key] === 1
        onToggled: check.ui.setAnalyticsOption(check.key, check.checked ? 1 : 0)
    }

    Flickable {
        id: analyticsScroll
        anchors.fill: parent
        anchors.margins: Theme.cardPadding
        contentHeight: analyticsColumn.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}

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

                SettingsLabel {
                    text: "Granularidade do gráfico"
                }
                RowLayout {
                    spacing: Theme.cardGap

                    Check {
                        objectName: "preferencesAnalyticsBreakdownDivision"
                        ui: root.viewModel.ui
                        key: "breakdown_division"
                        text: "Divisão"
                    }
                    Check {
                        objectName: "preferencesAnalyticsBreakdownSector"
                        ui: root.viewModel.ui
                        key: "breakdown_sector"
                        text: "Setor"
                    }
                    Check {
                        objectName: "preferencesAnalyticsBreakdownPerson"
                        ui: root.viewModel.ui
                        key: "breakdown_person"
                        text: "Pessoa"
                    }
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

                SettingsLabel {
                    Layout.alignment: Qt.AlignTop
                    text: "Gráfico"
                }
                ColumnLayout {
                    spacing: Theme.spacingSm

                    Check {
                        objectName: "preferencesAnalyticsHideZeroCategories"
                        ui: root.viewModel.ui
                        key: "hide_zero_categories"
                        text: "Ocultar categorias sem ocorrências"
                    }
                    Check {
                        objectName: "preferencesAnalyticsHideZeroSeries"
                        ui: root.viewModel.ui
                        key: "hide_zero_series"
                        text: "Ocultar séries sem ocorrências"
                    }
                    Check {
                        objectName: "preferencesAnalyticsIncludeEmptyPeople"
                        ui: root.viewModel.ui
                        key: "include_empty_people"
                        text: "Incluir pessoas sem ocorrências"
                    }
                    Check {
                        objectName: "preferencesAnalyticsListZeroValues"
                        ui: root.viewModel.ui
                        key: "list_zero_values"
                        text: "Listar valores zero"
                    }
                    Check {
                        objectName: "preferencesAnalyticsChartTable"
                        ui: root.viewModel.ui
                        key: "chart_table"
                        text: "Mostrar tabela"
                    }
                }
            }
        }
    }
}
