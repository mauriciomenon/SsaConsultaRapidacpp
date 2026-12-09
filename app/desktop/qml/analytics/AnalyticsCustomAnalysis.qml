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
    onIsoCalendarVisibleChanged: root.editOption("calendar_visible", root.isoCalendarVisible ? 1 : 0)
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
    property bool isoCalendarVisible: false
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
    property string stateFilterText: ""
    property bool initialDimensionsRequested: false
    property bool metricInitialized: false
    property bool quickPresetWaitingForDimensions: false
    // The waiting quick report had no division and no sector chosen, or lost the ones it kept:
    // it tries the default ones.
    property bool quickPresetDefaultScopePending: false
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
    readonly property string stateFilterHelp: qsTr("Conta so as SSAs que estao hoje nestas situacoes (situacao atual, nao a do periodo). Vale para Cadastradas, Executadas e Emitidas. Codigos separados por virgula; vazio conta todas. O botao ... lista as %1 situacoes.").arg(stateCodes.length)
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
    // Monday first, as the SAM weeks, with Portuguese day names.
    readonly property var calendarLocale: Qt.locale("pt_PT")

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
    // The metrics: four pairs of label and field in a row, or two when the row does not hold four.
    // Every field column has one width, the one of its widest option, so no column changes with
    // the option chosen.
    readonly property int breakdownBoxesWidth: Math.ceil(divisionBreakdownBox.implicitWidth + sectorBreakdownBox.implicitWidth + personBreakdownBox.implicitWidth) + Theme.gap * 2
    readonly property int stateFilterWidth: widestTextWidth([qsTr("Todas (ex.: ADM, AAD)"), qsTr("Indisponivel nesta metrica")]) + stateFilterField.leftPadding + stateFilterField.rightPadding + Theme.spacingSm + stateChooserButton.implicitWidth
    readonly property int metricsFieldWidth: Math.max(comboWidth(metricCombo, metricCombo.model), comboWidth(grainCombo, grainCombo.model), comboWidth(roleCombo, roleCombo.model), comboWidth(sortCombo, sortCombo.model), comboWidth(legendCombo, legendCombo.model), breakdownBoxesWidth, stateFilterWidth)
    readonly property int metricsLabelWidth: Math.ceil(Math.max(metricLabel.implicitWidth, grainLabel.implicitWidth, breakdownLabel.implicitWidth, roleLabel.implicitWidth, sortLabel.implicitWidth, stateLabel.implicitWidth, legendLabel.implicitWidth, warningLabel.implicitWidth))
    readonly property bool metricsWide: metricsArea.width - Theme.cardGap * 2 >= (metricsLabelWidth + Theme.gap + metricsFieldWidth) * 4 + Theme.spacingLg * 3
    readonly property int metricsPairsPerRow: metricsWide ? 4 : 2

    // The room before the label of a pair that is not the first of its row.
    function metricsPairMargin(pair) {
        return pair % root.metricsPairsPerRow === 0 ? 0 : Theme.spacingLg - Theme.gap;
    }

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
        readonly property string shownText: withoutData ? qsTr("%1 (sem dados no periodo)").arg(displayText) : displayText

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
        root.quickPresetDefaultScopePending = false;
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

    // The running month and any later one show the running month up to the current week; before,
    // they silently became the last complete month while the combo kept the picked month.
    function applyIsoReferenceMonth(year, month, stepped) {
        const current = root.currentMonthToDate();
        if (year * 12 + month >= current.year * 12 + current.month) {
            root.applyPeriod(current, 2, stepped);
            return;
        }
        root.applyPeriod(root.analyticsViewModel.isoMonthSelection(year, month), 2, stepped);
    }

    // "Ano ate agora" leaves month 0: a year change then starts at January instead of failing.
    // Two arguments: tests call it from C++, where the count must match.
    function applySelectedMonth(year, month) {
        root.applyIsoReferenceMonth(year, month >= 1 ? month : 1);
    }

    // The month the arrows step from: the one shown, or the running one when none is shown.
    function shownMonthOrCurrent() {
        return root.periodMonth >= 1 ? {
            year: root.periodYear,
            month: root.periodMonth
        } : root.currentMonthToDate();
    }

    function previousMonth() {
        const base = root.shownMonthOrCurrent();
        const previous = new Date(base.year, base.month - 2, 1);
        root.applySelectedMonth(previous.getFullYear(), previous.getMonth() + 1);
    }

    function nextMonth() {
        if (!root.canNavigateNextMonth)
            return;
        const base = root.shownMonthOrCurrent();
        const next = new Date(base.year, base.month, 1);
        root.applySelectedMonth(next.getFullYear(), next.getMonth() + 1);
    }

    function toggleIsoCalendar() {
        root.isoCalendarVisible = !root.isoCalendarVisible;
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
        root.selectedPeople = root.withAllShown(root.selectedPeople, root.dimensionList("people"));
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
    function applyQuickPreset(configureFn) {
        const nothingChosen = root.selectedDivisions.length === 0 && root.selectedSectors.length === 0;
        root.selectedPeople = [];
        // Only the dimensions the preset asked for complete the selection, in
        // onDimensionValuesChanged; a form that asked nothing does not take a later result.
        root.quickPresetWaitingForDimensions = configureFn();
        root.periodShortcutWaiting = false;
        root.quickPresetDefaultScopePending = nothingChosen && root.quickPresetWaitingForDimensions;
    }

    // Owner 2026-12-01: with nothing chosen a quick report starts on the default division and
    // sector, when the lists have both. Returns true when it chose them: their own lists, asked
    // here, complete the selection.
    function chooseDefaultQuickScope() {
        const division = root.analyticsViewModel.quickReportDefaultDivision;
        const sector = root.analyticsViewModel.quickReportDefaultSector;
        if (root.dimensionList("divisions").indexOf(division) < 0 || root.dimensionList("sectors").indexOf(sector) < 0)
            return false;
        root.selectedDivisions = [division];
        root.selectedSectors = [sector];
        // The view model shows a refused request; the people of the old lists are not taken.
        if (!root.requestDimensions())
            root.endQuickPreset();
        return true;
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
            // A waiting quick report none of whose kept divisions is in the lists of its metric
            // starts on the default scope, as a click with nothing chosen does (audit 2026-12-03
            // of P141 b; the test quick_report_that_lost_its_kept_scope_starts_on_the_default_scope).
            const divisions = root.dimensionList("divisions");
            if (!root.periodShortcutWaiting && divisions.length > 0 && root.selectedDivisions.length > 0 && !root.selectedDivisions.some(value => divisions.indexOf(value) >= 0)) {
                root.selectedDivisions = [];
                root.selectedSectors = [];
                root.quickPresetDefaultScopePending = true;
                if (!root.requestDimensions())
                    root.endQuickPreset();
                return;
            }
            // The default scope is tried once; its own lists then complete the selection below.
            const tryDefaultScope = root.quickPresetDefaultScopePending;
            root.quickPresetDefaultScopePending = false;
            if (tryDefaultScope && root.chooseDefaultQuickScope())
                return;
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
        root.isoCalendarVisible = options.calendar_visible === 1;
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

                // Owner 2026-12-08 (questionnaire item 6): the period shortcuts are a bubble of
                // their own. Claude reading (owner questionnaire 2, block E3): the period is a
                // bubble as wide as its fields; the shortcuts stand beside it, or under it when
                // the row does not hold both.
                // The filler is always there: without an item that can grow, the row would be no
                // wider than its bubbles and could never find room for them side by side.
                GridLayout {
                    id: periodRow

                    objectName: "analyticsCustomPeriodRow"
                    Layout.fillWidth: true
                    columns: 3
                    columnSpacing: Theme.cardGap
                    rowSpacing: Theme.cardGap

                    AreaBox {
                        id: periodArea

                        objectName: "analyticsCustomPeriodArea"
                        Layout.row: 0
                        Layout.column: 0
                        Layout.fillWidth: false
                        Layout.preferredWidth: root.periodAreaWidth
                        Layout.alignment: Qt.AlignTop
                        title: qsTr("Periodo")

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
                                enabled: root.calendarSelection
                                onPicked: picked => root.applyDateRange(picked, null)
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
                                enabled: root.calendarSelection
                                onPicked: picked => root.applyDateRange(null, picked)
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

                        // Owner rule (nothing grows or shrinks with its content): out of the month
                        // scope the line keeps its room, empty.
                        Label {
                            objectName: "analyticsCustomIsoRangeSummary"
                            Layout.fillWidth: true
                            opacity: root.periodScope === 2 ? 1 : 0
                            Accessible.ignored: root.periodScope !== 2
                            text: qsTr("Mes ISO de referencia: inicio %1; fim %2. Cada semana pertence ao mes de sua quinta-feira.").arg(root.isoWeekLabel(root.firstYear, root.firstWeek)).arg(root.isoWeekLabel(root.lastYear, root.lastWeek))
                            color: Theme.mutedText
                            wrapMode: Text.Wrap
                        }

                        Rectangle {
                            id: isoMonthCalendar

                            objectName: "analyticsIsoMonthCalendar"
                            property var months: root.analyticsViewModel.isoYearCalendar(root.periodYear)

                            Layout.fillWidth: true
                            Layout.preferredHeight: isoCalendarColumn.implicitHeight + Theme.cardGap * 2
                            visible: root.isoCalendarVisible
                            color: Theme.panelRaised
                            border.color: Theme.border
                            radius: Theme.radiusSoft

                            ColumnLayout {
                                id: isoCalendarColumn

                                anchors.fill: parent
                                anchors.margins: Theme.cardGap
                                spacing: Theme.gap

                                Label {
                                    Layout.fillWidth: true
                                    text: qsTr("Calendario SOM/ISO %1").arg(root.periodYear)
                                    color: Theme.text
                                    font.bold: true
                                }
                                GridLayout {
                                    Layout.fillWidth: true
                                    columns: 3
                                    columnSpacing: Theme.cardGap

                                    Label {
                                        Layout.row: 0
                                        Layout.column: 0
                                        Layout.fillWidth: true
                                        text: qsTr("Mes ISO")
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
                                        text: qsTr("Ultima semana")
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
                                            Layout.fillWidth: true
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
                                    text: qsTr("Semanas SOM: segunda a domingo; o mes ISO e definido pela quinta-feira. Feriados e dias-ponte SOM nao carregados.")
                                    color: Theme.mutedText
                                    wrapMode: Text.Wrap
                                }
                            }
                        }
                    }

                    // The four shortcuts in one column, the width of the widest.
                    AreaBox {
                        objectName: "analyticsCustomPeriodShortcutsArea"
                        Layout.row: root.periodShortcutsBeside ? 0 : 1
                        Layout.column: root.periodShortcutsBeside ? 1 : 0
                        Layout.fillWidth: false
                        Layout.preferredWidth: root.periodShortcutsAreaWidth
                        Layout.alignment: Qt.AlignTop

                        ActionButton {
                            id: yearToDateButton

                            objectName: "analyticsCustomYearToDate"
                            Layout.preferredWidth: root.periodShortcutWidth
                            text: qsTr("Ano ate agora")
                            secondary: true
                            onClicked: root.applyYearToDate()
                        }
                        ActionButton {
                            id: lastTwelveMonthsButton

                            objectName: "analyticsCustomLastTwelveMonths"
                            Layout.preferredWidth: root.periodShortcutWidth
                            text: qsTr("Ultimos 12 meses")
                            secondary: true
                            onClicked: root.applyLastTwelveMonths()
                        }
                        ActionButton {
                            id: lastMonthButton

                            objectName: "analyticsCustomLastMonth"
                            Layout.preferredWidth: root.periodShortcutWidth
                            text: qsTr("Ultimo mes")
                            secondary: true
                            onClicked: root.applyLastMonth()
                        }
                        ActionButton {
                            id: currentMonthToDateButton

                            objectName: "analyticsCustomCurrentMonthToDate"
                            Layout.preferredWidth: root.periodShortcutWidth
                            text: qsTr("Mes atual ate agora")
                            secondary: true
                            onClicked: root.applyCurrentMonthToDate()
                        }
                    }
                    // The bubbles do not fill the row to the right (item 6).
                    Item {
                        Layout.row: 0
                        Layout.column: 2
                        Layout.fillWidth: true
                    }
                }

                // Owner 2026-12-08 (questionnaire item 6): comfortable spacing. Claude
                // recommendation, pending owner questionnaire 2, block E2 (the 4 x 2 grid of the
                // F1 review): four pairs of label and field in each of two rows, or two pairs
                // when the row does not hold four; every field one width.
                AreaBox {
                    id: metricsArea

                    objectName: "analyticsCustomMetricsArea"
                    title: qsTr("Metricas")

                    GridLayout {
                        id: customOptionsGrid

                        columns: root.metricsPairsPerRow * 2
                        columnSpacing: Theme.gap
                        rowSpacing: Theme.gap

                        Label {
                            id: metricLabel

                            text: qsTr("Metrica")
                            color: Theme.text
                        }
                        AppComboBox {
                            id: metricCombo

                            objectName: "analyticsMetric"
                            Layout.preferredWidth: root.metricsFieldWidth
                            model: [qsTr("Cadastradas"), qsTr("Executadas"), qsTr("Atencao parcial"), "SPG", "APG", "APL", qsTr("Pendentes"), qsTr("Emitidas"), qsTr("Prazo das pendentes")]
                            onActivated: root.changeMetric(currentIndex)
                        }
                        Label {
                            id: grainLabel

                            Layout.leftMargin: root.metricsPairMargin(1)
                            text: qsTr("Granularidade")
                            color: Theme.text
                        }
                        AppComboBox {
                            id: grainCombo

                            objectName: "analyticsGrain"
                            Layout.preferredWidth: root.metricsFieldWidth
                            model: [qsTr("Acumulado no periodo"), qsTr("Separado por semana ISO"), qsTr("Separado por mes ISO")]
                            onActivated: root.invalidateCustomAnalysis()
                        }
                        Label {
                            id: breakdownLabel

                            Layout.leftMargin: root.metricsPairMargin(2)
                            text: qsTr("Quebra")
                            color: Theme.text
                        }
                        // Owner 2026-12-08 (questionnaire item 5): three independent boxes.
                        RowLayout {
                            objectName: "analyticsBreakdownBoxes"
                            // A layout fills its cell by default; the fields keep one width.
                            Layout.fillWidth: false
                            Layout.preferredWidth: root.metricsFieldWidth
                            spacing: Theme.gap

                            AppCheckBox {
                                id: divisionBreakdownBox

                                objectName: "analyticsBreakdownDivision"
                                text: qsTr("Divisao")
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
                            id: roleLabel

                            Layout.leftMargin: root.metricsPairMargin(3)
                            text: qsTr("Papel da pessoa")
                            color: Theme.text
                        }
                        AppComboBox {
                            id: roleCombo

                            objectName: "analyticsPersonRole"
                            Layout.preferredWidth: root.metricsFieldWidth
                            model: [qsTr("Solicitante"), qsTr("Planejamento/programacao"), qsTr("Execucao")]
                            currentIndex: 2
                            onActivated: root.changePersonRole(currentIndex)
                        }
                        Label {
                            id: sortLabel

                            Layout.leftMargin: root.metricsPairMargin(4)
                            text: qsTr("Ordenacao")
                            color: Theme.text
                        }
                        AppComboBox {
                            id: sortCombo

                            objectName: "analyticsCategorySort"
                            Layout.preferredWidth: root.metricsFieldWidth
                            model: [qsTr("Ordem padrao"), qsTr("Setor alfabetico")]
                            onActivated: root.invalidateCustomChart()
                        }
                        Label {
                            id: stateLabel

                            Layout.leftMargin: root.metricsPairMargin(5)
                            text: qsTr("Situacao atual")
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
                                placeholderText: root.supportsStateFilter ? qsTr("Todas (ex.: ADM, AAD)") : qsTr("Indisponivel nesta metrica")
                                text: root.stateFilterText
                                Accessible.name: qsTr("Situacao atual das SSAs da analise customizada, codigos separados por virgula")
                                // While a code is unknown the outline says so instead.
                                ToolTip.visible: hovered && root.supportsStateFilter && root.unknownStateCodes.length === 0
                                ToolTip.text: root.stateFilterHelp
                                ToolTip.delay: 500
                                onTextEdited: root.setStateFilterText(text)
                                onEditingFinished: root.commitStateFilter()

                                RequiredOutline {
                                    objectName: "analyticsStateFilterRequired"
                                    missing: root.unknownStateCodes.length > 0
                                    hint: qsTr("Situacao desconhecida: %1. Use um codigo da lista (botao ...).").arg(root.unknownStateCodes.join(", "))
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
                        Label {
                            id: legendLabel

                            Layout.leftMargin: root.metricsPairMargin(6)
                            text: qsTr("Legenda")
                            color: Theme.text
                        }
                        AppComboBox {
                            id: legendCombo

                            objectName: "analyticsLegendMode"
                            Layout.preferredWidth: root.metricsFieldWidth
                            model: [qsTr("No grafico"), qsTr("Separada por setor"), qsTr("Separada por divisao"), qsTr("Separada geral (A-Z)")]
                            Accessible.name: qsTr("Legenda no grafico ou separada, em ordem alfabetica")
                        }
                        Label {
                            id: warningLabel

                            Layout.leftMargin: root.metricsPairMargin(7)
                            text: qsTr("Janela de alerta em dias")
                            color: Theme.text
                        }
                        AppTextField {
                            id: customWarningField

                            objectName: "analyticsCustomWarningField"
                            Layout.preferredWidth: root.metricsFieldWidth
                            placeholderText: qsTr("Sem valor")
                            validator: IntValidator {
                                bottom: 0
                                top: root.analyticsViewModel.maxWarningWindowDays
                            }
                            inputMethodHints: Qt.ImhDigitsOnly
                            Accessible.name: qsTr("Janela de alerta em dias da analise customizada")
                            // Lot F: it changes this analysis only; the saved one is set in the Painel.
                            ToolTip.visible: hovered && !root.warningMissing
                            ToolTip.delay: 500
                            ToolTip.text: qsTr("Vale so para esta analise; a janela salva e definida no Painel")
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

                ColumnLayout {
                    id: customActionControls

                    objectName: "analyticsCustomActionControls"
                    Layout.fillWidth: true
                    spacing: Theme.gap

                    AreaBox {
                        objectName: "analyticsCustomQuickReportsArea"
                        title: qsTr("Relatorios rapidos")

                        // Owner 2026-12-03 (point 14): the five reports together, as before and
                        // by default, or the executed ones by period. The choice is not saved.
                        // The tabs of the search and of the details (owner 2026-12-08).
                        BrowserTabBar {
                            id: quickReportsMode

                            objectName: "analyticsQuickReportsMode"
                            Layout.fillWidth: true
                            Layout.preferredHeight: Theme.controlHeight
                            titles: [qsTr("Juntos"), qsTr("Por periodo")]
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
                                objectName: "analyticsOverdueByArea"
                                width: Math.max(implicitWidth, 160 * root.compactControlScale)
                                text: qsTr("Prazo das pendentes por area")
                                secondary: true
                                enabled: !root.formBusy
                                onClicked: root.applyQuickPreset(root.configureOverdueByArea)
                            }
                            ActionButton {
                                objectName: "analyticsExecutedByPerson"
                                width: Math.max(implicitWidth, 180 * root.compactControlScale)
                                text: qsTr("Executadas por pessoa")
                                secondary: true
                                enabled: !root.formBusy
                                onClicked: root.applyQuickPreset(() => root.configureExecuted(true))
                            }
                            ActionButton {
                                objectName: "analyticsExecutedBySectorWeek"
                                width: Math.max(implicitWidth, 190 * root.compactControlScale)
                                text: qsTr("Executadas/setor semana")
                                secondary: true
                                enabled: !root.formBusy
                                onClicked: root.applyQuickPreset(() => root.configureExecuted(false, root.analyticsViewModel.currentIsoWeekSelection()))
                            }
                            ActionButton {
                                objectName: "analyticsExecutedBySectorMonth"
                                width: Math.max(implicitWidth, 190 * root.compactControlScale)
                                text: qsTr("Executadas/setor mes ISO")
                                secondary: true
                                enabled: !root.formBusy
                                onClicked: root.applyQuickPreset(() => root.configureExecuted(false, root.analyticsViewModel.currentIsoMonthSelection(), 2))
                            }
                            ActionButton {
                                objectName: "analyticsExecutedBySectorPerson"
                                width: Math.max(implicitWidth, 190 * root.compactControlScale)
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
                            text: qsTr("Prazo das pendentes por area")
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

                    // Owner 2026-12-03: the chart options and its two commands are an area like the
                    // others. The options stand three per column and the width of one more
                    // column is kept free for the next ones.
                    AreaBox {
                        id: chartArea

                        objectName: "analyticsCustomChartArea"
                        title: qsTr("Grafico")

                        // The commands go under the options when the row does not hold both (a
                        // larger font, a narrow window) instead of past the border of the area.
                        GridLayout {
                            id: chartRow

                            readonly property bool fits: chartArea.width - Theme.cardGap * 2 >= chartOptions.implicitWidth + chartCommands.implicitWidth + columnSpacing * 3

                            Layout.fillWidth: true
                            columns: fits ? 4 : 1
                            columnSpacing: Theme.cardGap * 2
                            rowSpacing: Theme.gap

                            GridLayout {
                                id: chartOptions

                                objectName: "analyticsCustomChartOptions"
                                // Only the reserve and the free space give way to a short row.
                                Layout.minimumWidth: implicitWidth
                                flow: GridLayout.TopToBottom
                                rows: 4
                                columnSpacing: Theme.cardGap * 2
                                rowSpacing: Theme.spacingSm

                                AppCheckBox {
                                    id: hideZeroCheck

                                    objectName: "analyticsHideZeroCategories"
                                    text: qsTr("Ocultar categorias sem ocorrencias")
                                    checked: root.hideZeroCategories
                                    onToggled: root.hideZeroCategories = hideZeroCheck.checked
                                }
                                AppCheckBox {
                                    id: hideZeroSeriesCheck

                                    objectName: "analyticsHideZeroSeries"
                                    text: qsTr("Ocultar series sem ocorrencias")
                                    checked: root.hideZeroSeries
                                    onToggled: root.hideZeroSeries = hideZeroSeriesCheck.checked
                                }
                                AppCheckBox {
                                    id: includeEmptyPeopleCheck

                                    objectName: "analyticsIncludeEmptyPeople"
                                    text: qsTr("Incluir pessoas sem ocorrencias")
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
                            // Without fillWidth a layout keeps an item at its preferred width: the
                            // reserve did not give way and pushed the commands past the border
                            // with the wider Linux font (CI 2026-12-04).
                            Item {
                                objectName: "analyticsCustomChartOptionsReserve"
                                Layout.fillWidth: true
                                Layout.preferredWidth: chartOptions.implicitWidth
                                Layout.maximumWidth: chartOptions.implicitWidth
                                Layout.minimumWidth: 0
                                visible: chartRow.fits
                            }
                            Item {
                                Layout.fillWidth: true
                                visible: chartRow.fits
                            }
                            ColumnLayout {
                                id: chartCommands

                                // Under the options it fills the row: its commands keep the right corner.
                                Layout.fillWidth: !chartRow.fits
                                Layout.minimumWidth: implicitWidth
                                Layout.alignment: Qt.AlignRight | Qt.AlignBottom
                                spacing: Theme.gap

                                Label {
                                    Layout.alignment: Qt.AlignRight
                                    visible: root.hideZeroCategories && customChart.hiddenZeroCategoryCount > 0
                                    text: qsTr("%1 categoria(s) zero ocultada(s)").arg(customChart.hiddenZeroCategoryCount)
                                    color: Theme.mutedText
                                }
                                RowLayout {
                                    Layout.alignment: Qt.AlignRight
                                    spacing: root.compactControlSpacing

                                    ActionButton {
                                        objectName: "analyticsGenerateChart"
                                        text: qsTr("Gerar grafico")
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
                    title: qsTr("Divisoes")
                    failed: root.listsFailed
                    retryObjectName: "analyticsRetryDivisions"
                    onRetryRequested: root.refreshDimensions()

                    AppTextField {
                        objectName: "analyticsDivisionSearch"
                        Layout.fillWidth: true
                        placeholderText: qsTr("Pesquisar codigo, nome ou departamento")
                        text: root.divisionSearchText
                        onTextEdited: root.divisionSearchText = text
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.gap

                        ActionButton {
                            objectName: "analyticsSelectAllDivisions"
                            Layout.preferredWidth: 130
                            text: qsTr("Selecionar todas")
                            enabled: root.listsReady
                            onClicked: root.selectAllDivisions()
                        }
                        ActionButton {
                            objectName: "analyticsClearDivisions"
                            Layout.preferredWidth: 80
                            text: qsTr("Limpar")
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
                        placeholderText: qsTr("Pesquisar codigo, nome ou departamento")
                        text: root.sectorSearchText
                        onTextEdited: root.sectorSearchText = text
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.gap

                        ActionButton {
                            objectName: "analyticsSelectAllSectors"
                            Layout.preferredWidth: 130
                            text: qsTr("Selecionar todas")
                            enabled: root.listsReady
                            onClicked: root.selectAllSectors()
                        }
                        ActionButton {
                            objectName: "analyticsClearSectors"
                            Layout.preferredWidth: 80
                            text: qsTr("Limpar")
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

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.gap

                        ActionButton {
                            objectName: "analyticsSelectAllPeople"
                            Layout.preferredWidth: 130
                            text: qsTr("Selecionar todas")
                            enabled: root.listsReady
                            onClicked: root.selectAllPeople()
                        }
                        ActionButton {
                            objectName: "analyticsClearPeople"
                            Layout.preferredWidth: 80
                            text: qsTr("Limpar")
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
                        model: root.listedValues("people", root.selectedPeople, "")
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
                    Accessible.name: qsTr("Carregando grafico")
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
        title: qsTr("Exportar grafico como PNG")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "png"
        nameFilters: [qsTr("PNG (*.png)")]
        onAccepted: customChart.savePng(selectedFile)
    }

    FileDialog {
        id: chartSvgExportDialog

        objectName: "analyticsChartSvgExportDialog"
        title: qsTr("Exportar grafico como SVG (imagem embutida)")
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
