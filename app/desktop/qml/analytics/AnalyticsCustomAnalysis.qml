// Custom analysis tab: the user picks period, metric, granularity, breakdown, divisions,
// sectors, people and current situation, runs the analysis and sees the resulting chart.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import SsaConsultaRapida

Item {
    id: root
    objectName: "analyticsCustomAnalysis"

    required property var analyticsViewModel
    // done(ok) of the chart CSV being written on a worker; each CSV starts from a modal file
    // dialog, so one is written at a time.
    property var csvExportDone: null
    // Owner 2026-12-08 (items 18, 19): the choices kept in Preferencias (AnalyticsWindow.qml).
    // A choice changed here, by hand or by a quick report, is sent back by optionEdited; one
    // changed in Preferencias comes in by options. None is sent before they were read.
    property var options: ({})
    property bool optionsApplied: false
    signal optionEdited(string key, int value)

    function editOption(key, value) {
        if (root.optionsApplied)
            root.optionEdited(key, value);
    }

    onOptionsChanged: {
        if (root.optionsApplied)
            root.applyOptions(false);
    }
    onMetricIndexChanged: root.editOption("metric", root.metricIndex)
    onGrainIndexChanged: root.editOption("grain", root.grainIndex)
    onPersonRoleIndexChanged: root.editOption("person_role", root.personRoleIndex)
    onCategorySortIndexChanged: root.editOption("category_sort", root.categorySortIndex)
    onLegendModeIndexChanged: root.editOption("legend", root.legendModeIndex)
    onBreakdownDivisionChanged: root.editOption("breakdown_division", root.breakdownDivision ? 1 : 0)
    onBreakdownSectorChanged: root.editOption("breakdown_sector", root.breakdownSector ? 1 : 0)
    onBreakdownPersonChanged: root.editOption("breakdown_person", root.breakdownPerson ? 1 : 0)
    onHideZeroCategoriesChanged: root.editOption("hide_zero_categories", root.hideZeroCategories ? 1 : 0)
    onHideZeroSeriesChanged: root.editOption("hide_zero_series", root.hideZeroSeries ? 1 : 0)
    onIncludeEmptyPeopleChanged: root.editOption("include_empty_people", root.includeEmptyPeople ? 1 : 0)
    onListZeroValuesChanged: root.editOption("list_zero_values", root.listZeroValues ? 1 : 0)

    Connections {
        target: root.analyticsViewModel
        function onExportFileWritten(succeeded) {
            const done = root.csvExportDone;
            root.csvExportDone = null;
            if (done)
                done(succeeded);
        }
    }

    readonly property var initialPeriod: analyticsViewModel.currentIsoMonthSelection()
    property int firstYear: initialPeriod.firstYear
    property int firstWeek: initialPeriod.firstWeek
    property int lastYear: initialPeriod.lastYear
    property int lastWeek: initialPeriod.lastWeek
    property int periodYear: initialPeriod.year
    property int periodMonth: initialPeriod.month
    property int periodScope: 2
    property bool active: false
    property bool hideZeroCategories: false
    property bool hideZeroSeries: false
    property bool listZeroValues: false
    property bool includeEmptyPeople: false
    property var selectedDivisions: []
    property var selectedSectors: []
    property var selectedPeople: []
    property string divisionSearchText: ""
    property string sectorSearchText: ""
    property string peopleSearchText: ""
    property string stateFilterText: ""
    property bool initialDimensionsRequested: false
    property bool metricInitialized: false
    // The alert days saved in the Painel, as the field of this analysis starts with them.
    property string savedWarningText: ""
    property bool quickPresetWaitingForDimensions: false
    // The lists are awaited for a period shortcut, not a quick report: the shortcut never trades
    // the chosen divisions and sectors for the default scope (owner item 4, nothing erased without
    // a warning; owner 2026-12-03, "Ano ate agora" stops clearing).
    property bool periodShortcutWaiting: false
    // The states the lists were last asked with (owner item 24: the lists follow the states).
    // Assumed reading: a state edit that ends on the same codes asks nothing.
    property string listedStateKey: ""

    // Owner 2026-12-08 (item 5): the breakdown is three independent boxes. Owner 2026-12-08
    // (item 4): screen and filtered data agree. Assumed reading (owner questionnaire 2, block
    // E1 (b), which took in B-Q3): the three lists are always a filter of the chart, whatever
    // the boxes say.
    // Design recommendation, pending owner questionnaire B-Q2 and B-Q3: no box checked is allowed
    // and is the total; a list outside the breakdown still filters.
    property bool breakdownDivision: true
    property bool breakdownSector: false
    property bool breakdownPerson: false

    readonly property int metricIndex: metricCombo.currentIndex
    readonly property int grainIndex: grainCombo.currentIndex
    readonly property int personRoleIndex: roleCombo.currentIndex
    readonly property int categorySortIndex: sortCombo.currentIndex
    readonly property string chartTitle: root.analyticsViewModel.customChartTitle(root.requestSelection())
    // Owner 2026-12-08 (item 4): screen and filtered data agree; (item 3, as the execution
    // rules record it): nothing runs by itself. Assumed reading: the request is the one truth of
    // the form. Any change of it, by hand or by the program, drops the chart drawn for the old
    // one.
    readonly property string requestKey: JSON.stringify(root.requestSelection())
    onRequestKeyChanged: root.analyticsViewModel.clearCustomSeries()
    // A cleared chart is an empty map: the card has a title and a "no data" text only with a result.
    readonly property bool hasChartResult: Object.keys(analyticsViewModel.customSeries).length > 0
    // Export file named after the chart: "ssas-executadas-de-202645-a-202648".
    // At most 80 characters: many states in the title made a name long enough for MAX_PATH (N6).
    readonly property string exportBaseName: chartTitle.toLowerCase().replace(/[^a-z0-9]+/g, "-").slice(0, 80).replace(/^-+|-+$/g, "") || "analise"
    // Legend in the chart (0) or apart from it, A-Z by sector (1), division (2) or name (3).
    readonly property int legendModeIndex: legendCombo.currentIndex
    // "Prazo das pendentes" names deadline classes, not people or sectors: they keep their order.
    readonly property var separateLegendEntries: legendModeIndex <= 0 ? [] : metricIndex === 8 ? customChart.legendEntries : analyticsViewModel.sortedLegendEntries(legendEntriesWithSector(), legendModeIndex - 1, requestSelection())
    readonly property bool requiresExplicitPeople: breakdownPerson
    readonly property bool requiresWarning: metricIndex === 8
    // Only Cadastradas, Executadas and Emitidas read the SSA rows, where the state is.
    readonly property bool supportsStateFilter: metricIndex === 0 || metricIndex === 1 || metricIndex === 7
    // Codes of the situation catalog; a typed code outside it blocks the analysis.
    readonly property var stateCodes: analyticsViewModel.stateOptions.map(option => option.code)
    readonly property var typedStateCodes: stateFilterText.toUpperCase().split(/[\s,;]+/).filter(code => code.length > 0)
    readonly property var unknownStateCodes: supportsStateFilter ? typedStateCodes.filter(code => stateCodes.indexOf(code) < 0) : []
    readonly property string stateFilterHelp: qsTr("Conta só as SSAs que estão hoje nestas situações (situação atual, não a do período). Vale para Cadastradas, Executadas e Emitidas. Códigos separados por vírgula; vazio conta todas. O botão ... lista as %1 situações.").arg(stateCodes.length)
    readonly property bool hasWarning: warningValue() !== undefined
    // Owner 2026-12-08 (item 9): "Tentar de novo" only after a cancel or a failure. Assumed
    // reading: the lists and the chart have their own state, whatever the Painel is loading.
    readonly property bool listsReady: analyticsViewModel.dimensionValuesStatus === "ready"
    readonly property bool listsFailed: analyticsViewModel.dimensionValuesStatus === "failed" || analyticsViewModel.dimensionValuesStatus === "canceled"
    readonly property bool chartLoading: analyticsViewModel.customSeriesStatus === "loading"
    readonly property bool formBusy: chartLoading || analyticsViewModel.dimensionValuesStatus === "loading"
    // Owner 2026-12-08 (items 1 and 2): what the chart still lacks; each one outlines its field.
    readonly property bool peopleRequiredAndNone: requiresExplicitPeople && selectedPeople.length === 0
    // Nobody to choose is no missing field: the chart card says there is no data.
    readonly property bool noPeopleToChoose: peopleRequiredAndNone && listsReady && dimensionList("people").length === 0
    readonly property bool peopleMissing: peopleRequiredAndNone && !noPeopleToChoose
    readonly property bool warningMissing: requiresWarning && !hasWarning
    // "Gerar grafico" also waits for the lists of a year or week still being stepped.
    readonly property bool canAnalyze: listsReady && !typedPeriodLists.running && !chartLoading && !peopleRequiredAndNone && !warningMissing && unknownStateCodes.length === 0
    readonly property real compactControlScale: root.width < Theme.analyticsCompactWidth ? Theme.analyticsCompactScale : 1.0
    // Owner 2026-12-09: use Theme spacing tokens instead of loose pixel literals.
    readonly property int compactControlSpacing: root.width < Theme.analyticsCompactWidth ? Theme.analyticsCompactSpacing : Theme.gap
    readonly property var monthNames: [qsTr("Janeiro"), qsTr("Fevereiro"), qsTr("Março"), qsTr("Abril"), qsTr("Maio"), qsTr("Junho"), qsTr("Julho"), qsTr("Agosto"), qsTr("Setembro"), qsTr("Outubro"), qsTr("Novembro"), qsTr("Dezembro")]
    // Owner 2026-12-09 ("utilizar a abreviacao do mes"): Mes inicial and Mes final show these.
    readonly property var monthAbbreviations: [qsTr("Jan"), qsTr("Fev"), qsTr("Mar"), qsTr("Abr"), qsTr("Mai"), qsTr("Jun"), qsTr("Jul"), qsTr("Ago"), qsTr("Set"), qsTr("Out"), qsTr("Nov"), qsTr("Dez")]
    // The months of the range come from its weeks: each ISO week counts in the month of its
    // Thursday, so a typed week moves the month with it.
    readonly property int firstMonth: root.weekMonth(root.firstYear, root.firstWeek)
    readonly property int lastMonth: root.weekMonth(root.lastYear, root.lastWeek)
    // The dates show the range, the Monday of its first week and the Sunday of its last, or the
    // day picked and not yet applied (owner 2026-12-09: the Enter button applies the picks).
    readonly property date firstDate: root.weekDay(root.firstYear, root.firstWeek, "monday")
    readonly property date lastDate: root.weekDay(root.lastYear, root.lastWeek, "sunday")
    // The Thursday of the first week and of the last: the day that gives each its month. Whole
    // days in milliseconds: a date of the view model is midnight UTC, and getDate() reads it in
    // local time, a day earlier west of UTC (showed 01/07/2026 for the Thursday 02/07/2026).
    readonly property date firstThursday: new Date(root.firstDate.getTime() + 3 * 86400000)
    readonly property date lastThursday: new Date(root.lastDate.getTime() - 3 * 86400000)
    property var firstDayDraft: null
    property var lastDayDraft: null

    // Owner 2026-12-09: the period is one box: its fields and, inside it, the box of the four
    // shortcuts ("os dois fazem parte do mesmo box de maior nivel"); the SOM/ISO calendar always
    // beside it, as high, with a scroll bar ("no espaco que sobrou a direita da caixa de
    // periodo"). Every line has a label, a field, a second label and a second field in the same
    // columns. The widths come from the texts, so a larger font (Preferences) widens them instead
    // of cutting them. The year, month and week fields share the width of a year ("exatamente do
    // mesmo tamanho de ano"); the dates take the width of a date; the shortcuts the width of the
    // widest of them. The shortcuts go under the fields, and the calendar under the period, when
    // the row does not hold them (a narrow window, a larger font).
    // Owner 2026-12-09: drive responsive wrapping from the viewport width (root.width), not from
    // child layout widths, so shrinking a wide window to 760 px breaks out of multi-column mode
    // instead of staying locked at the wide minimumWidth and clipping the right side.
    readonly property real formInnerWidth: Math.max(0, root.width - Theme.gap * 2)
    readonly property int periodFieldWidth: Math.ceil(firstYearField.implicitWidth)
    readonly property int periodDateWidth: widestTextWidth(["00/00/0000"]) + firstDateField.leftPadding + firstDateField.rightPadding
    readonly property int periodColumnWidth: Math.max(periodFieldWidth, periodDateWidth)
    // The last column also holds the Enter button of the dates.
    readonly property int periodLastColumnWidth: periodColumnWidth + Theme.gap + Math.ceil(applyDatesButton.implicitWidth)
    readonly property int periodShortcutWidth: Math.ceil(Math.max(yearToDateButton.implicitWidth, lastTwelveMonthsButton.implicitWidth, lastMonthButton.implicitWidth, currentMonthToDateButton.implicitWidth))
    readonly property int periodShortcutsBoxWidth: periodShortcutWidth + Theme.cardGap * 2
    readonly property int periodFirstLabelWidth: Math.ceil(Math.max(firstYearLabel.implicitWidth, firstMonthLabel.implicitWidth, firstWeekLabel.implicitWidth, firstDateLabel.implicitWidth))
    readonly property int periodLastLabelWidth: Math.ceil(Math.max(lastYearLabel.implicitWidth, lastMonthLabel.implicitWidth, lastWeekLabel.implicitWidth, lastDateLabel.implicitWidth))
    // CI 2026-12-11: never narrower than the ISO summary under the fields at its widest (DejaVu on
    // Linux wrapped it into two lines), so it is one line on every system.
    readonly property int periodFieldsWidth: Math.max(periodFirstLabelWidth + Theme.gap + periodColumnWidth + Theme.spacingLg + periodLastLabelWidth + Theme.gap + periodLastColumnWidth, Math.ceil(isoRangeSummaryMetrics.advanceWidth) + 2)
    readonly property bool periodShortcutsBeside: root.formInnerWidth >= periodFieldsWidth + Theme.spacingLg * 2 + periodShortcutsBoxWidth + Theme.cardGap * 2
    readonly property int periodAreaWidth: (periodShortcutsBeside ? periodFieldsWidth + Theme.spacingLg * 2 + periodShortcutsBoxWidth : Math.max(periodFieldsWidth, periodShortcutsBoxWidth)) + Theme.cardGap * 2
    // What each shortcut selects (ActivityAnalyticsViewModel: yearToDateSelection,
    // lastTwelveIsoMonthsSelection, currentIsoMonthSelection; currentMonthToDate below).
    readonly property string shortcutsHelp: qsTr("<b>Ano até agora</b>: da primeira semana ISO do ano até a semana atual.<br><b>Últimos 12 meses</b>: os 12 meses ISO completos até o último mês ISO completo.<br><b>Último mês</b>: o último mês ISO completo.<br><b>Mês atual até agora</b>: o mês ISO da semana atual, da primeira semana dele até a semana atual.<br>Um mês ISO são as semanas (segunda a domingo) cuja quinta-feira cai nele.")
    // Owner 2026-12-10 (P158 c): "O texto completo com a explicacao da semana ISO e da quinta
    // fica no ?" (the "?" beside "Periodo"). What the program does: ActivityAnalyticsViewModel
    // isoWeekDays (week 1 holds 4 January; the month of a week is the month of its Thursday).
    readonly property string periodHelp: qsTr("<b>Semana ISO</b>: de segunda a domingo. A semana 1 do ano é a que tem a primeira quinta-feira de janeiro; o ano tem 52 ou 53 semanas. O número junta o ano e a semana: 202627 é a semana 27 de 2026.<br><b>Quinta-feira</b>: cada semana conta no mês e no ano em que cai a quinta-feira dela. Uma semana que começa no fim de um mês conta no mês seguinte quando a quinta-feira já cai nele. Um mês ISO são as semanas cuja quinta-feira cai nele.<br><b>Data inicial e Data final</b>: a segunda-feira da primeira semana e o domingo da última.<br><b>Linha abaixo dos campos</b>: as semanas ISO do período e as quintas-feiras da primeira e da última semana.")
    // The calendar: a month name with its year and two week labels, its scroll bar and margins.
    readonly property int isoCalendarMinWidth: widestTextWidth([qsTr("Setembro/0000")]) + widestTextWidth([qsTr("Primeira semana")]) + widestTextWidth([qsTr("Última semana")]) + Theme.cardGap * 4 + Theme.spacingLg
    readonly property bool periodCalendarBeside: root.formInnerWidth >= periodAreaWidth + periodRow.columnSpacing + isoCalendarMinWidth
    // Owner 2026-12-09: "Metricas" (the data) and "Grafico" (the options of the chart), each with
    // two pairs of label and field per row, far apart ("ta tudo encavalado"), or one pair when
    // the row does not hold two. Both boxes share one label width and one field
    // width, the widest option of all, so their columns line up and no column changes with the
    // option chosen.
    readonly property int breakdownBoxesWidth: Math.ceil(divisionBreakdownBox.implicitWidth + sectorBreakdownBox.implicitWidth + personBreakdownBox.implicitWidth) + Theme.gap * 2
    // The "..." sits inside the field: its room is the right padding of the field, counted here
    // from the button (reading the padding of the field made a binding loop).
    readonly property int stateFilterWidth: widestTextWidth([qsTr("Todas (ex.: ADM, AAD)"), qsTr("Indisponível nesta métrica")]) + stateFilterField.leftPadding + Math.ceil(stateChooserButton.implicitWidth) + Theme.spacingSm * 2
    readonly property int metricsFieldWidth: Math.max(comboWidth(metricCombo, metricCombo.model), comboWidth(grainCombo, grainCombo.model), comboWidth(roleCombo, roleCombo.model), comboWidth(sortCombo, sortCombo.model), comboWidth(legendCombo, legendCombo.model), breakdownBoxesWidth, stateFilterWidth)
    readonly property int chartFieldWidth: metricsFieldWidth
    readonly property int metricsLabelWidth: Math.ceil(Math.max(metricLabel.implicitWidth, grainLabel.implicitWidth, breakdownLabel.implicitWidth, roleLabel.implicitWidth, sortLabel.implicitWidth, stateLabel.implicitWidth, legendLabel.implicitWidth, warningLabel.implicitWidth))
    // Owner 2026-12-09 ("botoes e textos de tamanhos consistentes"): the quick reports share the
    // width of the widest of them (were 160, 180 and 190 px, each its own), and Gerar grafico /
    // Cancelar share one width.
    readonly property int quickReportWidth: Math.max(Math.ceil(overdueByAreaButton.implicitWidth), widestTextWidth([qsTr("Prazo das pendentes por área"), qsTr("Executadas por pessoa"), qsTr("Executadas/setor semana"), qsTr("Executadas/setor mês ISO"), qsTr("Executadas setor/pessoa")]) + overdueByAreaButton.leftPadding + overdueByAreaButton.rightPadding)
    readonly property int chartCommandWidth: Math.ceil(Math.max(generateChartButton.implicitWidth, cancelCustomAnalysisButton.implicitWidth))
    // The room between two pairs of a row; two pairs when the box holds them, else one.
    readonly property int pairGap: Theme.spacingLg * 3
    readonly property int pairWidth: metricsLabelWidth + Theme.gap + metricsFieldWidth
    readonly property real areaInnerWidth: Math.max(0, root.formInnerWidth - Theme.cardGap * 2)
    readonly property int metricsPairsPerRow: areaInnerWidth >= pairWidth * 2 + pairGap ? 2 : 1

    // The room before the label of a pair that is not the first of its row.
    function metricsPairMargin(pair) {
        return pair % root.metricsPairsPerRow === 0 ? 0 : root.pairGap - Theme.gap;
    }

    // Owner 2026-12-09: the help of the "?" beside "Metricas" and "Grafico" ("sem explicar
    // absolutamente nada"). Only what the program does: docs/contracts/sam-ssa-analytics.md
    // sections 9.6, 9.7, 10.1 and 10.2, and the options of this form.
    readonly property string metricsHelp: qsTr("<b>Métrica</b>: o que o gráfico conta. Cadastradas: SSAs cadastradas no período (semana de cadastro), pelo setor executor. Emitidas: as mesmas, pelo setor emissor. Executadas: SSAs em STE ou SES, pela semana de execução. Atenção parcial, SPG, APG, APL, Pendentes e Prazo das pendentes: o estoque de hoje, guardado semana a semana; Pendentes são as SSAs fora de SCA, SES e STE.<br><b>Papel da pessoa</b>: com Pessoa marcada no gráfico, qual pessoa da SSA conta: solicitante, planejamento/programação ou execução.<br><b>Situação atual</b>: %1<br><b>Janela de alerta em dias</b>: só em Prazo das pendentes; a pendente cuja data limite vence em até esse número de dias conta como em alerta; com a data limite já passada, conta como atrasada.").arg(root.stateFilterHelp)
    readonly property string chartHelp: qsTr("<b>Granularidade do gráfico</b>: separa as barras por Divisão, Setor e Pessoa, em qualquer combinação; nenhuma marcada é o total.<br><b>Legenda</b>: no gráfico, ou separada por setor, por divisão ou geral, em ordem alfabética.<br><b>Ordenação</b>: a ordem padrão, ou os setores em ordem alfabética.<br><b>Granularidade no tempo</b>: Acumulado no período soma o período todo; Separado por semana ISO dá uma barra por semana; Separado por mês ISO, uma por mês ISO (cada semana conta no mês da sua quinta-feira).<br><b>Ocultar categorias / séries sem ocorrências</b>: tira do gráfico o que não teve nenhuma SSA. <b>Incluir pessoas sem ocorrências</b> (com Pessoa marcada): mostra também quem não teve SSA. <b>Listar valores zero</b>: lista à parte o que ficou em zero.")

    FontMetrics {
        id: formTextMetrics

        font: metricCombo.font
    }

    // The ISO summary with every digit a 0 (digits share one width): its widest form.
    TextMetrics {
        id: isoRangeSummaryMetrics

        font: isoRangeSummary.font
        text: qsTr("Semanas ISO de %1 a %2, quintas-feiras de %3 a %4.").arg("000000").arg("000000").arg("00/00/0000").arg("00/00/0000")
    }

    // Spec D 10a: a year or a week stepped by the arrows or the wheel asks for the lists once,
    // when the steps stop (the single-shot timer of the typed search, SearchViewModel). The chart
    // of the old range leaves at once.
    Timer {
        id: typedPeriodLists

        interval: Theme.typedPeriodListsDelayMs
        onTriggered: root.invalidateCustomAnalysisIfActive()
    }

    // The width the widest of these texts takes in a control of the form (they share one font).
    // A control sized by it keeps its size whatever it shows (owner rule: nothing grows or shrinks
    // with its content); the padding of the control is added by the caller, once.
    function widestTextWidth(texts) {
        // Read first: a binding that calls this then follows a font change (Preferences).
        if (formTextMetrics.font.pixelSize <= 0)
            return 0;
        let widest = 0;
        for (const text of texts)
            widest = Math.max(widest, formTextMetrics.advanceWidth(text));
        // Rounded up with 2 px to spare: a fractional text width (Linux fonts) cut the widest text.
        return Math.ceil(widest) + 2;
    }

    function comboWidth(combo, texts) {
        return root.widestTextWidth(texts) + combo.leftPadding + combo.rightPadding;
    }

    // Owner 2026-12-03 (point 14): the quick reports by period. Each row takes the period of a
    // report of today: the ISO week of "Executadas/setor semana", the ISO month of "Executadas/setor
    // mes ISO" and the year of "Ano ate agora"; each column the breakdown of an executed report.
    readonly property var quickPeriods: [
        {
            "key": "Week",
            "title": qsTr("Semanais"),
            "selection": () => root.analyticsViewModel.currentIsoWeekSelection(),
            "scope": 0
        },
        {
            "key": "Month",
            "title": qsTr("Mensais"),
            "selection": () => root.analyticsViewModel.currentIsoMonthSelection(),
            "scope": 2
        },
        {
            "key": "Year",
            "title": qsTr("Anuais"),
            "selection": () => root.analyticsViewModel.yearToDateSelection(),
            "scope": 1
        }
    ]
    // The two executed breakdowns of today: "Executadas por pessoa" and "Executadas setor/pessoa"
    // are the same breakdown (sector and person) and differ only in the period, so one column
    // holds both.
    readonly property var quickKinds: [
        {
            "key": "Sector",
            "title": qsTr("Por setor"),
            "person": false
        },
        {
            "key": "SectorPerson",
            "title": qsTr("Setor/pessoa"),
            "person": true
        }
    ]

    // Owner 2026-12-08 (items 1 and 2): a field the chart still lacks wears two lines in the
    // accent color, and says what is missing while the mouse is over it; no red text under the
    // form. It fills the field it is declared in.
    component RequiredOutline: Item {
        id: requiredOutline

        required property bool missing
        required property string hint
        readonly property bool hintShown: missing && requiredHover.hovered

        anchors.fill: parent
        visible: missing
        ToolTip.visible: hintShown
        ToolTip.text: hint
        ToolTip.delay: Theme.toolTipDelayMs
        Accessible.role: Accessible.AlertMessage
        Accessible.name: hint

        Rectangle {
            anchors.fill: parent
            color: "transparent"
            border.color: Theme.accent
            border.width: Theme.requiredOutlineWidth
            radius: Theme.radius
        }
        Rectangle {
            anchors.fill: parent
            anchors.margins: -(Theme.requiredOutlineGap + Theme.requiredOutlineWidth)
            color: "transparent"
            border.color: Theme.accent
            border.width: Theme.requiredOutlineWidth
            radius: Theme.radius + Theme.requiredOutlineGap + Theme.requiredOutlineWidth
        }
        HoverHandler {
            id: requiredHover
        }
    }

    // Owner 2026-12-09: keep every label of the form in Theme.fontFamily and Theme.fontSizeBody
    // so text sizes stay consistent and scale together with Preferences.
    component FormLabel: Label {
        color: Theme.text
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeBody
    }

    // One titled area of the form (owner 2026-12-01), like the division, sector and person boxes.
    // An area with no title has no title line.
    component AreaBox: Rectangle {
        id: areaBox

        default property alias content: areaColumn.data
        property alias title: areaTitle.text
        // Owner 2026-12-09: "somente deixe uma opcao pequena de ajuda ao lado do titulo": a "?"
        // beside the title opens this text; no box of help in the area.
        property string help: ""

        Layout.fillWidth: true
        Layout.preferredHeight: areaColumn.implicitHeight + Theme.cardGap * 2
        color: Theme.panel
        border.color: Theme.border
        radius: Theme.radius

        ColumnLayout {
            id: areaColumn

            anchors.fill: parent
            anchors.margins: Theme.cardGap
            spacing: Theme.gap

            RowLayout {
                visible: areaTitle.text.length > 0
                spacing: Theme.spacingSm

                Label {
                    id: areaTitle

                    color: Theme.text
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeBody
                    font.bold: true
                }
                IconButton {
                    id: areaHelpButton

                    objectName: areaBox.objectName + "Help"
                    visible: areaBox.help.length > 0
                    symbol: "help"
                    hint: qsTr("Ajuda")
                    small: true
                    onClicked: areaHelpPopup.openFor(areaHelpButton, areaBox.title, areaBox.help)
                }
            }
        }
    }

    // The help of an area (its "?" beside the title): anchored under the "?", clamped to the
    // window, as high as its text or the window (then it scrolls); Esc or a click outside closes.
    Popup {
        id: areaHelpPopup

        property string title: ""
        property string text: ""

        // The heights of the two texts, not of their column: a column lays out later, so it gave
        // the height of the text shown before (2026-12-10: the first help opened one line high).
        function openFor(button, title, text) {
            areaHelpPopup.title = title;
            areaHelpPopup.text = text;
            areaHelpPopup.height = Theme.clampedPopupHeight(Overlay.overlay.height, helpTitle.implicitHeight + helpColumn.spacing + helpText.implicitHeight + areaHelpPopup.topPadding + areaHelpPopup.bottomPadding, 0);
            Theme.openPopupAt(areaHelpPopup, Overlay.overlay, button, 0, button.height);
        }

        objectName: "analyticsAreaHelpPopup"
        parent: Overlay.overlay
        // With the focus, so Esc closes it (owner 2026-12-09: Esc leaves any box).
        focus: true
        // About two fields of the form wide: a paragraph that reads in a few lines.
        width: Math.min(root.metricsFieldWidth * 2 + Theme.cardGap * 2, Overlay.overlay ? Overlay.overlay.width - Theme.popupMargin * 2 : 0)
        padding: Theme.cardPadding
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: Rectangle {
            color: Theme.panelRaised
            border.color: Theme.border
            radius: Theme.radius
        }

        contentItem: Flickable {
            id: helpFlick

            contentWidth: width
            contentHeight: helpColumn.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            ScrollBar.vertical: ScrollBar {}

            Column {
                id: helpColumn

                width: helpFlick.width
                spacing: Theme.gap

                FormLabel {
                    id: helpTitle

                    text: areaHelpPopup.title
                    font.bold: true
                }
                FormLabel {
                    id: helpText

                    objectName: "analyticsAreaHelpText"
                    width: helpColumn.width
                    text: areaHelpPopup.text
                    textFormat: Text.StyledText
                    wrapMode: Text.Wrap
                }
            }
        }
    }

    // One list of the form: divisions, sectors or people. Owner 2026-12-08 (item 9): after a
    // cancel or a failure of the list request it offers "Tentar de novo"; showing only its title
    // and that button is spec A R3, not asked to the owner.
    // Owner 2026-12-09: match AreaBox margins/tokens and keep consistent row spacing without
    // loose pixel numbers.
    component ListBox: Rectangle {
        id: listBox

        default property alias content: listBoxContent.data
        required property string title
        required property bool failed
        required property string retryObjectName
        // The chart needs a choice in this list (items 1 and 2).
        property bool missing: false
        property string missingHint: ""
        signal retryRequested

        Layout.fillWidth: true
        Layout.preferredHeight: Theme.listRowHeight * 6
        color: Theme.panel
        border.color: Theme.border
        radius: Theme.radius

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: Theme.cardGap
            spacing: Theme.gap

            Label {
                text: listBox.title
                color: Theme.text
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeBody
                font.bold: true
            }
            ActionButton {
                objectName: listBox.retryObjectName
                visible: listBox.failed
                text: qsTr("Tentar de novo")
                onClicked: listBox.retryRequested()
            }
            ColumnLayout {
                id: listBoxContent

                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: Theme.spacingSm
                visible: !listBox.failed
            }
            // Keeps the title and the command at the top of the box.
            Item {
                Layout.fillHeight: true
                visible: listBox.failed
            }
        }
        RequiredOutline {
            objectName: listBox.objectName + "Required"
            missing: listBox.missing
            hint: listBox.missingHint
        }
    }

    component SelectionOption: Rectangle {
        id: selectionOption

        required property string value
        required property string optionObjectName
        property string displayText: value
        property bool checked: false
        // Owner 2026-12-08 (item 4): checked, but the lists of this period and metric do not
        // have it. It stays checked and on screen, and says so.
        // Design recommendation, pending owner questionnaire A-Q1: first in the list and dimmed.
        property bool withoutData: false
        signal toggled(bool selected)

        readonly property color optionBackground: checked ? Theme.accentSoft : Theme.panelRaised
        readonly property color optionForeground: Theme.readableText(optionBackground, checked ? Theme.accentStrong : Theme.text)
        readonly property real textContrast: Theme.contrastRatio(optionForeground, optionBackground)
        readonly property bool focusHighlighted: activeFocus
        readonly property string shownText: withoutData ? qsTr("%1 (sem dados no período)").arg(displayText) : displayText

        objectName: optionObjectName
        width: ListView.view ? ListView.view.width : implicitWidth
        // Owner 2026-12-09: height and padding from Theme tokens.
        implicitHeight: Math.max(Theme.controlHeight, optionLabel.implicitHeight + Theme.gap)
        color: optionBackground
        border.color: focusHighlighted ? Theme.accentStrong : checked ? Theme.accent : Theme.border
        border.width: focusHighlighted ? 2 : 1
        radius: Theme.radius
        opacity: withoutData ? Theme.withoutDataOpacity : 1.0
        activeFocusOnTab: true
        Accessible.role: Accessible.CheckBox
        Accessible.name: shownText
        Accessible.checked: checked

        Rectangle {
            id: optionIndicator

            anchors.left: parent.left
            anchors.leftMargin: Theme.gap
            anchors.verticalCenter: parent.verticalCenter
            width: Theme.checkBoxSize
            height: Theme.checkBoxSize
            radius: Theme.radius
            color: selectionOption.checked ? Theme.accent : Theme.panel
            border.color: selectionOption.checked ? Theme.accentStrong : Theme.border

            Rectangle {
                visible: selectionOption.checked
                anchors.centerIn: parent
                width: Theme.checkBoxMarkSize
                height: Theme.checkBoxMarkSize
                radius: 2
                color: Theme.readableText(optionIndicator.color, Theme.accentText)
            }
        }

        Text {
            id: optionLabel

            anchors.left: optionIndicator.right
            anchors.right: parent.right
            anchors.leftMargin: Theme.gap
            anchors.rightMargin: Theme.gap
            anchors.verticalCenter: parent.verticalCenter
            text: selectionOption.shownText
            textFormat: Text.PlainText
            color: selectionOption.optionForeground
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeBody
            font.weight: Font.Normal
            wrapMode: Text.Wrap
        }

        TapHandler {
            onTapped: selectionOption.toggled(!selectionOption.checked)
        }
        Keys.onSpacePressed: selectionOption.toggled(!selectionOption.checked)
        Keys.onReturnPressed: selectionOption.toggled(!selectionOption.checked)
    }

    // Owner 2026-12-09 ("selecionar via dia/mes/ano do calendario"): the days of a month, the ISO
    // week number at the left of each row (Monday first, as the SAM weeks), the previous and the
    // next month; a click picks the day and closes, Esc or a click outside closes without picking.
    // Anchored to the left corner of its field and clamped to the window, X and Y together.
    component DatePicker: Popup {
        id: picker

        required property var monthNames
        property date selected: new Date()
        property int shownYear: 2000
        property int shownMonth: 0
        readonly property var calendarLocale: Qt.locale("pt_PT")
        signal picked(date chosen)

        // The field the calendar opens under.
        property Item anchorField: null

        // Resolve X, Y and clamped height together so the calendar stays inside the window.
        function resolvePopupGeometry(field) {
            const origin = field.mapToItem(picker.parent, 0, 0);
            const h = Theme.clampedPopupHeight(picker.parent.height, picker.implicitHeight, 0);
            return ({
                    x: Theme.clampedPopupX(picker.parent.width, origin.x + picker.implicitWidth, picker.implicitWidth),
                    y: Theme.clampedPopupY(picker.parent.height, origin.y, field.height, h),
                    h: h
                });
        }

        function applyGeometry() {
            if (picker.anchorField === null)
                return;
            const g = picker.resolvePopupGeometry(picker.anchorField);
            picker.x = g.x;
            picker.y = g.y;
            picker.height = g.h;
        }

        function openBelow(field) {
            picker.shownYear = picker.selected.getFullYear();
            picker.shownMonth = picker.selected.getMonth();
            picker.anchorField = field;
            picker.open();
        }

        // Before the show and again once open: the calendar measures itself only on its first
        // show (as the state chooser below says), as AppComboBox does.
        onAboutToShow: picker.applyGeometry()
        onOpened: picker.applyGeometry()

        // The window can change size with the calendar open (PR #18 review): resolve again.
        Connections {
            target: picker.parent
            enabled: picker.opened
            function onWidthChanged() {
                picker.applyGeometry();
            }
            function onHeightChanged() {
                picker.applyGeometry();
            }
        }

        function stepMonth(step) {
            const first = new Date(picker.shownYear, picker.shownMonth + step, 1);
            picker.shownYear = first.getFullYear();
            picker.shownMonth = first.getMonth();
        }

        function sameDay(first, second) {
            return first.getFullYear() === second.getFullYear() && first.getMonth() === second.getMonth() && first.getDate() === second.getDate();
        }

        objectName: "analyticsDatePicker"
        parent: Overlay.overlay
        padding: Theme.cardPadding
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: Rectangle {
            color: Theme.panelRaised
            border.color: Theme.border
            radius: Theme.radius
        }

        contentItem: ColumnLayout {
            spacing: Theme.gap

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.gap

                IconButton {
                    objectName: "analyticsDatePickerPrevious"
                    symbol: "chevron-left"
                    hint: qsTr("Mês anterior")
                    onClicked: picker.stepMonth(-1)
                }
                Label {
                    objectName: "analyticsDatePickerTitle"
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    text: picker.monthNames[picker.shownMonth] + " " + String(picker.shownYear)
                    color: Theme.text
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeBody
                    font.bold: true
                }
                IconButton {
                    objectName: "analyticsDatePickerNext"
                    symbol: "chevron-right"
                    hint: qsTr("Próximo mês")
                    onClicked: picker.stepMonth(1)
                }
            }
            GridLayout {
                columns: 2
                columnSpacing: Theme.gap
                rowSpacing: Theme.spacingSm

                Label {
                    text: qsTr("Sem.")
                    color: Theme.mutedText
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeCaption
                    horizontalAlignment: Text.AlignHCenter
                }
                DayOfWeekRow {
                    Layout.fillWidth: true
                    locale: picker.calendarLocale
                    delegate: Label {
                        required property string shortName

                        text: shortName
                        color: Theme.mutedText
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeCaption
                        horizontalAlignment: Text.AlignHCenter
                    }
                }
                WeekNumberColumn {
                    Layout.fillHeight: true
                    month: picker.shownMonth
                    year: picker.shownYear
                    locale: picker.calendarLocale
                    delegate: Label {
                        required property int weekNumber

                        text: String(weekNumber)
                        color: Theme.mutedText
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeCaption
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                }
                MonthGrid {
                    id: monthGrid

                    objectName: "analyticsDatePickerMonth"
                    Layout.preferredWidth: Theme.controlHeight * 7
                    Layout.preferredHeight: Theme.controlHeight * 6
                    month: picker.shownMonth
                    year: picker.shownYear
                    locale: picker.calendarLocale
                    onClicked: date => {
                        picker.picked(date);
                        picker.close();
                    }
                    delegate: Label {
                        id: dayLabel

                        required property var model
                        readonly property bool chosen: picker.sameDay(model.date, picker.selected)

                        text: String(model.day)
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeBody
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        opacity: model.month === monthGrid.month ? 1 : 0.45
                        color: chosen ? Theme.readableText(Theme.accent, Theme.accentText) : Theme.text
                        background: Rectangle {
                            color: dayLabel.chosen ? Theme.accent : "transparent"
                            radius: Theme.radiusSoft
                        }
                    }
                }
            }
        }
    }

    // A date of the period as dd/mm/aaaa; a click, Space, Enter, the down arrow or the arrow icon
    // opens the calendar of its month; the day picked comes out by picked.
    component DateField: AppTextField {
        id: dateField

        required property date day
        required property var monthNames
        signal picked(date chosen)

        function openCalendar() {
            if (!dateField.enabled)
                return;
            datePicker.selected = dateField.day;
            datePicker.openBelow(dateField);
        }

        readOnly: true
        text: Qt.formatDate(dateField.day, "dd/MM/yyyy")
        rightPadding: dateArrow.width + Theme.spacingSm * 2
        color: enabled ? Theme.text : Theme.mutedText
        Keys.onSpacePressed: dateField.openCalendar()
        Keys.onReturnPressed: dateField.openCalendar()
        Keys.onDownPressed: dateField.openCalendar()

        TapHandler {
            onTapped: dateField.openCalendar()
        }
        IconButton {
            id: dateArrow

            anchors.right: parent.right
            anchors.rightMargin: Theme.spacingSm
            anchors.verticalCenter: parent.verticalCenter
            symbol: "chevron-down"
            hint: qsTr("Abrir o calendário")
            small: true
            enabled: dateField.enabled
            onClicked: dateField.openCalendar()
        }
        DatePicker {
            id: datePicker

            monthNames: dateField.monthNames
            onPicked: chosen => dateField.picked(chosen)
        }
    }

    function warningValue() {
        if (customWarningField.text.trim().length === 0)
            return undefined;
        const value = Number(customWarningField.text);
        return Number.isInteger(value) && value >= 0 && value <= root.analyticsViewModel.maxWarningWindowDays ? value : undefined;
    }

    // Over the whole period a person's name carries no sector: the sector with most of the
    // person's SSAs, so the order of the axis does not change it (audit 2026-12-01 night, N2).
    function legendEntriesWithSector() {
        return customChart.legendEntries.map((entry, seriesIndex) => {
            let sector = "";
            let most = 0;
            for (let categoryIndex = 0; categoryIndex < customChart.categories.length; ++categoryIndex) {
                const value = customChart.valueAt(seriesIndex, categoryIndex);
                if (value > most) {
                    most = value;
                    sector = String(customChart.categories[categoryIndex]);
                }
            }
            return Object.assign({
                "sector": sector
            }, entry);
        });
    }

    function requestSelection() {
        const selection = {
            "metric": root.metricIndex,
            "firstYear": root.firstYear,
            "firstWeek": root.firstWeek,
            "lastYear": root.lastYear,
            "lastWeek": root.lastWeek,
            "grain": root.grainIndex,
            "breakdownDivision": root.breakdownDivision,
            "breakdownSector": root.breakdownSector,
            "breakdownPerson": root.breakdownPerson,
            "personRole": root.personRoleIndex,
            // The three lists always filter, whatever the breakdown (assumed reading of owner item
            // 4, owner questionnaire 2, block E1 (b)).
            "divisions": root.selectedDivisions,
            "sectors": root.selectedSectors,
            "people": root.selectedPeople,
            "categorySort": root.categorySortIndex,
            "includeEmptySelections": root.includeEmptyPeople
        };
        // Only the deadline metric reads the window: in any other request a window saved on the
        // Painel would change the request and clear its chart (review R2-09 2026-12-09).
        const warning = root.warningValue();
        if (root.requiresWarning && warning !== undefined)
            selection.warningWindowDays = warning;
        const states = root.supportsStateFilter ? root.typedStateCodes : [];
        if (states.length > 0)
            selection.states = states;
        return selection;
    }

    function setStateFilterText(text) {
        root.stateFilterText = text;
        root.invalidateCustomChart();
    }

    // A pick in the list rewrites the field with the codes it already had plus or minus that one.
    function toggleStateCode(code, selected) {
        const others = root.typedStateCodes.filter(typed => typed !== code);
        root.setStateFilterText((selected ? others.concat([code]) : others).join(", "));
    }

    function stateKey() {
        return root.supportsStateFilter ? root.typedStateCodes.join(",") : "";
    }

    // Owner 2026-12-08 (questionnaire item 24): the lists of an event metric follow its states.
    // Assumed reading: they are asked when the edit ends (the field loses the focus, Enter, the
    // list closes), not on every key, and not while a typed code is unknown.
    function commitStateFilter() {
        if (root.unknownStateCodes.length > 0 || root.stateKey() === root.listedStateKey)
            return false;
        return root.invalidateCustomAnalysisIfActive();
    }

    function endQuickPreset() {
        root.quickPresetWaitingForDimensions = false;
    }

    function requestDimensions() {
        // This request is the one a stepped year or week waited for.
        typedPeriodLists.stop();
        root.listedStateKey = root.stateKey();
        return root.analyticsViewModel.requestDimensionValues(root.requestSelection());
    }

    function refreshDimensions() {
        // Any new refresh (a manual change, a cancel and retry) ends a pending preset; the
        // preset sets its wait only after its own refresh.
        root.endQuickPreset();
        return root.requestDimensions();
    }

    // Any manual change (a person, the sort) also ends a pending quick preset, so its late
    // dimensions do not overwrite the pick.
    function invalidateCustomChart() {
        root.endQuickPreset();
        root.analyticsViewModel.clearCustomSeries();
    }

    // Returns whether it asked for the dimensions; a form never opened asks when it opens.
    function invalidateCustomAnalysisIfActive() {
        root.invalidateCustomChart();
        return (root.active || root.initialDimensionsRequested) && root.refreshDimensions();
    }

    function invalidateCustomAnalysis() {
        root.invalidateCustomChart();
        return root.refreshDimensions();
    }

    function runAnalysis() {
        if (!root.canAnalyze)
            return false;
        return root.analyticsViewModel.requestCustomSeries(root.requestSelection());
    }

    function toggleValue(values, value, selected) {
        const next = values.slice();
        const index = next.indexOf(value);
        if (selected && index < 0)
            next.push(value);
        else if (!selected && index >= 0)
            next.splice(index, 1);
        return next;
    }

    // Owner 2026-12-08 (questionnaire item 4, nothing deleted without a warning) and 2026-12-03
    // ("Ano ate agora" stops clearing). Assumed reading (coordinator), pending owner
    // questionnaire A-Q3: a pick in one list never clears another. A sector or person the new
    // lists lack stays checked, shown as without data (the look: design recommendation, pending
    // owner questionnaire A-Q1).
    function setDivision(value, selected) {
        root.selectedDivisions = root.toggleValue(root.selectedDivisions, value, selected);
        return root.invalidateCustomAnalysis();
    }

    function setSector(value, selected) {
        root.selectedSectors = root.toggleValue(root.selectedSectors, value, selected);
        return root.invalidateCustomAnalysis();
    }

    function setPerson(value, selected) {
        root.selectedPeople = root.toggleValue(root.selectedPeople, value, selected);
        root.invalidateCustomChart();
        return true;
    }

    function selectDivision(value) {
        return root.setDivision(value, true);
    }

    function selectSector(value) {
        return root.setSector(value, true);
    }

    function selectPerson(value) {
        return root.setPerson(value, true);
    }

    // The one way to change the breakdown: the three boxes, the quick reports and the tests use
    // it. It asks for no lists: they do not depend on the breakdown.
    function setBreakdown(division, sector, person) {
        root.breakdownDivision = division;
        root.breakdownSector = sector;
        root.breakdownPerson = person;
        root.invalidateCustomChart();
    }

    // Owner 2026-12-08 (item 4): nothing deleted without a warning. Assumed reading: a new metric
    // or person role keeps the divisions, sectors and people chosen; the ones its lists do not
    // have stay checked, shown as without data (the look: design recommendation, pending owner
    // questionnaire A-Q1).
    function changeMetric(index) {
        metricCombo.currentIndex = index;
        return root.invalidateCustomAnalysis();
    }

    function changePersonRole(index) {
        roleCombo.currentIndex = index;
        return root.invalidateCustomAnalysis();
    }

    function setMetricIndex(index) {
        return root.changeMetric(index);
    }

    // Returns whether it asked for the dimensions. A stepped field (the year of the month) asks
    // for them when the steps stop.
    function applyPeriod(period, scope, stepped) {
        root.firstDayDraft = null;
        root.lastDayDraft = null;
        root.periodScope = scope === undefined ? 0 : scope;
        root.periodYear = period.year;
        // Owner 2026-12-08 (item 4): screen and filtered data agree. Assumed reading: a month is
        // shown only when the range is that month; one week and twelve months show none, as a
        // typed range does.
        root.periodMonth = root.periodScope === 2 ? period.month : 0;
        root.firstYear = period.firstYear;
        root.firstWeek = period.firstWeek;
        root.lastYear = period.lastYear;
        root.lastWeek = period.lastWeek;
        return stepped === true ? root.onPeriodStepped() : root.onPeriodEdited();
    }

    function onPeriodEdited() {
        return root.invalidateCustomAnalysisIfActive();
    }

    // The chart of the old range leaves now; the lists are asked once, by typedPeriodLists.
    function onPeriodStepped() {
        root.invalidateCustomChart();
        typedPeriodLists.restart();
        return false;
    }

    // Owner 2026-12-01, no contradictory choices: a year or week typed by hand is no longer the
    // month the combo showed, so the combo shows none and its year follows the final year.
    function onRangeTyped() {
        // A day picked and not applied gives way to the range typed (or applied) now.
        root.firstDayDraft = null;
        root.lastDayDraft = null;
        root.periodScope = 0;
        root.periodMonth = 0;
        root.periodYear = root.lastYear;
        root.onPeriodStepped();
    }

    // The ISO reference month of the current week, from its first ISO week (the week of its first
    // Thursday) up to the current week.
    function currentMonthToDate() {
        const current = root.analyticsViewModel.currentIsoWeekSelection();
        const month = root.analyticsViewModel.isoMonthSelection(current.year, current.month);
        return {
            year: month.year,
            month: month.month,
            firstYear: month.firstYear,
            firstWeek: month.firstWeek,
            lastYear: current.lastYear,
            lastWeek: current.lastWeek
        };
    }

    // Owner 2026-12-09 (Mes inicial / Mes final): from the first ISO week of the first month to
    // the last ISO week of the last month. The running month and any later one end at the current
    // week (before 2026-12-09 a later month silently became the last complete one). A start after
    // the end moves the other end with it. One month is the month scope; more months, a typed
    // range.
    function applyMonthRange(firstYearValue, firstMonthValue, lastYearValue, lastMonthValue, editedFirst) {
        const current = root.currentMonthToDate();
        const currentKey = current.year * 12 + current.month;
        let firstKey = Math.min(firstYearValue * 12 + firstMonthValue, currentKey);
        let lastKey = Math.min(lastYearValue * 12 + lastMonthValue, currentKey);
        if (firstKey > lastKey) {
            if (editedFirst)
                lastKey = firstKey;
            else
                firstKey = lastKey;
        }
        const yearOf = key => Math.floor((key - 1) / 12);
        const monthOf = key => (key - 1) % 12 + 1;
        const first = root.analyticsViewModel.isoMonthSelection(yearOf(firstKey), monthOf(firstKey));
        const last = lastKey === currentKey ? current : root.analyticsViewModel.isoMonthSelection(yearOf(lastKey), monthOf(lastKey));
        root.applyPeriod({
            year: yearOf(lastKey),
            month: monthOf(lastKey),
            firstYear: first.firstYear,
            firstWeek: first.firstWeek,
            lastYear: last.lastYear,
            lastWeek: last.lastWeek
        }, firstKey === lastKey ? 2 : 0, true);
    }

    // "Ano ate agora" leaves month 0: a year change then starts at January instead of failing.
    // Two arguments: tests call it from C++, where the count must match.
    function applySelectedMonth(year, month) {
        const shown = month >= 1 ? month : 1;
        root.applyMonthRange(year, shown, year, shown, true);
    }

    // Owner 2026-12-09 ("Selecionar via calendario"): a day picked sets the first or the last
    // week to its ISO week; the other end stays, and a start after the end moves it along.
    function applyDateRange(firstDay, lastDay) {
        let first = firstDay ? root.analyticsViewModel.isoWeekOfDate(firstDay) : {
            year: root.firstYear,
            week: root.firstWeek
        };
        let last = lastDay ? root.analyticsViewModel.isoWeekOfDate(lastDay) : {
            year: root.lastYear,
            week: root.lastWeek
        };
        if (first.year === undefined || last.year === undefined)
            return;
        if (first.year * 100 + first.week > last.year * 100 + last.week) {
            if (firstDay)
                last = first;
            else
                first = last;
        }
        root.firstYear = first.year;
        root.firstWeek = first.week;
        root.lastYear = last.year;
        root.lastWeek = last.week;
        root.onRangeTyped();
    }

    // The month of an ISO week (the month of its Thursday), January when the week is not one.
    function weekMonth(year, week) {
        const days = root.analyticsViewModel.isoWeekDays(year, week);
        return days && days.month ? days.month : 1;
    }

    // The Monday or the Sunday of an ISO week; today when the week is not one.
    function weekDay(year, week, which) {
        const days = root.analyticsViewModel.isoWeekDays(year, week);
        return days && days[which] ? days[which] : new Date();
    }

    // A typed month: its short name ("nov", "Nov") or its number; anything else keeps the month.
    function monthFromText(text, fallback) {
        const typed = text.trim().toLowerCase();
        const byName = root.monthAbbreviations.findIndex(name => name.toLowerCase() === typed);
        if (byName >= 0)
            return byName + 1;
        const number = parseInt(typed, 10);
        return number >= 1 && number <= 12 ? number : fallback;
    }

    // The four period shortcuts follow one rule, the one the owner gave "Ano ate agora" on
    // 2026-12-03: they keep the divisions, sectors and people chosen, and the lists of the new
    // period fill the sectors and people the breakdown needs when none of them is chosen.
    // Design recommendation, pending owner questionnaire A (section 3.2, point 5): the other
    // three shortcuts only changed the period before.
    function applyPeriodShortcut(period, scope) {
        // Waits only for lists it asked for: a form never opened asks none.
        root.quickPresetWaitingForDimensions = root.applyPeriod(period, scope) && (root.breakdownSector || root.breakdownPerson);
        root.periodShortcutWaiting = root.quickPresetWaitingForDimensions;
    }

    function applyCurrentMonthToDate() {
        root.applyPeriodShortcut(root.currentMonthToDate(), 2);
    }

    function applyLastMonth() {
        root.applyPeriodShortcut(root.analyticsViewModel.currentIsoMonthSelection(), 2);
    }

    function applyLastTwelveMonths() {
        root.applyPeriodShortcut(root.analyticsViewModel.lastTwelveIsoMonthsSelection(), 3);
    }

    function applyYearToDate() {
        root.applyPeriodShortcut(root.analyticsViewModel.yearToDateSelection(), 1);
    }

    // "Selecionar todas" adds the values the search shows and keeps the checked ones it hides.
    function withAllShown(chosen, shown) {
        return chosen.filter(value => shown.indexOf(value) < 0).concat(shown);
    }

    // Each list clears only itself (assumed reading of owner item 4, pending owner questionnaire
    // A-Q3).
    function selectAllDivisions() {
        root.selectedDivisions = root.withAllShown(root.selectedDivisions, root.filteredDimensionList("divisions", root.divisionSearchText));
        root.invalidateCustomAnalysis();
    }

    function clearDivisions() {
        root.selectedDivisions = [];
        root.invalidateCustomAnalysis();
    }

    function selectAllSectors() {
        root.selectedSectors = root.withAllShown(root.selectedSectors, root.filteredDimensionList("sectors", root.sectorSearchText));
        root.invalidateCustomAnalysis();
    }

    function clearSectors() {
        root.selectedSectors = [];
        root.invalidateCustomAnalysis();
    }

    function selectAllPeople() {
        root.selectedPeople = root.withAllShown(root.selectedPeople, root.filteredDimensionList("people", root.peopleSearchText));
        root.invalidateCustomChart();
    }

    function clearPeople() {
        root.selectedPeople = [];
        root.invalidateCustomChart();
    }

    // The quick reports keep the divisions and sectors the user chose (owner 2026-12-01). Each
    // configure function returns whether it asked for the dimensions.
    // Owner 2026-12-08 (questionnaire item 5): three boxes. Spec B 3.5 (assumed reading, not
    // asked to the owner): the reports by area check only the sector box; the reports by person
    // check the sector and the person boxes.
    function configureOverdueByArea() {
        metricCombo.currentIndex = 8;
        grainCombo.currentIndex = 0;
        root.setBreakdown(false, true, false);
        return root.invalidateCustomAnalysis();
    }

    // The executed reports, as executor. A period replaces the one shown; without one the period
    // shown stays.
    function configureExecuted(withPerson, period, scope) {
        metricCombo.currentIndex = 1;
        grainCombo.currentIndex = 0;
        root.setBreakdown(false, true, withPerson);
        roleCombo.currentIndex = 2;
        return period === undefined ? root.invalidateCustomAnalysis() : root.applyPeriod(period, scope);
    }

    function isoWeekLabel(year, week) {
        return String(year) + String(week).padStart(2, "0");
    }

    // A preset only fills the selection; the user starts the analysis, which can be slow. Every
    // report puts the people aside, as before 2026-12-08: the lists always filter, so people left
    // from another report would narrow a report by area unseen (review R2-01 2026-12-09; design
    // choice, not asked to the owner, questionnaire 2 block E1). A report by person fills them
    // again from its lists.
    // Owner 2026-12-09: a quick report never picks a division or a sector by itself; with nothing
    // chosen it covers them all (before, it started on a default division and sector, "SMMU e
    // MMU1", a defect the owner named).
    function applyQuickPreset(configureFn) {
        root.selectedPeople = [];
        // Only the dimensions the preset asked for complete the selection, in
        // onDimensionValuesChanged; a form that asked nothing does not take a later result.
        root.quickPresetWaitingForDimensions = configureFn();
        root.periodShortcutWaiting = false;
    }

    function isSelected(values, value) {
        return values.indexOf(value) >= 0;
    }

    function dimensionList(key) {
        const values = root.analyticsViewModel.dimensionValues;
        return values && values[key] ? values[key] : [];
    }

    function organizationalUnitLabel(value) {
        return root.analyticsViewModel.organizationalUnitLabel(String(value));
    }

    function matchesQuery(value, query) {
        const normalized = query.trim().toLocaleLowerCase();
        return normalized.length === 0 || root.organizationalUnitLabel(value).toLocaleLowerCase().includes(normalized);
    }

    function filteredDimensionList(key, query) {
        return root.dimensionList(key).filter(value => root.matchesQuery(value, query));
    }

    // Owner 2026-12-08 (questionnaire item 4): a checked value the lists of this period and
    // metric lack stays checked and on screen.
    // Design recommendation, pending owner questionnaire A-Q1: first in its list.
    function listedValues(key, selected, query) {
        const listed = root.dimensionList(key);
        const missing = selected.filter(value => listed.indexOf(value) < 0 && root.matchesQuery(value, query));
        return missing.concat(root.filteredDimensionList(key, query));
    }

    function withoutData(key, value) {
        return root.listsReady && root.dimensionList(key).indexOf(value) < 0;
    }

    function ensureDimensions() {
        if (!root.active || root.initialDimensionsRequested)
            return;
        root.initialDimensionsRequested = true;
        root.refreshDimensions();
    }

    onActiveChanged: root.ensureDimensions()

    Connections {
        target: root.analyticsViewModel

        // An import cleared the lists; a closed window asks again when it opens.
        function onInvalidated() {
            root.endQuickPreset();
            root.initialDimensionsRequested = false;
            if (root.Window.window !== null && root.Window.window.visible)
                root.ensureDimensions();
        }

        function onWarningWindowDaysChanged() {
            // A number typed here is for this analysis alone: only the saved one is replaced.
            const before = root.savedWarningText;
            root.readSavedWarning();
            if (customWarningField.text === before)
                customWarningField.text = root.savedWarningText;
        }

        function onDimensionValuesChanged() {
            // Cleared lists (import, database switch) are not a result; their reload is.
            if (Object.keys(root.analyticsViewModel.dimensionValues).length === 0)
                return;
            // Owner 2026-12-08 (questionnaire item 4): nothing deleted without a warning, so new
            // lists never uncheck a value. Design choice 2026-12-08, not asked to the owner: only
            // a waiting quick report completes the selection.
            if (!root.quickPresetWaitingForDimensions)
                return;
            // Owner 2026-12-09: no default scope any more; the divisions and sectors chosen stay
            // as they are, and a value the new lists lack stays checked and says so (item 4).
            root.quickPresetWaitingForDimensions = false;
            if (root.breakdownSector && root.selectedSectors.length === 0)
                root.selectedSectors = root.dimensionList("sectors").slice();
            // A report by person cleared the people before asking; the period shortcuts kept them.
            if (root.breakdownPerson && root.selectedPeople.length === 0)
                root.selectedPeople = root.dimensionList("people").slice();
        }

        function onCanceled() {
            root.endQuickPreset();
        }
    }

    // The choices kept in Preferencias (ports::kAnalyticsOptions); none in the tests of this tab
    // alone. At opening also the period (the shortcuts above, "Ultimo mes" first). Later, a
    // change made in Preferencias with the window open drops the old chart (requestKey) and, for
    // the metric, the grain or the role, asks the lists again, as the same change made here does.
    function applyOptions(atOpening) {
        const options = root.options;
        if (options.metric === undefined)
            return;
        const listsChange = options.metric !== root.metricIndex || options.grain !== root.grainIndex || options.person_role !== root.personRoleIndex;
        if (atOpening && options.custom_period === 1)
            root.applyPeriod(root.currentMonthToDate(), 2);
        else if (atOpening && options.custom_period === 2)
            root.applyPeriod(root.analyticsViewModel.lastTwelveIsoMonthsSelection(), 3);
        else if (atOpening && options.custom_period === 3)
            root.applyPeriod(root.analyticsViewModel.yearToDateSelection(), 1);
        metricCombo.currentIndex = options.metric;
        grainCombo.currentIndex = options.grain;
        roleCombo.currentIndex = options.person_role;
        sortCombo.currentIndex = options.category_sort;
        legendCombo.currentIndex = options.legend;
        quickReportsMode.currentIndex = options.quick_reports;
        root.breakdownDivision = options.breakdown_division === 1;
        root.breakdownSector = options.breakdown_sector === 1;
        root.breakdownPerson = options.breakdown_person === 1;
        root.hideZeroCategories = options.hide_zero_categories === 1;
        root.hideZeroSeries = options.hide_zero_series === 1;
        root.includeEmptyPeople = options.include_empty_people === 1;
        root.listZeroValues = options.list_zero_values === 1;
        customChart.tableVisible = options.chart_table === 1;
        if (!atOpening && listsChange)
            root.invalidateCustomAnalysisIfActive();
    }

    function readSavedWarning() {
        const value = root.analyticsViewModel.warningWindowDays;
        root.savedWarningText = value === undefined || value === null ? "" : String(value);
    }

    Component.onCompleted: {
        root.readSavedWarning();
        customWarningField.text = root.savedWarningText;
        if (!root.metricInitialized) {
            root.metricInitialized = true;
            metricCombo.currentIndex = 1;
        }
        root.applyOptions(true);
        root.optionsApplied = true;
    }

    Flickable {
        id: customFlick

        objectName: "analyticsCustomFlick"
        anchors.fill: parent
        contentWidth: width
        contentHeight: contentColumn.implicitHeight
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        ScrollBar.vertical: ScrollBar {}

        ColumnLayout {
            id: contentColumn

            width: customFlick.width
            spacing: Theme.cardGap

            // Owner 2026-12-01: the form is three areas in this order: period, metrics, quick
            // reports. In the period the years come first, then the month, then the weeks.
            ColumnLayout {
                Layout.fillWidth: true
                Layout.margins: Theme.gap
                Layout.bottomMargin: 0
                spacing: Theme.cardGap

                // Owner 2026-12-09: the period box (fields and shortcuts) and the SOM/ISO calendar
                // at its right, as high; the calendar goes under it when the row does not hold both.
                GridLayout {
                    id: periodRow

                    objectName: "analyticsCustomPeriodRow"
                    Layout.fillWidth: true
                    columns: root.periodCalendarBeside ? 2 : 1
                    columnSpacing: Theme.cardGap
                    rowSpacing: Theme.cardGap

                    AreaBox {
                        id: periodArea

                        objectName: "analyticsCustomPeriodArea"
                        Layout.fillWidth: false
                        Layout.preferredWidth: root.periodAreaWidth
                        Layout.alignment: Qt.AlignTop
                        title: qsTr("Período")
                        help: root.periodHelp

                        // Owner 2026-12-09: the fields and, beside them, the shortcuts in a box of
                        // their own inside the period box (under the fields in a narrow window).
                        GridLayout {
                            objectName: "analyticsCustomPeriodContent"
                            columns: root.periodShortcutsBeside ? 2 : 1
                            columnSpacing: Theme.spacingLg * 2
                            rowSpacing: Theme.gap

                            ColumnLayout {
                                Layout.alignment: Qt.AlignTop
                                spacing: Theme.gap

                                // Each line: a label, a field, a second label and a second field,
                                // in the same columns; Theme.gap from a label to its field,
                                // Theme.spacingLg between the two pairs. Owner 2026-12-09: the dates
                                // are the first line ("deveria estar como primeira opcao"), always
                                // open to a pick; the Enter button applies the days picked.
                                GridLayout {
                                    objectName: "analyticsCustomPeriodGrid"
                                    columns: 4
                                    columnSpacing: Theme.gap
                                    rowSpacing: Theme.gap

                                    FormLabel {
                                        id: firstDateLabel

                                        text: qsTr("Data inicial")
                                    }
                                    DateField {
                                        id: firstDateField

                                        objectName: "analyticsCustomFirstDate"
                                        Layout.preferredWidth: root.periodColumnWidth
                                        day: root.firstDayDraft ?? root.firstDate
                                        monthNames: root.monthNames
                                        onPicked: chosen => root.firstDayDraft = chosen
                                    }
                                    FormLabel {
                                        id: lastDateLabel

                                        Layout.leftMargin: Theme.spacingLg - Theme.gap
                                        Layout.alignment: Qt.AlignLeft | Qt.AlignVCenter
                                        text: qsTr("Data final")
                                    }
                                    RowLayout {
                                        spacing: Theme.gap

                                        DateField {
                                            objectName: "analyticsCustomLastDate"
                                            Layout.preferredWidth: root.periodColumnWidth
                                            day: root.lastDayDraft ?? root.lastDate
                                            monthNames: root.monthNames
                                            onPicked: chosen => root.lastDayDraft = chosen
                                        }
                                        IconButton {
                                            id: applyDatesButton

                                            objectName: "analyticsCustomApplyDates"
                                            symbol: "enter"
                                            hint: qsTr("Aplicar as datas")
                                            enabled: root.firstDayDraft !== null || root.lastDayDraft !== null
                                            onClicked: root.applyDateRange(root.firstDayDraft, root.lastDayDraft)
                                        }
                                    }

                                    FormLabel {
                                        id: firstYearLabel

                                        text: qsTr("Ano inicial")
                                    }
                                    AppSpinBox {
                                        id: firstYearField

                                        objectName: "analyticsCustomFirstYear"
                                        Layout.preferredWidth: root.periodColumnWidth
                                        from: 2000
                                        to: 2200
                                        locale: Qt.locale("C")
                                        modelValue: root.firstYear
                                        editable: true
                                        onValueModified: {
                                            root.firstYear = value;
                                            // Not every year has a week 53.
                                            root.firstWeek = Math.min(root.firstWeek, root.analyticsViewModel.isoWeeksInYear(value));
                                            root.onRangeTyped();
                                        }
                                    }
                                    FormLabel {
                                        id: lastYearLabel

                                        Layout.leftMargin: Theme.spacingLg - Theme.gap
                                        Layout.alignment: Qt.AlignLeft | Qt.AlignVCenter
                                        text: qsTr("Ano final")
                                    }
                                    AppSpinBox {
                                        objectName: "analyticsCustomLastYear"
                                        Layout.preferredWidth: root.periodColumnWidth
                                        from: 2000
                                        to: 2200
                                        locale: Qt.locale("C")
                                        modelValue: root.lastYear
                                        editable: true
                                        onValueModified: {
                                            root.lastYear = value;
                                            root.lastWeek = Math.min(root.lastWeek, root.analyticsViewModel.isoWeeksInYear(value));
                                            root.onRangeTyped();
                                        }
                                    }

                                    // Owner 2026-12-09: "Mes inicial" and "Mes final" in place of
                                    // the month with side arrows, exactly as wide as a year with the
                                    // same up and down arrows, showing the short month name.
                                    FormLabel {
                                        id: firstMonthLabel

                                        text: qsTr("Mês inicial")
                                    }
                                    AppSpinBox {
                                        objectName: "analyticsCustomMonthStart"
                                        Layout.preferredWidth: root.periodColumnWidth
                                        from: 1
                                        to: 12
                                        modelValue: root.firstMonth
                                        editable: true
                                        textFromValue: (value, locale) => root.monthAbbreviations[value - 1] ?? ""
                                        valueFromText: (text, locale) => root.monthFromText(text, root.firstMonth)
                                        validator: RegularExpressionValidator {
                                            regularExpression: /[A-Za-z]{0,3}|[0-9]{1,2}/
                                        }
                                        // Stepped by the arrows or the wheel: the lists wait for the
                                        // steps to stop (spec D 10a).
                                        onValueModified: root.applyMonthRange(root.firstYear, value, root.lastYear, root.lastMonth, true)
                                    }
                                    FormLabel {
                                        id: lastMonthLabel

                                        Layout.leftMargin: Theme.spacingLg - Theme.gap
                                        Layout.alignment: Qt.AlignLeft | Qt.AlignVCenter
                                        text: qsTr("Mês final")
                                    }
                                    AppSpinBox {
                                        objectName: "analyticsCustomMonthEnd"
                                        Layout.preferredWidth: root.periodColumnWidth
                                        from: 1
                                        to: 12
                                        modelValue: root.lastMonth
                                        editable: true
                                        textFromValue: (value, locale) => root.monthAbbreviations[value - 1] ?? ""
                                        valueFromText: (text, locale) => root.monthFromText(text, root.lastMonth)
                                        validator: RegularExpressionValidator {
                                            regularExpression: /[A-Za-z]{0,3}|[0-9]{1,2}/
                                        }
                                        onValueModified: root.applyMonthRange(root.firstYear, root.firstMonth, root.lastYear, value, false)
                                    }

                                    FormLabel {
                                        id: firstWeekLabel

                                        text: qsTr("Semana inicial")
                                    }
                                    AppSpinBox {
                                        objectName: "analyticsCustomFirstWeek"
                                        Layout.preferredWidth: root.periodColumnWidth
                                        from: 1
                                        to: root.analyticsViewModel.isoWeeksInYear(root.firstYear)
                                        modelValue: root.firstWeek
                                        editable: true
                                        onValueModified: {
                                            root.firstWeek = value;
                                            root.onRangeTyped();
                                        }
                                    }
                                    FormLabel {
                                        id: lastWeekLabel

                                        Layout.leftMargin: Theme.spacingLg - Theme.gap
                                        Layout.alignment: Qt.AlignLeft | Qt.AlignVCenter
                                        text: qsTr("Semana final")
                                    }
                                    AppSpinBox {
                                        objectName: "analyticsCustomLastWeek"
                                        Layout.preferredWidth: root.periodColumnWidth
                                        from: 1
                                        to: root.analyticsViewModel.isoWeeksInYear(root.lastYear)
                                        modelValue: root.lastWeek
                                        editable: true
                                        onValueModified: {
                                            root.lastWeek = value;
                                            root.onRangeTyped();
                                        }
                                    }
                                }

                                // Owner 2026-12-09: the ISO text stays, said right ("de sua quinta
                                // feira??? de qual delas?"). Owner 2026-12-10 (P158 c): only the
                                // text of the weeks and their Thursday, the explanation behind the
                                // "?" of "Periodo". The words are a design choice: the Thursday of
                                // the first week and of the last, by date.
                                FormLabel {
                                    id: isoRangeSummary

                                    objectName: "analyticsCustomIsoRangeSummary"
                                    Layout.preferredWidth: root.periodFieldsWidth
                                    text: qsTr("Semanas ISO de %1 a %2, quintas-feiras de %3 a %4.").arg(root.isoWeekLabel(root.firstYear, root.firstWeek)).arg(root.isoWeekLabel(root.lastYear, root.lastWeek)).arg(Qt.formatDate(root.firstThursday, "dd/MM/yyyy")).arg(Qt.formatDate(root.lastThursday, "dd/MM/yyyy"))
                                    color: Theme.mutedText
                                    wrapMode: Text.Wrap
                                }
                            }

                            // Owner 2026-12-09 ("apagou a caixa interna dos atalhos de periodo"):
                            // the four shortcuts in a box of their own inside the period box, one
                            // width, with what each one selects behind the "?".
                            AreaBox {
                                objectName: "analyticsCustomPeriodShortcutsArea"
                                Layout.fillWidth: false
                                Layout.preferredWidth: root.periodShortcutsBoxWidth
                                Layout.alignment: Qt.AlignTop
                                color: Theme.panelRaised
                                title: qsTr("Atalhos")
                                help: root.shortcutsHelp

                                ActionButton {
                                    id: yearToDateButton

                                    objectName: "analyticsCustomYearToDate"
                                    Layout.preferredWidth: root.periodShortcutWidth
                                    text: qsTr("Ano até agora")
                                    secondary: true
                                    onClicked: root.applyYearToDate()
                                }
                                ActionButton {
                                    id: lastTwelveMonthsButton

                                    objectName: "analyticsCustomLastTwelveMonths"
                                    Layout.preferredWidth: root.periodShortcutWidth
                                    text: qsTr("Últimos 12 meses")
                                    secondary: true
                                    onClicked: root.applyLastTwelveMonths()
                                }
                                ActionButton {
                                    id: lastMonthButton

                                    objectName: "analyticsCustomLastMonth"
                                    Layout.preferredWidth: root.periodShortcutWidth
                                    text: qsTr("Último mês")
                                    secondary: true
                                    onClicked: root.applyLastMonth()
                                }
                                ActionButton {
                                    id: currentMonthToDateButton

                                    objectName: "analyticsCustomCurrentMonthToDate"
                                    Layout.preferredWidth: root.periodShortcutWidth
                                    text: qsTr("Mês atual até agora")
                                    secondary: true
                                    onClicked: root.applyCurrentMonthToDate()
                                }
                            }
                        }
                    }

                    // Owner 2026-12-09: the SOM/ISO calendar always shown, at the right of the
                    // period and as high as it, with a scroll bar; under it in a narrow window.
                    AreaBox {
                        id: isoMonthCalendar

                        objectName: "analyticsIsoMonthCalendar"
                        property var months: root.analyticsViewModel.isoYearCalendar(root.lastYear)

                        Layout.fillWidth: true
                        Layout.preferredHeight: periodArea.height
                        // Owner 2026-12-09: release minimumWidth when stacked below Periodo so
                        // narrow windows never clip the right edge.
                        Layout.minimumWidth: root.periodCalendarBeside ? root.isoCalendarMinWidth : 0
                        Layout.alignment: Qt.AlignTop
                        title: qsTr("Calendário SOM/ISO %1").arg(root.lastYear)
                        // Owner 2026-12-09 (rule 89, review): the note behind the "?".
                        help: qsTr("Semanas SOM: segunda a domingo; o mês ISO é definido pela quinta-feira. Feriados e dias-ponte SOM não carregados.")

                        Flickable {
                            id: isoCalendarFlick

                            objectName: "analyticsIsoMonthCalendarFlick"
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            contentWidth: width
                            contentHeight: isoCalendarColumn.implicitHeight
                            boundsBehavior: Flickable.StopAtBounds
                            clip: true
                            // Shown whenever the months do not all fit.
                            ScrollBar.vertical: ScrollBar {
                                policy: isoCalendarFlick.contentHeight > isoCalendarFlick.height ? ScrollBar.AlwaysOn : ScrollBar.AsNeeded
                                visible: policy === ScrollBar.AlwaysOn
                            }

                            ColumnLayout {
                                id: isoCalendarColumn

                                // The room of the scroll bar stays free at the right.
                                width: isoCalendarFlick.width - Theme.spacingLg
                                spacing: Theme.gap

                                // Review 2026-12-09: the three columns share the width of the
                                // box, so the table does not crowd its left side.
                                GridLayout {
                                    Layout.fillWidth: true
                                    columns: 3
                                    columnSpacing: Theme.spacingLg * 2
                                    uniformCellWidths: true

                                    // Owner 2026-12-09 (review, seen in the 22h04 capture): the
                                    // equal cells kept the width of the widest text and left the
                                    // right half of the box empty; the headers take the room, so
                                    // the three columns spread over the box.
                                    FormLabel {
                                        Layout.row: 0
                                        Layout.column: 0
                                        Layout.fillWidth: true
                                        text: qsTr("Mês ISO")
                                        color: Theme.mutedText
                                        font.bold: true
                                    }
                                    FormLabel {
                                        Layout.row: 0
                                        Layout.column: 1
                                        Layout.fillWidth: true
                                        Layout.minimumWidth: Math.ceil(implicitWidth)
                                        text: qsTr("Primeira semana")
                                        color: Theme.mutedText
                                        font.bold: true
                                    }
                                    FormLabel {
                                        Layout.row: 0
                                        Layout.column: 2
                                        Layout.fillWidth: true
                                        Layout.minimumWidth: Math.ceil(implicitWidth)
                                        text: qsTr("Última semana")
                                        color: Theme.mutedText
                                        font.bold: true
                                    }
                                    Repeater {
                                        model: isoMonthCalendar.months

                                        delegate: FormLabel {
                                            required property int index
                                            required property var modelData

                                            objectName: "analyticsIsoMonthCalendarRow-" + String(modelData.month)
                                            Layout.row: index + 1
                                            Layout.column: 0
                                            text: root.monthNames[modelData.month - 1] + "/" + String(modelData.year)
                                        }
                                    }
                                    Repeater {
                                        model: isoMonthCalendar.months

                                        delegate: FormLabel {
                                            required property int index
                                            required property var modelData

                                            objectName: "analyticsIsoMonthCalendarFirstWeek-" + String(modelData.month)
                                            Layout.row: index + 1
                                            Layout.column: 1
                                            text: modelData.firstWeekLabel
                                        }
                                    }
                                    Repeater {
                                        model: isoMonthCalendar.months

                                        delegate: FormLabel {
                                            required property int index
                                            required property var modelData

                                            objectName: "analyticsIsoMonthCalendarLastWeek-" + String(modelData.month)
                                            Layout.row: index + 1
                                            Layout.column: 2
                                            text: modelData.lastWeekLabel
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // Owner 2026-12-08 (questionnaire item 6): comfortable spacing. Design
                // recommendation, pending owner questionnaire 2, block E2 (the 4 x 2 grid of the
                // F1 review): four pairs of label and field in each of two rows, or two pairs
                // when the row does not hold four; every field one width.
                // Owner 2026-12-09: "Metricas" holds the data of the chart (Metrica, Papel da
                // pessoa, Situacao atual, Janela de alerta); its columns far apart ("ta tudo
                // encavalado"); its help behind the "?" beside the title.
                AreaBox {
                    id: metricsArea

                    objectName: "analyticsCustomMetricsArea"
                    title: qsTr("Métricas")
                    help: root.metricsHelp

                    GridLayout {
                        id: customOptionsGrid

                        columns: root.metricsPairsPerRow * 2
                        columnSpacing: Theme.gap
                        rowSpacing: Theme.gap

                        FormLabel {
                            id: metricLabel

                            Layout.preferredWidth: root.metricsLabelWidth
                            text: qsTr("Métrica")
                        }
                        AppComboBox {
                            id: metricCombo

                            objectName: "analyticsMetric"
                            Layout.preferredWidth: root.metricsFieldWidth
                            model: [qsTr("Cadastradas"), qsTr("Executadas"), qsTr("Atenção parcial"), "SPG", "APG", "APL", qsTr("Pendentes"), qsTr("Emitidas"), qsTr("Prazo das pendentes")]
                            onActivated: root.changeMetric(currentIndex)
                        }
                        FormLabel {
                            id: roleLabel

                            Layout.preferredWidth: root.metricsLabelWidth
                            Layout.leftMargin: root.metricsPairMargin(1)
                            text: qsTr("Papel da pessoa")
                        }
                        AppComboBox {
                            id: roleCombo

                            objectName: "analyticsPersonRole"
                            Layout.preferredWidth: root.metricsFieldWidth
                            model: [qsTr("Solicitante"), qsTr("Planejamento/programação"), qsTr("Execução")]
                            currentIndex: 2
                            onActivated: root.changePersonRole(currentIndex)
                        }
                        FormLabel {
                            id: stateLabel

                            Layout.preferredWidth: root.metricsLabelWidth
                            Layout.leftMargin: root.metricsPairMargin(2)
                            text: qsTr("Situação atual")
                        }
                        RowLayout {
                            objectName: "analyticsStateFilterRow"
                            Layout.fillWidth: false
                            Layout.preferredWidth: root.metricsFieldWidth
                            spacing: Theme.spacingSm

                            AppTextField {
                                id: stateFilterField

                                objectName: "analyticsStateFilter"
                                Layout.fillWidth: true
                                enabled: root.supportsStateFilter
                                placeholderText: root.supportsStateFilter ? qsTr("Todas (ex.: ADM, AAD)") : qsTr("Indisponível nesta métrica")
                                text: root.stateFilterText
                                Accessible.name: qsTr("Situação atual das SSAs da análise customizada, códigos separados por vírgula")
                                // While a code is unknown the outline says so instead.
                                ToolTip.visible: hovered && root.supportsStateFilter && root.unknownStateCodes.length === 0
                                ToolTip.text: root.stateFilterHelp
                                ToolTip.delay: Theme.toolTipDelayMs
                                onTextEdited: root.setStateFilterText(text)
                                onEditingFinished: root.commitStateFilter()

                                // Owner 2026-12-09 (review, sizes consistent): the "..." sits
                                // inside the field, so the field is as wide as the combos above.
                                rightPadding: Math.ceil(stateChooserButton.implicitWidth) + Theme.spacingSm * 2

                                IconButton {
                                    id: stateChooserButton

                                    objectName: "analyticsStateChooserButton"
                                    anchors.right: parent.right
                                    anchors.rightMargin: Theme.spacingSm
                                    anchors.verticalCenter: parent.verticalCenter
                                    hint: qsTr("Escolher situações da lista")
                                    symbol: "more"
                                    small: true
                                    enabled: root.supportsStateFilter
                                    onClicked: stateChooser.open()
                                }
                                RequiredOutline {
                                    objectName: "analyticsStateFilterRequired"
                                    missing: root.unknownStateCodes.length > 0
                                    hint: qsTr("Situação desconhecida: %1. Use um código da lista (botão ...).").arg(root.unknownStateCodes.join(", "))
                                }
                            }
                        }
                        // Owner 2026-12-09 ("Janela de alerta em dias ... nao deve interferir em 90%
                        // dos graficos"): only "Prazo das pendentes" reads it, so it shows only with
                        // that metric; its place stays, so nothing moves (design choice, shown to the
                        // owner in the plan of 2026-12-09).
                        FormLabel {
                            id: warningLabel

                            Layout.preferredWidth: root.metricsLabelWidth
                            Layout.leftMargin: root.metricsPairMargin(3)
                            opacity: root.requiresWarning ? 1 : 0
                            text: qsTr("Janela de alerta em dias")
                        }
                        AppTextField {
                            id: customWarningField

                            objectName: "analyticsCustomWarningField"
                            Layout.preferredWidth: root.metricsFieldWidth
                            opacity: root.requiresWarning ? 1 : 0
                            Accessible.ignored: !root.requiresWarning
                            placeholderText: qsTr("Sem valor")
                            validator: IntValidator {
                                bottom: 0
                                top: root.analyticsViewModel.maxWarningWindowDays
                            }
                            inputMethodHints: Qt.ImhDigitsOnly
                            Accessible.name: qsTr("Janela de alerta em dias da análise customizada")
                            // Lot F: it changes this analysis only; the saved one is set in the Painel.
                            ToolTip.visible: hovered && !root.warningMissing
                            ToolTip.delay: Theme.toolTipDelayMs
                            ToolTip.text: qsTr("Vale só para esta análise; a janela salva é definida no Painel")
                            // Only "Prazo das pendentes" reads it; a new value drops the chart
                            // drawn with the old one (audit 2026-12-01 night, A5).
                            enabled: root.requiresWarning
                            onTextEdited: root.invalidateCustomChart()

                            RequiredOutline {
                                objectName: "analyticsCustomWarningRequired"
                                missing: root.warningMissing
                                hint: qsTr("Informe a janela de alerta para analisar prazos.")
                            }
                        }
                    }
                }

                // Owner 2026-12-09: "Grafico" first, then "Relatorios rapidos", the last box before
                // Divisoes, Setores and Pessoas (rows, so the order does not follow the text).
                GridLayout {
                    id: customActionControls

                    objectName: "analyticsCustomActionControls"
                    Layout.fillWidth: true
                    columns: 1
                    rowSpacing: Theme.cardGap

                    AreaBox {
                        objectName: "analyticsCustomQuickReportsArea"
                        Layout.row: 1
                        title: qsTr("Relatórios rápidos")

                        // Owner 2026-12-03 (point 14): the five reports together, as before and
                        // by default, or the executed ones by period. The choice is not saved.
                        // The tabs of the search and of the details (owner 2026-12-08).
                        BrowserTabBar {
                            id: quickReportsMode

                            objectName: "analyticsQuickReportsMode"
                            Layout.fillWidth: true
                            // Owner 2026-12-09: keep tab bars locked to Theme.tabHeight.
                            Layout.preferredHeight: Theme.tabHeight
                            Layout.minimumHeight: Theme.tabHeight
                            Layout.maximumHeight: Theme.tabHeight
                            titles: [qsTr("Juntos"), qsTr("Por período")]
                            tabObjectNames: ["analyticsQuickReportsTogether", "analyticsQuickReportsByPeriod"]
                            onCurrentIndexChanged: root.editOption("quick_reports", currentIndex)
                        }

                        Flow {
                            id: customQuickPresetFlow

                            objectName: "analyticsCustomQuickPresetFlow"
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            visible: quickReportsMode.currentIndex === 0
                            spacing: root.compactControlSpacing

                            ActionButton {
                                id: overdueByAreaButton

                                objectName: "analyticsOverdueByArea"
                                width: root.quickReportWidth
                                text: qsTr("Prazo das pendentes por área")
                                secondary: true
                                enabled: !root.formBusy
                                onClicked: root.applyQuickPreset(root.configureOverdueByArea)
                            }
                            ActionButton {
                                objectName: "analyticsExecutedByPerson"
                                width: root.quickReportWidth
                                text: qsTr("Executadas por pessoa")
                                secondary: true
                                enabled: !root.formBusy
                                onClicked: root.applyQuickPreset(() => root.configureExecuted(true))
                            }
                            ActionButton {
                                objectName: "analyticsExecutedBySectorWeek"
                                width: root.quickReportWidth
                                text: qsTr("Executadas/setor semana")
                                secondary: true
                                enabled: !root.formBusy
                                onClicked: root.applyQuickPreset(() => root.configureExecuted(false, root.analyticsViewModel.currentIsoWeekSelection()))
                            }
                            ActionButton {
                                objectName: "analyticsExecutedBySectorMonth"
                                width: root.quickReportWidth
                                text: qsTr("Executadas/setor mês ISO")
                                secondary: true
                                enabled: !root.formBusy
                                onClicked: root.applyQuickPreset(() => root.configureExecuted(false, root.analyticsViewModel.currentIsoMonthSelection(), 2))
                            }
                            ActionButton {
                                objectName: "analyticsExecutedBySectorPerson"
                                width: root.quickReportWidth
                                text: qsTr("Executadas setor/pessoa")
                                secondary: true
                                enabled: !root.formBusy
                                onClicked: root.applyQuickPreset(() => root.configureExecuted(true, root.analyticsViewModel.currentIsoWeekSelection()))
                            }
                        }

                        // "Prazo das pendentes" has no period: it stands once, above the rows.
                        // Owner 2026-12-09: quick report buttons share one consistent width.
                        ActionButton {
                            objectName: "analyticsQuickOverdueByArea"
                            Layout.preferredWidth: root.quickReportWidth
                            Layout.minimumWidth: root.quickReportWidth
                            visible: quickReportsMode.currentIndex === 1
                            text: qsTr("Prazo das pendentes por área")
                            secondary: true
                            enabled: !root.formBusy
                            onClicked: root.applyQuickPreset(root.configureOverdueByArea)
                        }
                        GridLayout {
                            objectName: "analyticsQuickPeriodGrid"
                            visible: quickReportsMode.currentIndex === 1
                            columns: root.quickKinds.length + 1
                            columnSpacing: root.compactControlSpacing
                            rowSpacing: root.compactControlSpacing

                            Repeater {
                                model: root.quickPeriods.map(period => period.title)

                                delegate: FormLabel {
                                    required property int index
                                    required property string modelData

                                    Layout.row: index
                                    Layout.column: 0
                                    text: modelData
                                }
                            }
                            // Row by row: the period of the row with each breakdown.
                            Repeater {
                                model: root.quickPeriods.length * root.quickKinds.length

                                delegate: ActionButton {
                                    required property int index
                                    readonly property var period: root.quickPeriods[Math.floor(index / root.quickKinds.length)]
                                    readonly property var kind: root.quickKinds[index % root.quickKinds.length]

                                    objectName: "analyticsQuick" + period.key + kind.key
                                    Layout.row: Math.floor(index / root.quickKinds.length)
                                    Layout.column: index % root.quickKinds.length + 1
                                    Layout.preferredWidth: root.quickReportWidth
                                    Layout.minimumWidth: root.quickReportWidth
                                    text: kind.title
                                    secondary: true
                                    enabled: !root.formBusy
                                    onClicked: root.applyQuickPreset(() => root.configureExecuted(kind.person, period.selection(), period.scope))
                                }
                            }
                        }
                    }

                    // Owner 2026-12-09: "Grafico" holds the options of the chart, "a antiga quebra,
                    // legenda, ordenacao e granularidade" in that order, and its check boxes in
                    // the columns of the pairs ("utilizar os dois na mesma area"); its help behind
                    // the "?" beside the title; its two commands stay in its corner.
                    AreaBox {
                        id: chartArea

                        objectName: "analyticsCustomChartArea"
                        Layout.row: 0
                        title: qsTr("Gráfico")
                        help: root.chartHelp

                        // The pairs and the check boxes in one grid: every check box
                        // starts in the column of a label above it.
                        // Owner 2026-12-09 23h ("deixar como esta mas reagrupar deixando sempre as
                        // caixas de marcar na parte superior"): the check boxes first, the three
                        // of "Granularidade do grafico" on their own line and the four options in
                        // the columns of the labels; then the selection boxes (Legenda, Ordenacao,
                        // Granularidade no tempo) in the pairs; the commands in the corner.
                        GridLayout {
                            id: chartChoicesGrid

                            objectName: "analyticsChartChoices"
                            columns: root.metricsPairsPerRow * 2
                            columnSpacing: Theme.gap
                            rowSpacing: Theme.gap

                            // Owner 2026-12-09: the former "Quebra" ("que termo e esse quebra? ...
                            // colocando como Granularidade do grafico"); three independent boxes
                            // (owner 2026-12-08, questionnaire item 5).
                            FormLabel {
                                id: breakdownLabel

                                Layout.preferredWidth: root.metricsLabelWidth
                                text: qsTr("Granularidade do gráfico")
                            }
                            RowLayout {
                                objectName: "analyticsBreakdownBoxes"
                                // A layout fills its cell by default; the fields keep one width.
                                Layout.fillWidth: false
                                Layout.preferredWidth: root.chartFieldWidth
                                // Owner 2026-12-09 23h: alone on its line, so the four options
                                // start a line of their own under it.
                                Layout.columnSpan: chartChoicesGrid.columns - 1
                                spacing: Theme.gap

                                AppCheckBox {
                                    id: divisionBreakdownBox

                                    objectName: "analyticsBreakdownDivision"
                                    text: qsTr("Divisão")
                                    checked: root.breakdownDivision
                                    onToggled: root.setBreakdown(checked, root.breakdownSector, root.breakdownPerson)
                                }
                                AppCheckBox {
                                    id: sectorBreakdownBox

                                    objectName: "analyticsBreakdownSector"
                                    text: qsTr("Setor")
                                    checked: root.breakdownSector
                                    onToggled: root.setBreakdown(root.breakdownDivision, checked, root.breakdownPerson)
                                }
                                AppCheckBox {
                                    id: personBreakdownBox

                                    objectName: "analyticsBreakdownPerson"
                                    text: qsTr("Pessoa")
                                    checked: root.breakdownPerson
                                    onToggled: root.setBreakdown(root.breakdownDivision, root.breakdownSector, checked)
                                }
                            }

                            AppCheckBox {
                                id: hideZeroCheck

                                objectName: "analyticsHideZeroCategories"
                                Layout.columnSpan: 2
                                text: qsTr("Ocultar categorias sem ocorrências")
                                checked: root.hideZeroCategories
                                onToggled: root.hideZeroCategories = hideZeroCheck.checked
                            }
                            AppCheckBox {
                                id: includeEmptyPeopleCheck

                                objectName: "analyticsIncludeEmptyPeople"
                                Layout.columnSpan: 2
                                Layout.leftMargin: root.metricsPairMargin(1)
                                text: qsTr("Incluir pessoas sem ocorrências")
                                enabled: root.breakdownPerson
                                checked: root.includeEmptyPeople
                                onToggled: {
                                    root.includeEmptyPeople = includeEmptyPeopleCheck.checked;
                                    root.invalidateCustomChart();
                                }
                            }
                            AppCheckBox {
                                id: hideZeroSeriesCheck

                                objectName: "analyticsHideZeroSeries"
                                Layout.columnSpan: 2
                                text: qsTr("Ocultar séries sem ocorrências")
                                checked: root.hideZeroSeries
                                onToggled: root.hideZeroSeries = hideZeroSeriesCheck.checked
                            }
                            AppCheckBox {
                                id: listZeroCheck

                                objectName: "analyticsListZeroValues"
                                Layout.columnSpan: 2
                                Layout.leftMargin: root.metricsPairMargin(3)
                                text: qsTr("Listar valores zero")
                                checked: root.listZeroValues
                                onToggled: root.listZeroValues = listZeroCheck.checked
                            }

                            // Owner 2026-12-09 23h: the selection boxes under every check box, in
                            // the order they had (Legenda, Ordenacao, Granularidade no tempo).
                            FormLabel {
                                id: legendLabel

                                Layout.preferredWidth: root.metricsLabelWidth
                                text: qsTr("Legenda")
                            }
                            AppComboBox {
                                id: legendCombo

                                objectName: "analyticsLegendMode"
                                Layout.preferredWidth: root.chartFieldWidth
                                model: [qsTr("No gráfico"), qsTr("Separada por setor"), qsTr("Separada por divisão"), qsTr("Separada geral (A-Z)")]
                                Accessible.name: qsTr("Legenda no gráfico ou separada, em ordem alfabética")
                            }
                            FormLabel {
                                id: sortLabel

                                Layout.preferredWidth: root.metricsLabelWidth
                                Layout.leftMargin: root.metricsPairMargin(1)
                                text: qsTr("Ordenação")
                            }
                            AppComboBox {
                                id: sortCombo

                                objectName: "analyticsCategorySort"
                                Layout.preferredWidth: root.chartFieldWidth
                                model: [qsTr("Ordem padrão"), qsTr("Setor alfabético")]
                                onActivated: root.invalidateCustomChart()
                            }
                            FormLabel {
                                id: grainLabel

                                Layout.preferredWidth: root.metricsLabelWidth
                                text: qsTr("Granularidade no tempo")
                            }
                            AppComboBox {
                                id: grainCombo

                                objectName: "analyticsGrain"
                                Layout.preferredWidth: root.chartFieldWidth
                                model: [qsTr("Acumulado no período"), qsTr("Separado por semana ISO"), qsTr("Separado por mês ISO")]
                                onActivated: root.invalidateCustomAnalysis()
                            }
                        }

                        // The two commands in the bottom right corner of the box.
                        // Owner 2026-12-09: Gerar grafico and Cancelar share one button width.
                        RowLayout {
                            id: chartCommands

                            Layout.alignment: Qt.AlignRight
                            spacing: Theme.gap

                            FormLabel {
                                visible: root.hideZeroCategories && customChart.hiddenZeroCategoryCount > 0
                                text: qsTr("%1 categoria(s) zero ocultada(s)").arg(customChart.hiddenZeroCategoryCount)
                                color: Theme.mutedText
                            }
                            ActionButton {
                                id: generateChartButton

                                objectName: "analyticsGenerateChart"
                                Layout.preferredWidth: root.chartCommandWidth
                                Layout.minimumWidth: root.chartCommandWidth
                                text: qsTr("Gerar gráfico")
                                enabled: root.canAnalyze
                                onClicked: root.runAnalysis()
                            }
                            ActionButton {
                                id: cancelCustomAnalysisButton

                                objectName: "analyticsCancelCustomAnalysis"
                                Layout.preferredWidth: root.chartCommandWidth
                                Layout.minimumWidth: root.chartCommandWidth
                                text: qsTr("Cancelar")
                                // The lists or the chart of this tab (item 9).
                                enabled: root.formBusy
                                danger: true
                                onClicked: root.analyticsViewModel.cancel()
                            }
                        }
                    }
                }
            }

            // Owner 2026-12-09: break to 1 column from viewport width so narrow windows never
            // clip Pessoas off the right edge.
            GridLayout {
                Layout.fillWidth: true
                Layout.leftMargin: Theme.gap
                Layout.rightMargin: Theme.gap
                columns: root.formInnerWidth >= 900 ? 3 : 1
                columnSpacing: Theme.cardGap
                rowSpacing: Theme.cardGap

                // Assumed reading of owner item 4 (owner questionnaire 2, block E1 (b)): the three
                // lists always filter the chart. Owner 2026-12-08 (questionnaire item 9): after a
                // cancel or a failure of their request each shows "Tentar de novo".
                ListBox {
                    objectName: "analyticsDivisionBox"
                    title: qsTr("Divisões")
                    failed: root.listsFailed
                    retryObjectName: "analyticsRetryDivisions"
                    onRetryRequested: root.refreshDimensions()

                    // Owner 2026-12-09 (review): the search and its two icons on one line.
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.gap

                        AppTextField {
                            objectName: "analyticsDivisionSearch"
                            Layout.fillWidth: true
                            placeholderText: qsTr("Pesquisar código, nome ou departamento")
                            text: root.divisionSearchText
                            onTextEdited: root.divisionSearchText = text
                        }
                        IconButton {
                            objectName: "analyticsSelectAllDivisions"
                            symbol: "select-all"
                            hint: qsTr("Selecionar todas as divisões mostradas")
                            enabled: root.listsReady
                            onClicked: root.selectAllDivisions()
                        }
                        IconButton {
                            objectName: "analyticsClearDivisions"
                            symbol: "close"
                            hint: qsTr("Limpar a seleção")
                            onClicked: root.clearDivisions()
                        }
                    }
                    // Design recommendation, pending owner questionnaire A-Q2: nothing checked is
                    // every division, and says so.
                    SelectionOption {
                        Layout.fillWidth: true
                        value: ""
                        displayText: qsTr("Todas")
                        optionObjectName: "analyticsDivisionAll"
                        checked: root.selectedDivisions.length === 0
                        onToggled: selected => {
                            if (selected)
                                root.clearDivisions();
                        }
                    }
                    ListView {
                        objectName: "analyticsDivisionList"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        spacing: Theme.spacingSm
                        clip: true
                        enabled: root.listsReady
                        model: root.listedValues("divisions", root.selectedDivisions, root.divisionSearchText)
                        ScrollBar.vertical: ScrollBar {}

                        delegate: SelectionOption {
                            required property var modelData
                            value: String(modelData)
                            displayText: root.organizationalUnitLabel(value)
                            optionObjectName: "analyticsDivisionOption-" + value
                            checked: root.isSelected(root.selectedDivisions, value)
                            withoutData: root.withoutData("divisions", value)
                            onToggled: selected => root.setDivision(value, selected)
                        }
                    }
                }

                ListBox {
                    objectName: "analyticsSectorBox"
                    title: qsTr("Setores")
                    failed: root.listsFailed
                    retryObjectName: "analyticsRetrySectors"
                    onRetryRequested: root.refreshDimensions()

                    // Owner 2026-12-09 (review): the search and its two icons on one line.
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.gap

                        AppTextField {
                            objectName: "analyticsSectorSearch"
                            Layout.fillWidth: true
                            placeholderText: qsTr("Pesquisar código, nome ou departamento")
                            text: root.sectorSearchText
                            onTextEdited: root.sectorSearchText = text
                        }
                        IconButton {
                            objectName: "analyticsSelectAllSectors"
                            symbol: "select-all"
                            hint: qsTr("Selecionar todos os setores mostrados")
                            enabled: root.listsReady
                            onClicked: root.selectAllSectors()
                        }
                        IconButton {
                            objectName: "analyticsClearSectors"
                            symbol: "close"
                            hint: qsTr("Limpar a seleção")
                            onClicked: root.clearSectors()
                        }
                    }
                    // Design recommendation, pending owner questionnaire A-Q2.
                    SelectionOption {
                        Layout.fillWidth: true
                        value: ""
                        displayText: qsTr("Todos")
                        optionObjectName: "analyticsSectorAll"
                        checked: root.selectedSectors.length === 0
                        onToggled: selected => {
                            if (selected)
                                root.clearSectors();
                        }
                    }
                    ListView {
                        objectName: "analyticsSectorList"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        spacing: Theme.spacingSm
                        clip: true
                        enabled: root.listsReady
                        model: root.listedValues("sectors", root.selectedSectors, root.sectorSearchText)
                        ScrollBar.vertical: ScrollBar {}

                        delegate: SelectionOption {
                            required property var modelData
                            value: String(modelData)
                            displayText: root.organizationalUnitLabel(value)
                            optionObjectName: "analyticsSectorOption-" + value
                            checked: root.isSelected(root.selectedSectors, value)
                            withoutData: root.withoutData("sectors", value)
                            onToggled: selected => root.setSector(value, selected)
                        }
                    }
                }

                ListBox {
                    objectName: "analyticsPeopleBox"
                    title: qsTr("Pessoas")
                    failed: root.listsFailed
                    retryObjectName: "analyticsRetryPeople"
                    // Items 1 and 2: the person box asks for someone chosen in this list.
                    missing: root.peopleMissing
                    missingHint: qsTr("Selecione explicitamente pelo menos uma pessoa para esta quebra.")
                    onRetryRequested: root.refreshDimensions()

                    // Owner 2026-12-09: a search as in Divisoes and Setores.
                    // Owner 2026-12-09 (review): the search and its two icons on one line.
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.gap

                        AppTextField {
                            objectName: "analyticsPeopleSearch"
                            Layout.fillWidth: true
                            placeholderText: qsTr("Pesquisar nome")
                            text: root.peopleSearchText
                            onTextEdited: root.peopleSearchText = text
                        }
                        IconButton {
                            objectName: "analyticsSelectAllPeople"
                            symbol: "select-all"
                            hint: qsTr("Selecionar todas as pessoas mostradas")
                            enabled: root.listsReady
                            onClicked: root.selectAllPeople()
                        }
                        IconButton {
                            objectName: "analyticsClearPeople"
                            symbol: "close"
                            hint: qsTr("Limpar a seleção")
                            onClicked: root.clearPeople()
                        }
                    }
                    ListView {
                        objectName: "analyticsPeopleList"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        spacing: Theme.spacingSm
                        clip: true
                        enabled: root.listsReady
                        model: root.listedValues("people", root.selectedPeople, root.peopleSearchText)
                        ScrollBar.vertical: ScrollBar {}

                        delegate: SelectionOption {
                            required property var modelData
                            value: String(modelData)
                            optionObjectName: "analyticsPersonOption-" + value
                            checked: root.isSelected(root.selectedPeople, value)
                            withoutData: root.withoutData("people", value)
                            onToggled: selected => root.setPerson(value, selected)
                        }
                    }
                }
            }

            AnalyticsChartCard {
                id: customChart

                Layout.fillWidth: true
                Layout.leftMargin: Theme.gap
                Layout.rightMargin: Theme.gap
                Layout.bottomMargin: Theme.gap
                Layout.preferredHeight: customChart.implicitHeight
                objectName: "customAnalysisChart"
                onTableVisibleChanged: root.editOption("chart_table", customChart.tableVisible ? 1 : 0)
                // Owner 2026-12-08 (questionnaire item 4): screen and filtered data agree. Assumed
                // reading (owner questionnaire 2, block E1 (d)): a title and a "no data" text only
                // with a result; with nobody to choose for a person box, the form has no data
                // either.
                title: root.hasChartResult ? root.chartTitle : ""
                emptyMessage: root.hasChartResult || root.noPeopleToChoose ? customChart.unavailableMessage() : ""
                // Owner 2026-12-01: twice the 380 of the other charts, readable text, a sharper
                // export and the names in columns.
                baseHeight: 760
                fontSize: Theme.fontSizeTitle
                exportScale: 3
                alignedLegend: true
                showLegend: root.legendModeIndex === 0
                chartType: root.metricIndex === 8 ? "stackedBar" : "bar"
                chartModel: root.analyticsViewModel.customSeries
                hideZeroCategories: root.hideZeroCategories
                hideZeroSeries: root.hideZeroSeries
                showExportActions: customChart.hasData
                // The CSV answer comes back by onExportFileWritten below.
                fileWriter: (path, content, done) => {
                    root.csvExportDone = done;
                    root.analyticsViewModel.writeExportFile(path, content);
                }
                imageWriter: (item, image, path, done) => ChartImageExport.writePng(item, image, path, done)
                svgWriter: (item, image, shownSize, path, done) => ChartImageExport.writeSvg(item, image, shownSize, path, done)

                onExportFinished: success => {
                    if (!success)
                        root.analyticsViewModel.reportExportFailure();
                }
                onExportCsvRequested: Theme.openExportDialog(chartCsvExportDialog, root.exportBaseName, "csv")
                onExportPngRequested: Theme.openExportDialog(chartPngExportDialog, root.exportBaseName, "png")
                onExportSvgRequested: Theme.openExportDialog(chartSvgExportDialog, root.exportBaseName, "svg")

                // Owner rule (slow loading): the card shows it is loading only after about a
                // second, as StatusPill does.
                SlowLoadingTimer {
                    id: chartSlowTimer

                    running: root.chartLoading
                }
                BusyIndicator {
                    objectName: "analyticsCustomChartBusy"
                    anchors.centerIn: parent
                    running: root.chartLoading && chartSlowTimer.elapsed
                    visible: running
                    Accessible.name: qsTr("Carregando gráfico")
                }
            }

            Rectangle {
                objectName: "customAnalysisSeparateLegend"
                Layout.fillWidth: true
                Layout.leftMargin: Theme.gap
                Layout.rightMargin: Theme.gap
                Layout.bottomMargin: Theme.gap
                Layout.preferredHeight: separateLegend.implicitHeight + Theme.cardGap * 2
                visible: root.legendModeIndex > 0 && root.separateLegendEntries.length > 0
                color: Theme.panel
                border.color: Theme.border
                radius: Theme.radiusSoft

                AnalyticsChartLegend {
                    id: separateLegend

                    objectName: "customAnalysisSeparateLegendEntries"
                    anchors.fill: parent
                    anchors.margins: Theme.cardGap
                    entries: root.separateLegendEntries
                    fontSize: customChart.fontSize
                    aligned: true
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.leftMargin: Theme.gap
                Layout.rightMargin: Theme.gap
                Layout.bottomMargin: Theme.gap
                Layout.preferredHeight: zeroValuesColumn.implicitHeight + Theme.cardGap * 2
                visible: root.listZeroValues
                color: Theme.panel
                border.color: Theme.border
                radius: Theme.radiusSoft

                ColumnLayout {
                    id: zeroValuesColumn

                    anchors.fill: parent
                    anchors.margins: Theme.cardGap
                    spacing: Theme.gap

                    RowLayout {
                        Layout.fillWidth: true

                        FormLabel {
                            Layout.fillWidth: true
                            text: customChart.zeroRows.length > 0 ? qsTr("Valores zero encontrados: %1").arg(customChart.zeroRows.length) : qsTr("Nenhum valor zero encontrado nos dados exibidos")
                            font.bold: true
                            wrapMode: Text.Wrap
                        }
                        ActionButton {
                            objectName: "analyticsExportZeroCsv"
                            text: qsTr("Exportar zeros em CSV")
                            enabled: customChart.zeroRows.length > 0
                            onClicked: Theme.openExportDialog(zeroValuesCsvExportDialog, "analise-zeros", "csv")
                        }
                    }

                    AnalyticsChartTable {
                        id: zeroValuesTable

                        objectName: "analyticsZeroValuesTable"
                        Layout.fillWidth: true
                        Layout.preferredHeight: zeroValuesTable.implicitHeight
                        visible: customChart.zeroRows.length > 0
                        categoryHeader: qsTr("Categoria")
                        // Owner 2026-12-09: Portuguese accent on displayed screen text.
                        // Owner 2026-12-16 (P177 (5)): text column "Serie" aligns left, numeric "Valor" stays right.
                        headers: [qsTr("Série"), qsTr("Valor")]
                        leftAlignedColumns: [0]
                        rows: customChart.zeroRows
                    }
                }
            }
        }
    }

    // The catalog situations as a checklist under the "..." button; a pick rewrites the field.
    Popup {
        id: stateChooser

        objectName: "analyticsStateChooser"
        readonly property string widestOptionText: root.analyticsViewModel.stateOptions.reduce((widest, option) => {
            const text = option.code + " - " + option.description;
            return stateOptionMetrics.advanceWidth(text) > stateOptionMetrics.advanceWidth(widest) ? text : widest;
        }, "")

        function resolvePopupGeometry() {
            const overlay = Overlay.overlay;
            const origin = stateChooserButton.mapToItem(overlay, 0, 0);
            const originBottomY = origin.y + stateChooserButton.height;
            // From the parts: the column layout has not measured itself before the first show.
            const contentHeight = stateChooserClear.implicitHeight + stateChooserColumn.spacing + stateChooserList.implicitHeight;
            const preferredHeight = Math.min(contentHeight + stateChooser.topPadding + stateChooser.bottomPadding, Theme.popupMaxHeight);
            const x = Theme.clampedPopupX(overlay.width, origin.x + stateChooserButton.width, stateChooser.width);
            const belowHeight = Theme.clampedPopupHeightBelow(overlay.height, originBottomY + Theme.shortcutGap, preferredHeight);
            if (belowHeight > 0)
                return {
                    x: x,
                    y: originBottomY + Theme.shortcutGap,
                    h: belowHeight
                };
            const fittedHeight = Theme.clampedPopupHeight(overlay.height, preferredHeight);
            return {
                x: x,
                y: Theme.clampedPopupY(overlay.height, origin.y, stateChooserButton.height, fittedHeight),
                h: fittedHeight
            };
        }

        function updatePopupPosition() {
            const geometry = stateChooser.resolvePopupGeometry();
            stateChooser.x = geometry.x;
            stateChooser.y = geometry.y;
            stateChooser.height = geometry.h;
        }

        parent: Overlay.overlay
        // Rounded up with 2 px to spare: a fractional text width (Linux fonts) cut the widest row.
        width: Math.min(Math.ceil(stateOptionProbe.implicitWidth) + 2 + stateChooserScrollBar.width + leftPadding + rightPadding, Overlay.overlay !== null ? Overlay.overlay.width - Theme.popupMargin * 2 : Infinity)
        modal: false
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        // Owner 2026-12-09: spacing from Theme tokens instead of loose pixel literals.
        padding: Theme.popupPadding
        onAboutToShow: stateChooser.updatePopupPosition()
        // The lists follow the picked states (owner item 24). Assumed reading: the picks are one
        // edit, so the lists follow them when the list closes.
        onClosed: root.commitStateFilter()
        onWidthChanged: {
            if (stateChooser.visible)
                stateChooser.updatePopupPosition();
        }

        background: Rectangle {
            color: Theme.panelRaised
            border.color: Theme.border
            radius: Theme.radius
        }

        FontMetrics {
            id: stateOptionMetrics

            font: stateOptionProbe.font
        }
        // Never shown: the size of the widest row, so the popup width follows the data.
        AppCheckBox {
            id: stateOptionProbe

            visible: false
            text: stateChooser.widestOptionText
        }

        PopupWindowFollower {
            popup: stateChooser
        }

        ColumnLayout {
            id: stateChooserColumn

            anchors.fill: parent
            spacing: Theme.gap

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.gap

                FormLabel {
                    Layout.fillWidth: true
                    // Owner 2026-12-09: Portuguese accents on displayed screen text.
                    text: qsTr("Situação atual")
                    font.bold: true
                    elide: Text.ElideRight
                }
                ActionButton {
                    id: stateChooserClear

                    objectName: "analyticsStateChooserClear"
                    implicitWidth: Theme.popupActionButtonWidth
                    text: qsTr("Limpar")
                    Accessible.name: qsTr("Limpar situações escolhidas")
                    onClicked: root.setStateFilterText("")
                }
            }

            ListView {
                id: stateChooserList

                objectName: "analyticsStateChooserList"
                Layout.fillWidth: true
                Layout.fillHeight: true
                implicitHeight: count * stateOptionProbe.implicitHeight
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: root.analyticsViewModel.stateOptions
                ScrollBar.vertical: ScrollBar {
                    id: stateChooserScrollBar
                }

                delegate: AppCheckBox {
                    required property var modelData

                    objectName: "analyticsStateOption-" + modelData.code
                    width: ListView.view.width - stateChooserScrollBar.width
                    text: modelData.code + " - " + modelData.description
                    checked: root.typedStateCodes.indexOf(modelData.code) >= 0
                    onToggled: root.toggleStateCode(modelData.code, checked)
                }
            }
        }
    }

    FileDialog {
        id: chartCsvExportDialog

        objectName: "analyticsChartCsvExportDialog"
        title: qsTr("Exportar tabela como CSV")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "csv"
        nameFilters: [qsTr("CSV (*.csv)")]
        onAccepted: customChart.saveCsv(selectedFile)
    }

    FileDialog {
        id: chartPngExportDialog

        objectName: "analyticsChartPngExportDialog"
        title: qsTr("Exportar gráfico como PNG")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "png"
        nameFilters: [qsTr("PNG (*.png)")]
        onAccepted: customChart.savePng(selectedFile)
    }

    FileDialog {
        id: chartSvgExportDialog

        objectName: "analyticsChartSvgExportDialog"
        title: qsTr("Exportar gráfico como SVG (imagem embutida)")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "svg"
        nameFilters: [qsTr("SVG (*.svg)")]
        onAccepted: customChart.saveSvg(selectedFile)
    }

    FileDialog {
        id: zeroValuesCsvExportDialog

        objectName: "analyticsZeroValuesCsvExportDialog"
        title: qsTr("Exportar lista de zeros como CSV")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "csv"
        nameFilters: [qsTr("CSV (*.csv)")]
        onAccepted: customChart.saveCsvRows(selectedFile, qsTr("Categoria"), [qsTr("Série"), qsTr("Valor")], customChart.zeroRows)
    }
}
