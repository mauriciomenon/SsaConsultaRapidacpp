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
    // Owner 2026-12-09: the kept choice "calendar_visible" is now "Selecionar via calendario" (the
    // calendar itself is always shown).
    onCalendarSelectionChanged: root.editOption("calendar_visible", root.calendarSelection ? 1 : 0)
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
    property bool quickPresetWaitingForDimensions: false
    // The lists are awaited for a period shortcut, not a quick report: the shortcut never trades
    // the chosen divisions and sectors for the default scope (owner item 4, nothing erased without
    // a warning; owner 2026-12-03, "Ano ate agora" stops clearing).
    property bool periodShortcutWaiting: false
    // The states the lists were last asked with (owner item 24: the lists follow the states).
    // Claude reading: a state edit that ends on the same codes asks nothing.
    property string listedStateKey: ""

    // Owner 2026-12-08 (item 5): the breakdown is three independent boxes. Owner 2026-12-08
    // (item 4): screen and filtered data agree. Claude reading (owner questionnaire 2, block
    // E1 (b), which took in B-Q3): the three lists are always a filter of the chart, whatever
    // the boxes say.
    // Claude recommendation, pending owner questionnaire B-Q2 and B-Q3: no box checked is allowed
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
    // rules record it): nothing runs by itself. Claude reading: the request is the one truth of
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
    // Owner 2026-12-08 (item 9): "Tentar de novo" only after a cancel or a failure. Claude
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
    readonly property real compactControlScale: root.width < 900 ? 0.92 : 1.0
    readonly property int compactControlSpacing: root.width < 900 ? Math.max(4, Theme.gap - 2) : Theme.gap
    readonly property var monthNames: [qsTr("Janeiro"), qsTr("Fevereiro"), qsTr("Março"), qsTr("Abril"), qsTr("Maio"), qsTr("Junho"), qsTr("Julho"), qsTr("Agosto"), qsTr("Setembro"), qsTr("Outubro"), qsTr("Novembro"), qsTr("Dezembro")]
    // Owner 2026-12-09 ("utilizar a abreviacao do mes"): Mes inicial and Mes final show these.
    readonly property var monthAbbreviations: [qsTr("Jan"), qsTr("Fev"), qsTr("Mar"), qsTr("Abr"), qsTr("Mai"), qsTr("Jun"), qsTr("Jul"), qsTr("Ago"), qsTr("Set"), qsTr("Out"), qsTr("Nov"), qsTr("Dez")]
    // The months of the range come from its weeks: each ISO week counts in the month of its
    // Thursday, so a typed week moves the month with it.
    readonly property int firstMonth: root.weekMonth(root.firstYear, root.firstWeek)
    readonly property int lastMonth: root.weekMonth(root.lastYear, root.lastWeek)
    // Owner 2026-12-09: "Selecionar via calendario", an option (kept as calendar_visible): on, the
    // two dates choose the first and the last week. The dates always show the range: the Monday
    // of its first week and the Sunday of its last.
    property bool calendarSelection: false
    readonly property date firstDate: root.weekDay(root.firstYear, root.firstWeek, "monday")
    readonly property date lastDate: root.weekDay(root.lastYear, root.lastWeek, "sunday")

    // Owner 2026-12-09: the period is one box, its fields and its four shortcuts side by side
    // ("os dois fazem parte do mesmo box de maior nivel"); the SOM/ISO calendar always beside it,
    // as high, with a scroll bar ("no espaco que sobrou a direita da caixa de periodo"). Every
    // line has a label, a field, a second label and a second field in the same columns.
    // The widths come from the texts, so a larger font (Preferences) widens them instead of
    // cutting them. The year, month and week fields share the width of a year ("exatamente do
    // mesmo tamanho de ano"); the dates take the width of a date; the shortcuts the width of the
    // widest of them. The shortcuts go under the fields, and the calendar under the period, when
    // the row does not hold them (a narrow window, a larger font).
    readonly property int periodFieldWidth: Math.ceil(firstYearField.implicitWidth)
    readonly property int periodDateWidth: widestTextWidth(["00/00/0000"]) + firstDateField.leftPadding + firstDateField.rightPadding
    readonly property int periodColumnWidth: Math.max(periodFieldWidth, periodDateWidth)
    readonly property int periodShortcutWidth: Math.ceil(Math.max(yearToDateButton.implicitWidth, lastTwelveMonthsButton.implicitWidth, lastMonthButton.implicitWidth, currentMonthToDateButton.implicitWidth))
    readonly property int periodFirstLabelWidth: Math.ceil(Math.max(firstYearLabel.implicitWidth, firstMonthLabel.implicitWidth, firstWeekLabel.implicitWidth, firstDateLabel.implicitWidth))
    readonly property int periodLastLabelWidth: Math.ceil(Math.max(lastYearLabel.implicitWidth, lastMonthLabel.implicitWidth, lastWeekLabel.implicitWidth, lastDateLabel.implicitWidth))
    readonly property int periodFieldsWidth: Math.max(Math.ceil(calendarSelectionCheck.implicitWidth), periodFirstLabelWidth + Theme.gap + periodColumnWidth + Theme.spacingLg + periodLastLabelWidth + Theme.gap + periodColumnWidth)
    readonly property bool periodShortcutsBeside: periodRow.width >= periodFieldsWidth + Theme.spacingLg * 2 + periodShortcutWidth + Theme.cardGap * 2
    readonly property int periodAreaWidth: periodFieldsWidth + (periodShortcutsBeside ? Theme.spacingLg * 2 + periodShortcutWidth : 0) + Theme.cardGap * 2
    // The calendar: a month name with its year and two week labels, its scroll bar and margins.
    readonly property int isoCalendarMinWidth: widestTextWidth([qsTr("Setembro/0000")]) + widestTextWidth([qsTr("Primeira semana")]) + widestTextWidth([qsTr("Última semana")]) + Theme.cardGap * 4 + Theme.spacingLg
    readonly property bool periodCalendarBeside: periodRow.width >= periodAreaWidth + periodRow.columnSpacing + isoCalendarMinWidth
    // Owner 2026-12-09: "Metricas" (the data) and "Grafico" (the options of the chart), each with
    // two pairs of label and field per row, far apart ("ta tudo encavalado"), or one pair when
    // the row does not hold two beside the help. Both boxes share one label width and one field
    // width, the widest option of all, so their columns line up and no column changes with the
    // option chosen.
    readonly property int breakdownBoxesWidth: Math.ceil(divisionBreakdownBox.implicitWidth + sectorBreakdownBox.implicitWidth + personBreakdownBox.implicitWidth) + Theme.gap * 2
    readonly property int stateFilterWidth: widestTextWidth([qsTr("Todas (ex.: ADM, AAD)"), qsTr("Indisponível nesta métrica")]) + stateFilterField.leftPadding + stateFilterField.rightPadding + Theme.spacingSm + stateChooserButton.implicitWidth
    readonly property int metricsFieldWidth: Math.max(comboWidth(metricCombo, metricCombo.model), comboWidth(grainCombo, grainCombo.model), comboWidth(roleCombo, roleCombo.model), comboWidth(sortCombo, sortCombo.model), comboWidth(legendCombo, legendCombo.model), breakdownBoxesWidth, stateFilterWidth)
    readonly property int chartFieldWidth: metricsFieldWidth
    readonly property int metricsLabelWidth: Math.ceil(Math.max(metricLabel.implicitWidth, grainLabel.implicitWidth, breakdownLabel.implicitWidth, roleLabel.implicitWidth, sortLabel.implicitWidth, stateLabel.implicitWidth, legendLabel.implicitWidth, warningLabel.implicitWidth))
    // Owner 2026-12-09 ("botoes e textos de tamanhos consistentes"): the quick reports share the
    // width of the widest of them (were 160, 180 and 190 px, each its own).
    readonly property int quickReportWidth: Math.max(Math.ceil(overdueByAreaButton.implicitWidth), widestTextWidth([qsTr("Prazo das pendentes por área"), qsTr("Executadas por pessoa"), qsTr("Executadas/setor semana"), qsTr("Executadas/setor mês ISO"), qsTr("Executadas setor/pessoa")]) + overdueByAreaButton.leftPadding + overdueByAreaButton.rightPadding)
    // The room between two pairs of a row, and between a box and its help.
    readonly property int pairGap: Theme.spacingLg * 3
    readonly property int areaHelpGap: Theme.spacingLg * 2
    readonly property int helpMinWidth: metricsFieldWidth
    readonly property int pairWidth: metricsLabelWidth + Theme.gap + metricsFieldWidth
    readonly property real areaInnerWidth: metricsArea.width - Theme.cardGap * 2
    readonly property int metricsPairsPerRow: areaInnerWidth >= pairWidth * 2 + pairGap + areaHelpGap + helpMinWidth ? 2 : 1
    // The help beside the fields when the box holds both, else under them, three lines high with
    // its scroll bar (a narrow window or a larger font).
    // The four check boxes of "Grafico" in two columns when the box holds them (read from each
    // box, not from their grid, whose width follows this choice).
    readonly property bool chartOptionsTwoColumns: areaInnerWidth >= Math.max(hideZeroCheck.implicitWidth, hideZeroSeriesCheck.implicitWidth) + Theme.cardGap * 2 + Math.max(includeEmptyPeopleCheck.implicitWidth, listZeroCheck.implicitWidth)
    // The left part of "Grafico" is as wide as its pairs or its check boxes, whichever is wider
    // (measured 2026-12-09 with the large font at 760 px: the boxes, 496 px, pushed the
    // commands past the border when only the pairs, 347 px, were counted).
    readonly property bool helpBeside: areaInnerWidth >= Math.max(pairWidth * metricsPairsPerRow + (metricsPairsPerRow - 1) * pairGap, chartOptions.implicitWidth) + areaHelpGap + helpMinWidth
    readonly property int helpBelowHeight: Theme.controlHeight * 3

    // The room before the label of a pair that is not the first of its row.
    function metricsPairMargin(pair) {
        return pair % root.metricsPairsPerRow === 0 ? 0 : root.pairGap - Theme.gap;
    }

    // Owner 2026-12-09: the help at the right of "Metricas" and "Grafico" ("sem explicar
    // absolutamente nada"). Only what the program does: docs/contracts/sam-ssa-analytics.md
    // sections 9.6, 9.7, 10.1 and 10.2, and the options of this form.
    readonly property string metricsHelp: qsTr("<b>Métrica</b>: o que o gráfico conta. Cadastradas: SSAs cadastradas no período (semana de cadastro), pelo setor executor. Emitidas: as mesmas, pelo setor emissor. Executadas: SSAs em STE ou SES, pela semana de execução. Atenção parcial, SPG, APG, APL, Pendentes e Prazo das pendentes: o estoque de hoje, guardado semana a semana; Pendentes são as SSAs fora de SCA, SES e STE.<br><b>Papel da pessoa</b>: com Pessoa marcada no gráfico, qual pessoa da SSA conta: solicitante, planejamento/programação ou execução.<br><b>Situação atual</b>: %1<br><b>Janela de alerta em dias</b>: só em Prazo das pendentes; a pendente cuja data limite vence em até esse número de dias conta como em alerta; com a data limite já passada, conta como atrasada.").arg(root.stateFilterHelp)
    readonly property string chartHelp: qsTr("<b>Granularidade do gráfico</b>: separa as barras por Divisão, Setor e Pessoa, em qualquer combinação; nenhuma marcada é o total.<br><b>Legenda</b>: no gráfico, ou separada por setor, por divisão ou geral, em ordem alfabética.<br><b>Ordenação</b>: a ordem padrão, ou os setores em ordem alfabética.<br><b>Granularidade no tempo</b>: Acumulado no período soma o período todo; Separado por semana ISO dá uma barra por semana; Separado por mês ISO, uma por mês ISO (cada semana conta no mês da sua quinta-feira).<br><b>Ocultar categorias / séries sem ocorrências</b>: tira do gráfico o que não teve nenhuma SSA. <b>Incluir pessoas sem ocorrências</b> (com Pessoa marcada): mostra também quem não teve SSA. <b>Listar valores zero</b>: lista à parte o que ficou em zero.")

    FontMetrics {
        id: formTextMetrics

        font: metricCombo.font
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

    // One titled area of the form (owner 2026-12-01), like the division, sector and person boxes.
    // An area with no title has no title line.
    component AreaBox: Rectangle {
        default property alias content: areaColumn.data
        property alias title: areaTitle.text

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

            Label {
                id: areaTitle

                visible: text.length > 0
                color: Theme.text
                font.bold: true
            }
        }
    }

    // Owner 2026-12-09: a help in the free room at the right of a box, as high as the box, with a
    // scroll bar when its text does not fit.
    component HelpBox: Rectangle {
        id: helpBox

        required property string text

        color: Theme.panelRaised
        border.color: Theme.border
        radius: Theme.radiusSoft

        Flickable {
            id: helpFlick

            anchors.fill: parent
            anchors.margins: Theme.cardGap
            contentWidth: width
            contentHeight: helpText.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            // Shown whenever the text does not fit.
            ScrollBar.vertical: ScrollBar {
                policy: helpFlick.contentHeight > helpFlick.height ? ScrollBar.AlwaysOn : ScrollBar.AsNeeded
            }

            Label {
                id: helpText

                // The room of the scroll bar stays free at the right.
                width: helpFlick.width - Theme.spacingLg
                text: helpBox.text
                textFormat: Text.StyledText
                color: Theme.text
                wrapMode: Text.Wrap
            }
        }
    }

    // One list of the form: divisions, sectors or people. Owner 2026-12-08 (item 9): after a
    // cancel or a failure of the list request it offers "Tentar de novo"; showing only its title
    // and that button is spec A R3 (Claude), not asked to the owner.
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
        Layout.preferredHeight: 216
        color: Theme.panel
        border.color: Theme.border
        radius: Theme.radius

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: Theme.gap

            Label {
                text: listBox.title
                color: Theme.text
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
        // Claude recommendation, pending owner questionnaire A-Q1: first in the list and dimmed.
        property bool withoutData: false
        signal toggled(bool selected)

        readonly property color optionBackground: checked ? Theme.accentSoft : Theme.panelRaised
        readonly property color optionForeground: Theme.readableText(optionBackground, checked ? Theme.accentStrong : Theme.text)
        readonly property real textContrast: Theme.contrastRatio(optionForeground, optionBackground)
        readonly property bool focusHighlighted: activeFocus
        readonly property string shownText: withoutData ? qsTr("%1 (sem dados no período)").arg(displayText) : displayText

        objectName: optionObjectName
        width: ListView.view ? ListView.view.width : implicitWidth
        implicitHeight: Math.max(32, optionLabel.implicitHeight + 10)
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
            anchors.leftMargin: 7
            anchors.verticalCenter: parent.verticalCenter
            width: 16
            height: 16
            radius: 4
            color: selectionOption.checked ? Theme.accent : Theme.panel
            border.color: selectionOption.checked ? Theme.accentStrong : Theme.border

            Rectangle {
                visible: selectionOption.checked
                anchors.centerIn: parent
                width: 8
                height: 8
                radius: 2
                color: Theme.readableText(optionIndicator.color, Theme.accentText)
            }
        }

        Text {
            id: optionLabel

            anchors.left: optionIndicator.right
            anchors.right: parent.right
            anchors.leftMargin: 8
            anchors.rightMargin: 7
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

        function openBelow(field) {
            picker.shownYear = picker.selected.getFullYear();
            picker.shownMonth = picker.selected.getMonth();
            const origin = field.mapToItem(picker.parent, 0, 0);
            picker.x = Theme.clampedPopupX(picker.parent.width, origin.x + picker.implicitWidth, picker.implicitWidth);
            picker.y = Theme.clampedPopupY(picker.parent.height, origin.y, field.height, picker.implicitHeight);
            picker.open();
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
            // The three lists always filter, whatever the breakdown (Claude reading of owner item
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
    // Claude reading: they are asked when the edit ends (the field loses the focus, Enter, the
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
    // ("Ano ate agora" stops clearing). Claude reading (coordinator), pending owner
    // questionnaire A-Q3: a pick in one list never clears another. A sector or person the new
    // lists lack stays checked, shown as without data (the look: Claude recommendation, pending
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

    function setGrainIndex(index) {
        grainCombo.currentIndex = index;
        root.invalidateCustomAnalysis();
    }

    // Owner 2026-12-08 (item 4): nothing deleted without a warning. Claude reading: a new metric
    // or person role keeps the divisions, sectors and people chosen; the ones its lists do not
    // have stay checked, shown as without data (the look: Claude recommendation, pending owner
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

    function setPersonRoleIndex(index) {
        return root.changePersonRole(index);
    }

    // Returns whether it asked for the dimensions. A stepped field (the year of the month) asks
    // for them when the steps stop.
    function applyPeriod(period, scope, stepped) {
        root.periodScope = scope === undefined ? 0 : scope;
        root.periodYear = period.year;
        // Owner 2026-12-08 (item 4): screen and filtered data agree. Claude reading: a month is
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
    // Claude recommendation, pending owner questionnaire A (section 3.2, point 5): the other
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

    function notifyFirstWeekEdited(week) {
        root.firstWeek = week;
        root.onPeriodEdited();
    }

    // "Selecionar todas" adds the values the search shows and keeps the checked ones it hides.
    function withAllShown(chosen, shown) {
        return chosen.filter(value => shown.indexOf(value) < 0).concat(shown);
    }

    // Each list clears only itself (Claude reading of owner item 4, pending owner questionnaire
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
    // Owner 2026-12-08 (questionnaire item 5): three boxes. Spec B 3.5 (Claude reading, not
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
    // from another report would narrow a report by area unseen (review R2-01 2026-12-09; Claude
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
    // Claude recommendation, pending owner questionnaire A-Q1: first in its list.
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
            const value = root.analyticsViewModel.warningWindowDays;
            customWarningField.text = value === undefined || value === null ? "" : String(value);
        }

        function onDimensionValuesChanged() {
            // Cleared lists (import, database switch) are not a result; their reload is.
            if (Object.keys(root.analyticsViewModel.dimensionValues).length === 0)
                return;
            // Owner 2026-12-08 (questionnaire item 4): nothing deleted without a warning, so new
            // lists never uncheck a value. Claude choice 2026-12-08, not asked to the owner: only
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
        root.calendarSelection = options.calendar_visible === 1;
        root.hideZeroCategories = options.hide_zero_categories === 1;
        root.hideZeroSeries = options.hide_zero_series === 1;
        root.includeEmptyPeople = options.include_empty_people === 1;
        root.listZeroValues = options.list_zero_values === 1;
        customChart.tableVisible = options.chart_table === 1;
        if (!atOpening && listsChange)
            root.invalidateCustomAnalysisIfActive();
    }

    Component.onCompleted: {
        const value = root.analyticsViewModel.warningWindowDays;
        customWarningField.text = value === undefined || value === null ? "" : String(value);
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

                        // Each line: a label, a field, a second label and a second field, in the
                        // same columns; Theme.gap from a label to its field, Theme.spacingLg
                        // between the two pairs.
                        GridLayout {
                            objectName: "analyticsCustomPeriodGrid"
                            columns: 5
                            columnSpacing: Theme.gap
                            rowSpacing: Theme.gap

                            Label {
                                id: firstYearLabel

                                Layout.row: 0
                                Layout.column: 0
                                text: qsTr("Ano inicial")
                                color: Theme.text
                            }
                            AppSpinBox {
                                id: firstYearField

                                objectName: "analyticsCustomFirstYear"
                                Layout.row: 0
                                Layout.column: 1
                                Layout.preferredWidth: root.periodFieldWidth
                                from: 2000
                                to: 2200
                                locale: Qt.locale("C")
                                modelValue: root.firstYear
                                editable: true
                                onValueModified: {
                                    root.firstYear = value;
                                    root.onRangeTyped();
                                }
                            }
                            Label {
                                id: lastYearLabel

                                Layout.row: 0
                                Layout.column: 2
                                Layout.leftMargin: Theme.spacingLg - Theme.gap
                                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                text: qsTr("Ano final")
                                color: Theme.text
                            }
                            AppSpinBox {
                                objectName: "analyticsCustomLastYear"
                                Layout.row: 0
                                Layout.column: 3
                                Layout.preferredWidth: root.periodFieldWidth
                                from: 2000
                                to: 2200
                                locale: Qt.locale("C")
                                modelValue: root.lastYear
                                editable: true
                                onValueModified: {
                                    root.lastYear = value;
                                    root.onRangeTyped();
                                }
                            }

                            // Owner 2026-12-09: "Mes inicial" and "Mes final" in place of the month
                            // with side arrows, in boxes exactly as wide as a year with the same
                            // up and down arrows, showing the short month name; each starts or ends
                            // the range in the year beside it (Ano inicial, Ano final).
                            Label {
                                id: firstMonthLabel

                                Layout.row: 1
                                Layout.column: 0
                                text: qsTr("Mês inicial")
                                color: Theme.text
                            }
                            AppSpinBox {
                                objectName: "analyticsCustomMonthStart"
                                Layout.row: 1
                                Layout.column: 1
                                Layout.preferredWidth: root.periodFieldWidth
                                from: 1
                                to: 12
                                modelValue: root.firstMonth
                                editable: true
                                textFromValue: (value, locale) => root.monthAbbreviations[value - 1] ?? ""
                                valueFromText: (text, locale) => root.monthFromText(text, root.firstMonth)
                                validator: RegularExpressionValidator {
                                    regularExpression: /[A-Za-z]{0,3}|[0-9]{1,2}/
                                }
                                // Stepped by the arrows or the wheel: the lists wait for the steps
                                // to stop (spec D 10a).
                                onValueModified: root.applyMonthRange(root.firstYear, value, root.lastYear, root.lastMonth, true)
                            }
                            Label {
                                id: lastMonthLabel

                                Layout.row: 1
                                Layout.column: 2
                                Layout.leftMargin: Theme.spacingLg - Theme.gap
                                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                text: qsTr("Mês final")
                                color: Theme.text
                            }
                            AppSpinBox {
                                objectName: "analyticsCustomMonthEnd"
                                Layout.row: 1
                                Layout.column: 3
                                Layout.preferredWidth: root.periodFieldWidth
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

                            Label {
                                id: firstWeekLabel

                                Layout.row: 2
                                Layout.column: 0
                                text: qsTr("Semana inicial")
                                color: Theme.text
                            }
                            AppSpinBox {
                                objectName: "analyticsCustomFirstWeek"
                                Layout.row: 2
                                Layout.column: 1
                                Layout.preferredWidth: root.periodFieldWidth
                                from: 1
                                to: 53
                                modelValue: root.firstWeek
                                editable: true
                                onValueModified: {
                                    root.firstWeek = value;
                                    root.onRangeTyped();
                                }
                            }
                            Label {
                                id: lastWeekLabel

                                Layout.row: 2
                                Layout.column: 2
                                Layout.leftMargin: Theme.spacingLg - Theme.gap
                                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                text: qsTr("Semana final")
                                color: Theme.text
                            }
                            AppSpinBox {
                                objectName: "analyticsCustomLastWeek"
                                Layout.row: 2
                                Layout.column: 3
                                Layout.preferredWidth: root.periodFieldWidth
                                from: 1
                                to: 53
                                modelValue: root.lastWeek
                                editable: true
                                onValueModified: {
                                    root.lastWeek = value;
                                    root.onRangeTyped();
                                }
                            }
                            // Owner 2026-12-09: "Selecionar via calendario" is an option, a check box,
                            // not a command. On, the two dates pick the first and the last week (the
                            // ISO week of each day); off, they show the range, dimmed.
                            AppCheckBox {
                                id: calendarSelectionCheck

                                objectName: "analyticsCustomCalendarSelection"
                                Layout.row: 3
                                Layout.column: 0
                                Layout.columnSpan: 4
                                text: qsTr("Selecionar via calendário")
                                checked: root.calendarSelection
                                onToggled: root.calendarSelection = checked
                            }
                            Label {
                                id: firstDateLabel

                                Layout.row: 4
                                Layout.column: 0
                                text: qsTr("Data inicial")
                                color: root.calendarSelection ? Theme.text : Theme.mutedText
                            }
                            DateField {
                                id: firstDateField

                                objectName: "analyticsCustomFirstDate"
                                Layout.row: 4
                                Layout.column: 1
                                Layout.preferredWidth: root.periodDateWidth
                                day: root.firstDate
                                monthNames: root.monthNames
                                enabled: root.calendarSelection
                                onPicked: chosen => root.applyDateRange(chosen, null)
                            }
                            Label {
                                id: lastDateLabel

                                Layout.row: 4
                                Layout.column: 2
                                Layout.leftMargin: Theme.spacingLg - Theme.gap
                                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                text: qsTr("Data final")
                                color: root.calendarSelection ? Theme.text : Theme.mutedText
                            }
                            DateField {
                                objectName: "analyticsCustomLastDate"
                                Layout.row: 4
                                Layout.column: 3
                                Layout.preferredWidth: root.periodDateWidth
                                day: root.lastDate
                                monthNames: root.monthNames
                                enabled: root.calendarSelection
                                onPicked: chosen => root.applyDateRange(null, chosen)
                            }

                            // The four shortcuts in one column, the width of the widest, beside the
                            // fields with no box of their own, or under them in a narrow box.
                            ColumnLayout {
                                objectName: "analyticsCustomPeriodShortcutsArea"
                                Layout.row: root.periodShortcutsBeside ? 0 : 5
                                Layout.column: root.periodShortcutsBeside ? 4 : 0
                                Layout.rowSpan: root.periodShortcutsBeside ? 5 : 1
                                Layout.columnSpan: root.periodShortcutsBeside ? 1 : 4
                                Layout.leftMargin: root.periodShortcutsBeside ? Theme.spacingLg * 2 - Theme.gap : 0
                                Layout.alignment: Qt.AlignTop
                                spacing: Theme.gap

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

                        // Owner 2026-12-09: the ISO text stays, said right ("de sua quinta feira???
                        // de qual delas?"): the week counts in the month of its own Thursday.
                        Label {
                            objectName: "analyticsCustomIsoRangeSummary"
                            Layout.fillWidth: true
                            text: qsTr("Semanas ISO de %1 a %2. Cada semana (segunda a domingo) conta no mês em que cai a quinta-feira dela.").arg(root.isoWeekLabel(root.firstYear, root.firstWeek)).arg(root.isoWeekLabel(root.lastYear, root.lastWeek))
                            color: Theme.mutedText
                            wrapMode: Text.Wrap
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
                        Layout.minimumWidth: root.isoCalendarMinWidth
                        Layout.alignment: Qt.AlignTop
                        title: qsTr("Calendário SOM/ISO %1").arg(root.lastYear)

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
                            }

                            ColumnLayout {
                                id: isoCalendarColumn

                                // The room of the scroll bar stays free at the right.
                                width: isoCalendarFlick.width - Theme.spacingLg
                                spacing: Theme.gap

                                // The table keeps its columns together at the left (they spread
                                // over the whole box before).
                                GridLayout {
                                    columns: 3
                                    columnSpacing: Theme.spacingLg * 2

                                    Label {
                                        Layout.row: 0
                                        Layout.column: 0
                                        text: qsTr("Mês ISO")
                                        color: Theme.mutedText
                                        font.bold: true
                                    }
                                    Label {
                                        Layout.row: 0
                                        Layout.column: 1
                                        text: qsTr("Primeira semana")
                                        color: Theme.mutedText
                                        font.bold: true
                                    }
                                    Label {
                                        Layout.row: 0
                                        Layout.column: 2
                                        text: qsTr("Última semana")
                                        color: Theme.mutedText
                                        font.bold: true
                                    }
                                    Repeater {
                                        model: isoMonthCalendar.months

                                        delegate: Label {
                                            required property int index
                                            required property var modelData

                                            objectName: "analyticsIsoMonthCalendarRow-" + String(modelData.month)
                                            Layout.row: index + 1
                                            Layout.column: 0
                                            text: root.monthNames[modelData.month - 1] + "/" + String(modelData.year)
                                            color: Theme.text
                                        }
                                    }
                                    Repeater {
                                        model: isoMonthCalendar.months

                                        delegate: Label {
                                            required property int index
                                            required property var modelData

                                            objectName: "analyticsIsoMonthCalendarFirstWeek-" + String(modelData.month)
                                            Layout.row: index + 1
                                            Layout.column: 1
                                            text: modelData.firstWeekLabel
                                            color: Theme.text
                                        }
                                    }
                                    Repeater {
                                        model: isoMonthCalendar.months

                                        delegate: Label {
                                            required property int index
                                            required property var modelData

                                            objectName: "analyticsIsoMonthCalendarLastWeek-" + String(modelData.month)
                                            Layout.row: index + 1
                                            Layout.column: 2
                                            text: modelData.lastWeekLabel
                                            color: Theme.text
                                        }
                                    }
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: qsTr("Semanas SOM: segunda a domingo; o mês ISO é definido pela quinta-feira. Feriados e dias-ponte SOM não carregados.")
                                    color: Theme.mutedText
                                    wrapMode: Text.Wrap
                                }
                            }
                        }
                    }
                }

                // Owner 2026-12-08 (questionnaire item 6): comfortable spacing. Claude
                // recommendation, pending owner questionnaire 2, block E2 (the 4 x 2 grid of the
                // F1 review): four pairs of label and field in each of two rows, or two pairs
                // when the row does not hold four; every field one width.
                // Owner 2026-12-09: "Metricas" holds the data of the chart (Metrica, Papel da
                // pessoa, Situacao atual, Janela de alerta); its columns far apart ("ta tudo
                // encavalado"); a help with a scroll bar in the free room at its right.
                AreaBox {
                    id: metricsArea

                    objectName: "analyticsCustomMetricsArea"
                    title: qsTr("Métricas")

                    // The help beside the fields, or under them when the box does not hold both.
                    GridLayout {
                        Layout.fillWidth: true
                        columns: root.helpBeside ? 2 : 1
                        columnSpacing: root.areaHelpGap
                        rowSpacing: Theme.gap

                        GridLayout {
                            id: customOptionsGrid

                            Layout.alignment: Qt.AlignTop
                            columns: root.metricsPairsPerRow * 2
                            columnSpacing: Theme.gap
                            rowSpacing: Theme.gap

                            Label {
                                id: metricLabel

                                Layout.preferredWidth: root.metricsLabelWidth
                                text: qsTr("Métrica")
                                color: Theme.text
                            }
                            AppComboBox {
                                id: metricCombo

                                objectName: "analyticsMetric"
                                Layout.preferredWidth: root.metricsFieldWidth
                                model: [qsTr("Cadastradas"), qsTr("Executadas"), qsTr("Atenção parcial"), "SPG", "APG", "APL", qsTr("Pendentes"), qsTr("Emitidas"), qsTr("Prazo das pendentes")]
                                onActivated: root.changeMetric(currentIndex)
                            }
                            Label {
                                id: roleLabel

                                Layout.preferredWidth: root.metricsLabelWidth
                                Layout.leftMargin: root.metricsPairMargin(1)
                                text: qsTr("Papel da pessoa")
                                color: Theme.text
                            }
                            AppComboBox {
                                id: roleCombo

                                objectName: "analyticsPersonRole"
                                Layout.preferredWidth: root.metricsFieldWidth
                                model: [qsTr("Solicitante"), qsTr("Planejamento/programação"), qsTr("Execução")]
                                currentIndex: 2
                                onActivated: root.changePersonRole(currentIndex)
                            }
                            Label {
                                id: stateLabel

                                Layout.preferredWidth: root.metricsLabelWidth
                                Layout.leftMargin: root.metricsPairMargin(2)
                                text: qsTr("Situação atual")
                                color: Theme.text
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
                                    ToolTip.delay: 500
                                    onTextEdited: root.setStateFilterText(text)
                                    onEditingFinished: root.commitStateFilter()

                                    RequiredOutline {
                                        objectName: "analyticsStateFilterRequired"
                                        missing: root.unknownStateCodes.length > 0
                                        hint: qsTr("Situação desconhecida: %1. Use um código da lista (botão ...).").arg(root.unknownStateCodes.join(", "))
                                    }
                                }
                                IconButton {
                                    id: stateChooserButton

                                    objectName: "analyticsStateChooserButton"
                                    hint: qsTr("Escolher situacoes da lista")
                                    symbol: "more"
                                    enabled: root.supportsStateFilter
                                    onClicked: stateChooser.open()
                                }
                            }
                            // Owner 2026-12-09 ("Janela de alerta em dias ... nao deve interferir em 90%
                            // dos graficos"): only "Prazo das pendentes" reads it, so it shows only with
                            // that metric; its place stays, so nothing moves (Claude choice, shown to the
                            // owner in the plan of 2026-12-09).
                            Label {
                                id: warningLabel

                                Layout.preferredWidth: root.metricsLabelWidth
                                Layout.leftMargin: root.metricsPairMargin(3)
                                opacity: root.requiresWarning ? 1 : 0
                                text: qsTr("Janela de alerta em dias")
                                color: Theme.text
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
                                ToolTip.delay: 500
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
                        HelpBox {
                            objectName: "analyticsCustomMetricsHelp"
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            Layout.minimumWidth: root.helpBeside ? root.helpMinWidth : 0
                            Layout.preferredHeight: root.helpBeside ? 0 : root.helpBelowHeight
                            text: root.metricsHelp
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
                            Layout.preferredHeight: Theme.controlHeight
                            titles: [qsTr("Juntos"), qsTr("Por período")]
                            tabObjectNames: ["analyticsQuickReportsTogether", "analyticsQuickReportsByPeriod"]
                            onCurrentIndexChanged: root.editOption("quick_reports", currentIndex)
                        }

                        Flow {
                            id: customQuickPresetFlow

                            objectName: "analyticsCustomQuickPresetFlow"
                            Layout.fillWidth: true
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
                        ActionButton {
                            objectName: "analyticsQuickOverdueByArea"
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

                                delegate: Label {
                                    required property int index
                                    required property string modelData

                                    Layout.row: index
                                    Layout.column: 0
                                    text: modelData
                                    color: Theme.text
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
                                    Layout.fillWidth: true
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
                    // columns ("utilizar os dois na mesma area"), with a help at its right; its two
                    // commands stay in its corner.
                    AreaBox {
                        id: chartArea

                        objectName: "analyticsCustomChartArea"
                        Layout.row: 0
                        title: qsTr("Gráfico")

                        GridLayout {
                            Layout.fillWidth: true
                            columns: root.helpBeside ? 2 : 1
                            columnSpacing: root.areaHelpGap
                            rowSpacing: Theme.gap

                            ColumnLayout {
                                id: chartColumn

                                Layout.alignment: Qt.AlignTop
                                spacing: Theme.gap

                                GridLayout {
                                    id: chartChoicesGrid

                                    objectName: "analyticsChartChoices"
                                    columns: root.metricsPairsPerRow * 2
                                    columnSpacing: Theme.gap
                                    rowSpacing: Theme.gap

                                    // Owner 2026-12-09: the former "Quebra" ("que termo e esse quebra? ...
                                    // colocando como Granularidade do grafico"); three independent boxes
                                    // (owner 2026-12-08, questionnaire item 5).
                                    Label {
                                        id: breakdownLabel

                                        Layout.preferredWidth: root.metricsLabelWidth
                                        text: qsTr("Granularidade do gráfico")
                                        color: Theme.text
                                    }
                                    RowLayout {
                                        objectName: "analyticsBreakdownBoxes"
                                        // A layout fills its cell by default; the fields keep one width.
                                        Layout.fillWidth: false
                                        Layout.preferredWidth: root.chartFieldWidth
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
                                    Label {
                                        id: legendLabel

                                        Layout.preferredWidth: root.metricsLabelWidth
                                        Layout.leftMargin: root.metricsPairMargin(1)
                                        text: qsTr("Legenda")
                                        color: Theme.text
                                    }
                                    AppComboBox {
                                        id: legendCombo

                                        objectName: "analyticsLegendMode"
                                        Layout.preferredWidth: root.chartFieldWidth
                                        model: [qsTr("No gráfico"), qsTr("Separada por setor"), qsTr("Separada por divisão"), qsTr("Separada geral (A-Z)")]
                                        Accessible.name: qsTr("Legenda no gráfico ou separada, em ordem alfabética")
                                    }
                                    Label {
                                        id: sortLabel

                                        Layout.preferredWidth: root.metricsLabelWidth
                                        Layout.leftMargin: root.metricsPairMargin(2)
                                        text: qsTr("Ordenação")
                                        color: Theme.text
                                    }
                                    AppComboBox {
                                        id: sortCombo

                                        objectName: "analyticsCategorySort"
                                        Layout.preferredWidth: root.chartFieldWidth
                                        model: [qsTr("Ordem padrão"), qsTr("Setor alfabético")]
                                        onActivated: root.invalidateCustomChart()
                                    }
                                    Label {
                                        id: grainLabel

                                        Layout.preferredWidth: root.metricsLabelWidth
                                        Layout.leftMargin: root.metricsPairMargin(3)
                                        text: qsTr("Granularidade no tempo")
                                        color: Theme.text
                                    }
                                    AppComboBox {
                                        id: grainCombo

                                        objectName: "analyticsGrain"
                                        Layout.preferredWidth: root.chartFieldWidth
                                        model: [qsTr("Acumulado no período"), qsTr("Separado por semana ISO"), qsTr("Separado por mês ISO")]
                                        onActivated: root.invalidateCustomAnalysis()
                                    }
                                }

                                GridLayout {
                                    id: chartOptions

                                    objectName: "analyticsCustomChartOptions"
                                    Layout.minimumWidth: implicitWidth
                                    flow: GridLayout.TopToBottom
                                    // Two columns, or one when the box does not hold two (a larger
                                    // font in a narrow window).
                                    rows: root.chartOptionsTwoColumns ? 2 : 4
                                    columnSpacing: Theme.cardGap * 2
                                    rowSpacing: Theme.spacingSm

                                    AppCheckBox {
                                        id: hideZeroCheck

                                        objectName: "analyticsHideZeroCategories"
                                        text: qsTr("Ocultar categorias sem ocorrências")
                                        checked: root.hideZeroCategories
                                        onToggled: root.hideZeroCategories = hideZeroCheck.checked
                                    }
                                    AppCheckBox {
                                        id: hideZeroSeriesCheck

                                        objectName: "analyticsHideZeroSeries"
                                        text: qsTr("Ocultar séries sem ocorrências")
                                        checked: root.hideZeroSeries
                                        onToggled: root.hideZeroSeries = hideZeroSeriesCheck.checked
                                    }
                                    AppCheckBox {
                                        id: includeEmptyPeopleCheck

                                        objectName: "analyticsIncludeEmptyPeople"
                                        text: qsTr("Incluir pessoas sem ocorrências")
                                        enabled: root.breakdownPerson
                                        checked: root.includeEmptyPeople
                                        onToggled: {
                                            root.includeEmptyPeople = includeEmptyPeopleCheck.checked;
                                            root.invalidateCustomChart();
                                        }
                                    }
                                    AppCheckBox {
                                        id: listZeroCheck

                                        objectName: "analyticsListZeroValues"
                                        text: qsTr("Listar valores zero")
                                        checked: root.listZeroValues
                                        onToggled: root.listZeroValues = listZeroCheck.checked
                                    }
                                }
                            }
                            HelpBox {
                                objectName: "analyticsCustomChartHelp"
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                Layout.minimumWidth: root.helpBeside ? root.helpMinWidth : 0
                                Layout.preferredHeight: root.helpBeside ? 0 : root.helpBelowHeight
                                text: root.chartHelp
                            }
                        }

                        // The two commands in the bottom right corner of the box, under the help
                        // (2026-12-09: inside the box at any width; they went past its border).
                        RowLayout {
                            id: chartCommands

                            Layout.alignment: Qt.AlignRight
                            spacing: Theme.gap

                            Label {
                                visible: root.hideZeroCategories && customChart.hiddenZeroCategoryCount > 0
                                text: qsTr("%1 categoria(s) zero ocultada(s)").arg(customChart.hiddenZeroCategoryCount)
                                color: Theme.mutedText
                            }
                            ActionButton {
                                objectName: "analyticsGenerateChart"
                                text: qsTr("Gerar gráfico")
                                enabled: root.canAnalyze
                                onClicked: root.runAnalysis()
                            }
                            ActionButton {
                                objectName: "analyticsCancelCustomAnalysis"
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

            GridLayout {
                Layout.fillWidth: true
                Layout.leftMargin: Theme.gap
                Layout.rightMargin: Theme.gap
                columns: width >= 900 ? 3 : 1
                columnSpacing: Theme.cardGap
                rowSpacing: Theme.cardGap

                // Claude reading of owner item 4 (owner questionnaire 2, block E1 (b)): the three
                // lists always filter the chart. Owner 2026-12-08 (questionnaire item 9): after a
                // cancel or a failure of their request each shows "Tentar de novo".
                ListBox {
                    objectName: "analyticsDivisionBox"
                    title: qsTr("Divisões")
                    failed: root.listsFailed
                    retryObjectName: "analyticsRetryDivisions"
                    onRetryRequested: root.refreshDimensions()

                    AppTextField {
                        objectName: "analyticsDivisionSearch"
                        Layout.fillWidth: true
                        placeholderText: qsTr("Pesquisar código, nome ou departamento")
                        text: root.divisionSearchText
                        onTextEdited: root.divisionSearchText = text
                    }
                    // Owner 2026-12-09: icons where an icon fits, not text buttons.
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.gap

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
                        Item {
                            Layout.fillWidth: true
                        }
                    }
                    // Claude recommendation, pending owner questionnaire A-Q2: nothing checked is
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

                    AppTextField {
                        objectName: "analyticsSectorSearch"
                        Layout.fillWidth: true
                        placeholderText: qsTr("Pesquisar código, nome ou departamento")
                        text: root.sectorSearchText
                        onTextEdited: root.sectorSearchText = text
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.gap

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
                        Item {
                            Layout.fillWidth: true
                        }
                    }
                    // Claude recommendation, pending owner questionnaire A-Q2.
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
                    AppTextField {
                        objectName: "analyticsPeopleSearch"
                        Layout.fillWidth: true
                        placeholderText: qsTr("Pesquisar nome")
                        text: root.peopleSearchText
                        onTextEdited: root.peopleSearchText = text
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.gap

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
                        Item {
                            Layout.fillWidth: true
                        }
                    }
                    ListView {
                        objectName: "analyticsPeopleList"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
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
                // Owner 2026-12-08 (questionnaire item 4): screen and filtered data agree. Claude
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
                Timer {
                    id: chartSlowTimer

                    property bool elapsed: false

                    interval: Theme.slowLoadingDelayMs
                    running: root.chartLoading
                    // Only on a start: a single-shot timer sets running to false right after triggered.
                    onRunningChanged: {
                        if (running)
                            elapsed = false;
                    }
                    onTriggered: elapsed = true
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

                        Label {
                            Layout.fillWidth: true
                            text: customChart.zeroRows.length > 0 ? qsTr("Valores zero encontrados: %1").arg(customChart.zeroRows.length) : qsTr("Nenhum valor zero encontrado nos dados exibidos")
                            color: Theme.text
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
                        headers: [qsTr("Serie"), qsTr("Valor")]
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

        function updateGeometry() {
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
        padding: 10
        onAboutToShow: stateChooser.updateGeometry()
        // The lists follow the picked states (owner item 24). Claude reading: the picks are one
        // edit, so the lists follow them when the list closes.
        onClosed: root.commitStateFilter()
        onWidthChanged: {
            if (stateChooser.visible)
                stateChooser.updateGeometry();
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

        ColumnLayout {
            id: stateChooserColumn

            anchors.fill: parent
            spacing: 8

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Label {
                    Layout.fillWidth: true
                    text: qsTr("Situacao atual")
                    color: Theme.text
                    font.bold: true
                    elide: Text.ElideRight
                }
                ActionButton {
                    id: stateChooserClear

                    objectName: "analyticsStateChooserClear"
                    implicitWidth: Theme.popupActionButtonWidth
                    text: qsTr("Limpar")
                    Accessible.name: qsTr("Limpar situacoes escolhidas")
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
        onAccepted: customChart.saveCsvRows(selectedFile, qsTr("Categoria"), [qsTr("Serie"), qsTr("Valor")], customChart.zeroRows)
    }
}
