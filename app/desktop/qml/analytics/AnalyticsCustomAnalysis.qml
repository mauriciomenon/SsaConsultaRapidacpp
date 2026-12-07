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

    readonly property int metricIndex: metricCombo.currentIndex
    readonly property int grainIndex: grainCombo.currentIndex
    readonly property int breakdownIndex: breakdownCombo.currentIndex
    readonly property int personRoleIndex: roleCombo.currentIndex
    readonly property int categorySortIndex: sortCombo.currentIndex
    readonly property string chartTitle: root.analyticsViewModel.customChartTitle(root.requestSelection())
    // Export file named after the chart: "ssas-executadas-de-202645-a-202648".
    // At most 80 characters: many states in the title made a name long enough for MAX_PATH (N6).
    readonly property string exportBaseName: chartTitle.toLowerCase().replace(/[^a-z0-9]+/g, "-").slice(0, 80).replace(/^-+|-+$/g, "") || "analise"
    // Legend in the chart (0) or apart from it, A-Z by sector (1), division (2) or name (3).
    readonly property int legendModeIndex: legendCombo.currentIndex
    // "Prazo das pendentes" names deadline classes, not people or sectors: they keep their order.
    readonly property var separateLegendEntries: legendModeIndex <= 0 ? [] : metricIndex === 8 ? customChart.legendEntries : analyticsViewModel.sortedLegendEntries(legendEntriesWithSector(), legendModeIndex - 1, breakdownIndex)
    readonly property bool requiresExplicitPeople: breakdownIndex === 2 || breakdownIndex === 3
    readonly property bool usesSectorSelection: breakdownIndex === 1 || breakdownIndex === 3
    readonly property bool usesPeopleSelection: requiresExplicitPeople
    readonly property bool requiresWarning: metricIndex === 8
    // Only Cadastradas, Executadas and Emitidas read the SSA rows, where the state is.
    readonly property bool supportsStateFilter: metricIndex === 0 || metricIndex === 1 || metricIndex === 7
    // Codes of the situation catalog; a typed code outside it blocks the analysis.
    readonly property var stateCodes: analyticsViewModel.stateOptions.map(option => option.code)
    readonly property var typedStateCodes: stateFilterText.toUpperCase().split(/[\s,;]+/).filter(code => code.length > 0)
    readonly property var unknownStateCodes: supportsStateFilter ? typedStateCodes.filter(code => stateCodes.indexOf(code) < 0) : []
    readonly property string stateFilterHelp: qsTr("Conta so as SSAs que estao hoje nestas situacoes (situacao atual, nao a do periodo). Vale para Cadastradas, Executadas e Emitidas. Codigos separados por virgula; vazio conta todas. O botao ... lista as %1 situacoes.").arg(stateCodes.length)
    readonly property bool hasWarning: warningValue() !== undefined
    readonly property bool canAnalyze: !analyticsViewModel.loading && (!requiresExplicitPeople || selectedPeople.length > 0) && (!requiresWarning || hasWarning) && unknownStateCodes.length === 0
    readonly property real compactControlScale: root.width < 900 ? 0.92 : 1.0
    readonly property int compactControlSpacing: root.width < 900 ? Math.max(4, Theme.gap - 2) : Theme.gap
    readonly property var monthNames: [qsTr("Janeiro"), qsTr("Fevereiro"), qsTr("Marco"), qsTr("Abril"), qsTr("Maio"), qsTr("Junho"), qsTr("Julho"), qsTr("Agosto"), qsTr("Setembro"), qsTr("Outubro"), qsTr("Novembro"), qsTr("Dezembro")]
    readonly property var monthModel: root.periodScope === 1 ? [qsTr("Todos")] : root.monthNames
    readonly property int monthComboIndex: root.periodScope === 1 ? 0 : root.periodMonth - 1
    property var lastCompleteIsoPeriod: analyticsViewModel.currentIsoMonthSelection()
    readonly property var lastCompletePeriod: root.lastCompleteIsoPeriod
    readonly property bool canNavigateNextMonth: root.periodScope !== 1 && periodYear * 12 + periodMonth < lastCompletePeriod.year * 12 + lastCompletePeriod.month

    // Owner 2026-12-03: the period is one grid. Every line has its label, first field, second
    // label and last field in the same columns, then its shortcuts in buttons of one width; a
    // narrow form puts the shortcuts under their line.
    // The widths come from the texts, so a larger font (Preferences) widens them instead of
    // cutting them. The fields hold a year, and between the first and the last one the month line
    // (two arrows, the month and its year); the shortcuts take the width of the widest of them.
    readonly property real periodLastLabelWidth: Math.max(lastYearLabel.implicitWidth, lastWeekLabel.implicitWidth)
    readonly property int periodFieldWidth: Math.ceil(Math.max(firstYearField.implicitWidth, previousMonthButton.Layout.preferredWidth + monthCombo.Layout.preferredWidth + nextMonthButton.Layout.preferredWidth + root.compactControlSpacing - root.periodLastLabelWidth))
    readonly property int periodShortcutWidth: Math.ceil(Math.max(yearToDateButton.implicitWidth, lastTwelveMonthsButton.implicitWidth, lastMonthButton.implicitWidth, currentMonthToDateButton.implicitWidth, calendarToggleButton.implicitWidth))
    // A line with its shortcuts beside it: label, field, label, field, margin and two shortcuts.
    readonly property real periodBesideWidth: Math.max(firstYearLabel.implicitWidth, monthLabel.implicitWidth, firstWeekLabel.implicitWidth) + root.periodLastLabelWidth + root.periodFieldWidth * 2 + root.compactControlSpacing * 4 + Theme.cardGap + root.periodShortcutWidth * 2 + Theme.gap
    readonly property bool periodShortcutsBeside: periodArea.width - Theme.cardGap * 2 >= root.periodBesideWidth
    readonly property int periodLineStep: periodShortcutsBeside ? 1 : 2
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
    // are the same breakdown (3) and differ only in the period, so one column holds both.
    readonly property var quickKinds: [
        {
            "key": "Sector",
            "title": qsTr("Por setor"),
            "breakdown": 1
        },
        {
            "key": "SectorPerson",
            "title": qsTr("Setor/pessoa"),
            "breakdown": 3
        }
    ]

    // The shortcuts of one line of the period.
    component PeriodShortcuts: Row {
        required property int line
        required property bool beside

        Layout.row: beside ? line : line * 2 + 1
        Layout.column: beside ? 4 : 0
        Layout.columnSpan: beside ? 1 : 4
        Layout.leftMargin: beside ? Theme.cardGap : 0
        spacing: Theme.gap
    }

    // One titled area of the form (owner 2026-12-01), like the division, sector and person boxes.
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

                color: Theme.text
                font.bold: true
            }
        }
    }

    component SelectionOption: Rectangle {
        id: selectionOption

        required property string value
        required property string optionObjectName
        property string displayText: value
        property bool checked: false
        signal toggled(bool selected)

        readonly property color optionBackground: checked ? Theme.accentSoft : Theme.panelRaised
        readonly property color optionForeground: Theme.readableText(optionBackground, checked ? Theme.accentStrong : Theme.text)
        readonly property real textContrast: Theme.contrastRatio(optionForeground, optionBackground)
        readonly property bool focusHighlighted: activeFocus

        objectName: optionObjectName
        width: ListView.view ? ListView.view.width : implicitWidth
        implicitHeight: Math.max(32, optionLabel.implicitHeight + 10)
        color: optionBackground
        border.color: focusHighlighted ? Theme.accentStrong : checked ? Theme.accent : Theme.border
        border.width: focusHighlighted ? 2 : 1
        radius: Theme.radius
        activeFocusOnTab: true
        Accessible.role: Accessible.CheckBox
        Accessible.name: displayText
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
            text: selectionOption.displayText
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
            "breakdown": root.breakdownIndex,
            "personRole": root.personRoleIndex,
            "divisions": root.selectedDivisions,
            // Division-only charts must not AND sector/person UI checks into the series.
            "sectors": root.usesSectorSelection ? root.selectedSectors : [],
            "people": root.usesPeopleSelection ? root.selectedPeople : [],
            "categorySort": root.categorySortIndex,
            "includeEmptySelections": root.includeEmptyPeople
        };
        const warning = root.warningValue();
        if (warning !== undefined)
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

    function endQuickPreset() {
        root.quickPresetWaitingForDimensions = false;
        root.quickPresetDefaultScopePending = false;
    }

    function requestDimensions() {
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

    function selectDivision(value) {
        root.selectedDivisions = root.toggleValue(root.selectedDivisions, value, true);
        root.selectedSectors = [];
        root.selectedPeople = [];
        return root.invalidateCustomAnalysis();
    }

    function selectSector(value) {
        root.selectedSectors = root.toggleValue(root.selectedSectors, value, true);
        root.selectedPeople = [];
        return root.invalidateCustomAnalysis();
    }

    function selectPerson(value) {
        root.selectedPeople = root.toggleValue(root.selectedPeople, value, true);
        root.invalidateCustomChart();
        return true;
    }

    function setBreakdownIndex(index) {
        breakdownCombo.currentIndex = index;
        root.invalidateCustomAnalysis();
    }

    function setGrainIndex(index) {
        grainCombo.currentIndex = index;
        root.invalidateCustomAnalysis();
    }

    function changeMetric(index) {
        metricCombo.currentIndex = index;
        root.selectedDivisions = [];
        root.selectedSectors = [];
        root.selectedPeople = [];
        return root.invalidateCustomAnalysis();
    }

    function changePersonRole(index) {
        roleCombo.currentIndex = index;
        root.selectedPeople = [];
        return root.invalidateCustomAnalysis();
    }

    function setMetricIndex(index) {
        return root.changeMetric(index);
    }

    function setPersonRoleIndex(index) {
        return root.changePersonRole(index);
    }

    // Returns whether it asked for the dimensions.
    function applyPeriod(period, scope) {
        root.periodScope = scope === undefined ? 0 : scope;
        root.periodYear = period.year;
        root.periodMonth = period.month;
        root.firstYear = period.firstYear;
        root.firstWeek = period.firstWeek;
        root.lastYear = period.lastYear;
        root.lastWeek = period.lastWeek;
        return root.onPeriodEdited();
    }

    function onPeriodEdited() {
        return root.invalidateCustomAnalysisIfActive();
    }

    // Owner 2026-12-01, no contradictory choices: a year or week typed by hand is no longer the
    // month the combo showed, so the combo shows none and its year follows the final year.
    function onRangeTyped() {
        root.periodScope = 0;
        root.periodMonth = 0;
        root.periodYear = root.lastYear;
        root.onPeriodEdited();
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
    function applyIsoReferenceMonth(year, month) {
        const current = root.currentMonthToDate();
        if (year * 12 + month >= current.year * 12 + current.month) {
            root.applyPeriod(current, 2);
            return;
        }
        root.applyPeriod(root.analyticsViewModel.isoMonthSelection(year, month), 2);
    }

    // "Ano ate agora" leaves month 0: a year change then starts at January instead of failing.
    function applySelectedMonth(year, month) {
        root.applyIsoReferenceMonth(year, month >= 1 ? month : 1);
    }

    function applyCurrentMonthToDate() {
        root.applyPeriod(root.currentMonthToDate(), 2);
    }

    function previousMonth() {
        const base = root.periodMonth >= 1 ? {
            year: root.periodYear,
            month: root.periodMonth
        } : root.currentMonthToDate();
        const previous = new Date(base.year, base.month - 2, 1);
        root.applySelectedMonth(previous.getFullYear(), previous.getMonth() + 1);
    }

    function nextMonth() {
        if (!root.canNavigateNextMonth)
            return;
        const next = new Date(root.periodYear, root.periodMonth, 1);
        root.applySelectedMonth(next.getFullYear(), next.getMonth() + 1);
    }

    function applyLastMonth() {
        root.applyPeriod(root.analyticsViewModel.currentIsoMonthSelection(), 2);
    }

    function applyLastTwelveMonths() {
        root.applyPeriod(root.analyticsViewModel.lastTwelveIsoMonthsSelection(), 3);
    }

    function toggleIsoCalendar() {
        root.isoCalendarVisible = !root.isoCalendarVisible;
    }

    // Owner 2026-12-03: it keeps the divisions, sectors and people chosen. The lists of the year
    // still fill the sectors and people the breakdown needs when none of them is chosen.
    function applyYearToDate() {
        root.applyPeriod(root.analyticsViewModel.yearToDateSelection(), 1);
        root.quickPresetWaitingForDimensions = root.usesSectorSelection || root.usesPeopleSelection;
    }

    function notifyFirstWeekEdited(week) {
        root.firstWeek = week;
        root.onPeriodEdited();
    }

    function selectAllDivisions() {
        root.selectedDivisions = root.dimensionList("divisions").slice();
        root.selectedSectors = [];
        root.selectedPeople = [];
        root.invalidateCustomAnalysis();
    }

    function clearDivisions() {
        root.selectedDivisions = [];
        root.selectedSectors = [];
        root.selectedPeople = [];
        root.invalidateCustomAnalysis();
    }

    function selectAllSectors() {
        root.selectedSectors = root.dimensionList("sectors").slice();
        root.selectedPeople = [];
        root.invalidateCustomAnalysis();
    }

    function clearSectors() {
        root.selectedSectors = [];
        root.selectedPeople = [];
        root.invalidateCustomAnalysis();
    }

    function selectAllPeople() {
        root.selectedPeople = root.dimensionList("people").slice();
        root.invalidateCustomChart();
    }

    function clearPeople() {
        root.selectedPeople = [];
        root.invalidateCustomChart();
    }

    // Sectors are listed for the selected divisions and people for both; when a selected
    // ancestor is gone the dependent lists are stale, so they are asked again before pruning.
    // Returns false when it started that refresh. A waiting quick report keeps waiting: the scope
    // it kept from the user can be gone from the lists of its metric.
    function pruneOrphanSelections() {
        const divisions = root.dimensionList("divisions");
        const keptDivisions = root.selectedDivisions.filter(value => divisions.indexOf(value) >= 0);
        if (keptDivisions.length !== root.selectedDivisions.length) {
            root.selectedDivisions = keptDivisions;
            root.requestDimensions();
            return false;
        }
        const sectors = root.dimensionList("sectors");
        const keptSectors = root.selectedSectors.filter(value => sectors.indexOf(value) >= 0);
        if (keptSectors.length !== root.selectedSectors.length) {
            root.selectedSectors = keptSectors;
            root.requestDimensions();
            return false;
        }
        const people = root.dimensionList("people");
        root.selectedPeople = root.selectedPeople.filter(value => people.indexOf(value) >= 0);
        return true;
    }

    // The quick reports keep the divisions and sectors the user chose (owner 2026-12-01); the
    // people follow them, so applyQuickPreset clears the people for all of them. Each configure
    // function returns whether it asked for the dimensions.
    function configureOverdueByArea() {
        metricCombo.currentIndex = 8;
        grainCombo.currentIndex = 0;
        breakdownCombo.currentIndex = 1;
        return root.invalidateCustomAnalysis();
    }

    // The executed reports: by sector (breakdown 1) or by sector and person (3), as executor. A
    // period replaces the one shown; without one the period shown stays.
    function configureExecuted(breakdown, period, scope) {
        metricCombo.currentIndex = 1;
        grainCombo.currentIndex = 0;
        breakdownCombo.currentIndex = breakdown;
        roleCombo.currentIndex = 2;
        return period === undefined ? root.invalidateCustomAnalysis() : root.applyPeriod(period, scope);
    }

    function isoWeekLabel(year, week) {
        return String(year) + String(week).padStart(2, "0");
    }

    // A preset only fills the selection; the user starts the analysis, which can be slow.
    function applyQuickPreset(configureFn) {
        const nothingChosen = root.selectedDivisions.length === 0 && root.selectedSectors.length === 0;
        root.selectedPeople = [];
        // Only the dimensions the preset asked for complete the selection, in
        // onDimensionValuesChanged; a form that asked nothing does not take a later result.
        root.quickPresetWaitingForDimensions = configureFn();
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

    function filteredDimensionList(key, query) {
        const values = root.dimensionList(key);
        const normalized = query.trim().toLocaleLowerCase();
        if (normalized.length === 0)
            return values;
        return values.filter(value => root.organizationalUnitLabel(value).toLocaleLowerCase().includes(normalized));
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
            if (!root.pruneOrphanSelections()) {
                // A waiting quick report whose kept division or sector is gone, with nothing left
                // chosen, starts on the default scope as a click with nothing chosen does.
                if (root.quickPresetWaitingForDimensions && root.selectedDivisions.length === 0 && root.selectedSectors.length === 0)
                    root.quickPresetDefaultScopePending = true;
                return;
            }
            if (!root.quickPresetWaitingForDimensions)
                return;
            // The default scope is tried once; its own lists then complete the selection below.
            const tryDefaultScope = root.quickPresetDefaultScopePending;
            root.quickPresetDefaultScopePending = false;
            if (tryDefaultScope && root.chooseDefaultQuickScope())
                return;
            root.quickPresetWaitingForDimensions = false;
            if (root.usesSectorSelection && root.selectedSectors.length === 0)
                root.selectedSectors = root.dimensionList("sectors").slice();
            // A quick report cleared the people before asking; "Ano ate agora" kept the chosen ones.
            if (root.usesPeopleSelection && root.selectedPeople.length === 0)
                root.selectedPeople = root.dimensionList("people").slice();
        }

        function onCanceled() {
            root.endQuickPreset();
        }
    }

    Component.onCompleted: {
        const value = root.analyticsViewModel.warningWindowDays;
        customWarningField.text = value === undefined || value === null ? "" : String(value);
        if (!root.metricInitialized) {
            root.metricInitialized = true;
            metricCombo.currentIndex = 1;
        }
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

                AreaBox {
                    id: periodArea

                    objectName: "analyticsCustomPeriodArea"
                    title: qsTr("Periodo")

                    GridLayout {
                        objectName: "analyticsCustomPeriodGrid"
                        columns: 5
                        columnSpacing: root.compactControlSpacing
                        rowSpacing: root.compactControlSpacing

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
                        PeriodShortcuts {
                            line: 0
                            beside: root.periodShortcutsBeside

                            ActionButton {
                                id: yearToDateButton

                                objectName: "analyticsCustomYearToDate"
                                width: root.periodShortcutWidth
                                text: qsTr("Ano ate agora")
                                onClicked: root.applyYearToDate()
                            }
                            ActionButton {
                                id: lastTwelveMonthsButton

                                objectName: "analyticsCustomLastTwelveMonths"
                                width: root.periodShortcutWidth
                                text: qsTr("Ultimos 12 meses")
                                onClicked: root.applyLastTwelveMonths()
                            }
                        }

                        Label {
                            id: monthLabel

                            Layout.row: root.periodLineStep
                            Layout.column: 0
                            text: qsTr("Periodo mensal")
                            color: Theme.text
                        }
                        // The month fills the width of the two fields and the label between them.
                        RowLayout {
                            Layout.row: root.periodLineStep
                            Layout.column: 1
                            Layout.columnSpan: 3
                            Layout.fillWidth: true
                            spacing: root.compactControlSpacing

                            ActionButton {
                                id: previousMonthButton

                                objectName: "analyticsCustomPreviousMonth"
                                Layout.preferredWidth: Theme.controlHeight * root.compactControlScale
                                text: "<"
                                onClicked: root.previousMonth()
                            }
                            AppComboBox {
                                id: monthCombo

                                objectName: "analyticsCustomMonthCombo"
                                Layout.fillWidth: true
                                Layout.preferredWidth: 100 * root.compactControlScale
                                model: root.monthModel
                                currentIndex: root.monthComboIndex
                                // No month: the range was typed by hand in the years or weeks.
                                displayText: currentIndex < 0 ? "-" : currentText
                                enabled: root.periodScope !== 1
                                onActivated: {
                                    root.applySelectedMonth(root.periodYear, currentIndex + 1);
                                    // A pick replaces the binding; show the month actually applied.
                                    currentIndex = Qt.binding(() => root.monthComboIndex);
                                }
                            }
                            AppSpinBox {
                                objectName: "analyticsCustomPeriodYear"
                                Layout.preferredWidth: root.periodFieldWidth
                                from: 2000
                                to: 2200
                                // P120: a year has no thousands separator ("2026", not "2.026").
                                locale: Qt.locale("C")
                                modelValue: root.periodYear
                                editable: true
                                onValueModified: root.applySelectedMonth(value, root.periodMonth)
                            }
                            ActionButton {
                                id: nextMonthButton

                                objectName: "analyticsCustomNextMonth"
                                Layout.preferredWidth: Theme.controlHeight * root.compactControlScale
                                text: ">"
                                enabled: root.canNavigateNextMonth
                                onClicked: root.nextMonth()
                            }
                        }
                        PeriodShortcuts {
                            line: 1
                            beside: root.periodShortcutsBeside

                            ActionButton {
                                id: lastMonthButton

                                objectName: "analyticsCustomLastMonth"
                                width: root.periodShortcutWidth
                                text: qsTr("Ultimo mes")
                                onClicked: root.applyLastMonth()
                            }
                            ActionButton {
                                id: currentMonthToDateButton

                                objectName: "analyticsCustomCurrentMonthToDate"
                                width: root.periodShortcutWidth
                                text: qsTr("Mes atual ate agora")
                                onClicked: root.applyCurrentMonthToDate()
                            }
                        }

                        Label {
                            id: firstWeekLabel

                            Layout.row: root.periodLineStep * 2
                            Layout.column: 0
                            text: qsTr("Semana inicial")
                            color: Theme.text
                        }
                        AppSpinBox {
                            objectName: "analyticsCustomFirstWeek"
                            Layout.row: root.periodLineStep * 2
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

                            Layout.row: root.periodLineStep * 2
                            Layout.column: 2
                            text: qsTr("Semana final")
                            color: Theme.text
                        }
                        AppSpinBox {
                            objectName: "analyticsCustomLastWeek"
                            Layout.row: root.periodLineStep * 2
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
                        // The calendar lists the weeks of each month: it stands with the weeks.
                        PeriodShortcuts {
                            line: 2
                            beside: root.periodShortcutsBeside

                            ActionButton {
                                id: calendarToggleButton

                                objectName: "analyticsCustomCalendarToggle"
                                width: root.periodShortcutWidth
                                text: root.isoCalendarVisible ? qsTr("Ocultar calendario") : qsTr("Mostrar calendario")
                                onClicked: root.toggleIsoCalendar()
                            }
                        }
                    }

                    Label {
                        objectName: "analyticsCustomIsoRangeSummary"
                        Layout.fillWidth: true
                        visible: root.periodScope === 2 || root.periodScope === 3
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

                AreaBox {
                    objectName: "analyticsCustomMetricsArea"
                    title: qsTr("Metricas")

                    GridLayout {
                        id: customOptionsGrid

                        Layout.fillWidth: true
                        columns: width >= 1040 ? 8 : 4
                        columnSpacing: Theme.gap
                        rowSpacing: Theme.gap

                        Label {
                            text: qsTr("Metrica")
                            color: Theme.text
                        }
                        AppComboBox {
                            id: metricCombo

                            Layout.fillWidth: true
                            model: [qsTr("Cadastradas"), qsTr("Executadas"), qsTr("Atencao parcial"), "SPG", "APG", "APL", qsTr("Pendentes"), qsTr("Emitidas"), qsTr("Prazo das pendentes")]
                            onActivated: root.changeMetric(currentIndex)
                        }
                        Label {
                            text: qsTr("Granularidade")
                            color: Theme.text
                        }
                        AppComboBox {
                            id: grainCombo

                            Layout.fillWidth: true
                            model: [qsTr("Acumulado no periodo"), qsTr("Separado por semana ISO"), qsTr("Separado por mes ISO")]
                            onActivated: root.invalidateCustomAnalysis()
                        }
                        Label {
                            text: qsTr("Quebra")
                            color: Theme.text
                        }
                        AppComboBox {
                            id: breakdownCombo

                            Layout.fillWidth: true
                            model: [qsTr("Divisao"), qsTr("Divisao e setor"), qsTr("Divisao e pessoa"), qsTr("Divisao, setor e pessoa")]
                            onActivated: root.invalidateCustomAnalysis()
                        }
                        Label {
                            text: qsTr("Papel da pessoa")
                            color: Theme.text
                        }
                        AppComboBox {
                            id: roleCombo

                            Layout.fillWidth: true
                            model: [qsTr("Solicitante"), qsTr("Planejamento/programacao"), qsTr("Execucao")]
                            currentIndex: 2
                            onActivated: root.changePersonRole(currentIndex)
                        }
                        Label {
                            text: qsTr("Ordenacao")
                            color: Theme.text
                        }
                        AppComboBox {
                            id: sortCombo

                            objectName: "analyticsCategorySort"
                            Layout.fillWidth: true
                            model: [qsTr("Ordem padrao"), qsTr("Setor alfabetico")]
                            onActivated: root.invalidateCustomChart()
                        }
                        Label {
                            text: qsTr("Situacao atual")
                            color: Theme.text
                        }
                        RowLayout {
                            // The wide grid leaves the rest of this row empty: the hint needs it.
                            Layout.columnSpan: customOptionsGrid.columns === 8 ? 3 : 1
                            Layout.fillWidth: true
                            spacing: 4

                            AppTextField {
                                objectName: "analyticsStateFilter"
                                Layout.fillWidth: true
                                enabled: root.supportsStateFilter
                                placeholderText: root.supportsStateFilter ? qsTr("Todas (ex.: ADM, AAD)") : qsTr("Indisponivel nesta metrica")
                                text: root.stateFilterText
                                Accessible.name: qsTr("Situacao atual das SSAs da analise customizada, codigos separados por virgula")
                                ToolTip.visible: hovered && root.supportsStateFilter
                                ToolTip.text: root.stateFilterHelp
                                ToolTip.delay: 500
                                onTextEdited: root.setStateFilterText(text)
                            }
                            ActionButton {
                                id: stateChooserButton

                                objectName: "analyticsStateChooserButton"
                                implicitWidth: Theme.filterCommandWidth
                                text: "..."
                                padding: 0
                                enabled: root.supportsStateFilter
                                Accessible.name: qsTr("Escolher situacoes da lista")
                                ToolTip.visible: hovered
                                ToolTip.text: qsTr("Escolher situacoes da lista de codigos")
                                ToolTip.delay: 0
                                onClicked: stateChooser.open()
                            }
                        }
                        Label {
                            text: qsTr("Legenda")
                            color: Theme.text
                        }
                        AppComboBox {
                            id: legendCombo

                            objectName: "analyticsLegendMode"
                            Layout.fillWidth: true
                            model: [qsTr("No grafico"), qsTr("Separada por setor"), qsTr("Separada por divisao"), qsTr("Separada geral (A-Z)")]
                            Accessible.name: qsTr("Legenda no grafico ou separada, em ordem alfabetica")
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: root.compactControlSpacing

                        Label {
                            text: qsTr("Janela de alerta em dias")
                            color: Theme.text
                        }
                        AppTextField {
                            id: customWarningField

                            objectName: "analyticsCustomWarningField"

                            Layout.preferredWidth: 100 * root.compactControlScale
                            placeholderText: qsTr("Sem valor")
                            validator: IntValidator {
                                bottom: 0
                                top: root.analyticsViewModel.maxWarningWindowDays
                            }
                            inputMethodHints: Qt.ImhDigitsOnly
                            Accessible.name: qsTr("Janela de alerta em dias da analise customizada")
                            // Lot F: it changes this analysis only; the saved one is set in the Painel.
                            ToolTip.visible: hovered
                            ToolTip.delay: 500
                            ToolTip.text: qsTr("Vale so para esta analise; a janela salva e definida no Painel")
                            // Only "Prazo das pendentes" reads it; a new value drops the chart
                            // drawn with the old one (audit 2026-12-01 night, A5).
                            enabled: root.requiresWarning
                            onTextEdited: root.invalidateCustomChart()
                        }
                        ActionButton {
                            objectName: "analyticsRefreshOptions"
                            Layout.preferredWidth: Math.max(implicitWidth, 160 * root.compactControlScale)
                            text: qsTr("Atualizar opcoes")
                            enabled: !root.analyticsViewModel.loading
                            onClicked: root.refreshDimensions()
                        }
                        Item {
                            Layout.fillWidth: true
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
                        TabBar {
                            id: quickReportsMode

                            objectName: "analyticsQuickReportsMode"
                            Layout.preferredHeight: Theme.controlHeight

                            TabButton {
                                width: implicitWidth
                                text: qsTr("Juntos")
                                font.family: Theme.fontFamily
                            }
                            TabButton {
                                width: implicitWidth
                                text: qsTr("Por periodo")
                                font.family: Theme.fontFamily
                            }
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
                                enabled: !root.analyticsViewModel.loading
                                onClicked: root.applyQuickPreset(root.configureOverdueByArea)
                            }
                            ActionButton {
                                objectName: "analyticsExecutedByPerson"
                                width: Math.max(implicitWidth, 180 * root.compactControlScale)
                                text: qsTr("Executadas por pessoa")
                                secondary: true
                                enabled: !root.analyticsViewModel.loading
                                onClicked: root.applyQuickPreset(() => root.configureExecuted(3))
                            }
                            ActionButton {
                                objectName: "analyticsExecutedBySectorWeek"
                                width: Math.max(implicitWidth, 190 * root.compactControlScale)
                                text: qsTr("Executadas/setor semana")
                                secondary: true
                                enabled: !root.analyticsViewModel.loading
                                onClicked: root.applyQuickPreset(() => root.configureExecuted(1, root.analyticsViewModel.currentIsoWeekSelection()))
                            }
                            ActionButton {
                                objectName: "analyticsExecutedBySectorMonth"
                                width: Math.max(implicitWidth, 190 * root.compactControlScale)
                                text: qsTr("Executadas/setor mes ISO")
                                secondary: true
                                enabled: !root.analyticsViewModel.loading
                                onClicked: root.applyQuickPreset(() => root.configureExecuted(1, root.analyticsViewModel.currentIsoMonthSelection(), 2))
                            }
                            ActionButton {
                                objectName: "analyticsExecutedBySectorPerson"
                                width: Math.max(implicitWidth, 190 * root.compactControlScale)
                                text: qsTr("Executadas setor/pessoa")
                                secondary: true
                                enabled: !root.analyticsViewModel.loading
                                onClicked: root.applyQuickPreset(() => root.configureExecuted(3, root.analyticsViewModel.currentIsoWeekSelection()))
                            }
                        }

                        // "Prazo das pendentes" has no period: it stands once, above the rows.
                        ActionButton {
                            objectName: "analyticsQuickOverdueByArea"
                            visible: quickReportsMode.currentIndex === 1
                            text: qsTr("Prazo das pendentes por area")
                            secondary: true
                            enabled: !root.analyticsViewModel.loading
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
                                    enabled: !root.analyticsViewModel.loading
                                    onClicked: root.applyQuickPreset(() => root.configureExecuted(kind.breakdown, period.selection(), period.scope))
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
                                    enabled: root.usesPeopleSelection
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
                                        enabled: root.analyticsViewModel.loading
                                        danger: true
                                        onClicked: root.analyticsViewModel.cancel()
                                    }
                                }
                            }
                        }
                    }
                }

                Label {
                    Layout.fillWidth: true
                    visible: root.requiresExplicitPeople && root.selectedPeople.length === 0
                    text: qsTr("Selecione explicitamente pelo menos uma pessoa para esta quebra.")
                    color: Theme.dangerStrong
                    wrapMode: Text.Wrap
                }
                Label {
                    Layout.fillWidth: true
                    visible: root.requiresWarning && !root.hasWarning
                    text: qsTr("Informe a janela de alerta para analisar prazos.")
                    color: Theme.dangerStrong
                    wrapMode: Text.Wrap
                }
                Label {
                    objectName: "analyticsUnknownStateWarning"
                    Layout.fillWidth: true
                    visible: root.unknownStateCodes.length > 0
                    text: qsTr("Situacao desconhecida: %1. Use um codigo da lista (botao ...).").arg(root.unknownStateCodes.join(", "))
                    color: Theme.dangerStrong
                    wrapMode: Text.Wrap
                }
            }

            GridLayout {
                Layout.fillWidth: true
                Layout.leftMargin: Theme.gap
                Layout.rightMargin: Theme.gap
                columns: width >= 900 ? 3 : 1
                columnSpacing: Theme.cardGap
                rowSpacing: Theme.cardGap

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 216
                    color: Theme.panel
                    border.color: Theme.border
                    radius: Theme.radius

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: Theme.gap

                        Label {
                            text: qsTr("Divisoes")
                            color: Theme.text
                            font.bold: true
                        }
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
                        ListView {
                            objectName: "analyticsDivisionList"
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            model: root.filteredDimensionList("divisions", root.divisionSearchText)
                            ScrollBar.vertical: ScrollBar {}

                            delegate: SelectionOption {
                                required property var modelData
                                value: String(modelData)
                                displayText: root.organizationalUnitLabel(value)
                                optionObjectName: "analyticsDivisionOption-" + value
                                checked: root.isSelected(root.selectedDivisions, String(modelData))
                                onToggled: selected => {
                                    root.selectedDivisions = root.toggleValue(root.selectedDivisions, String(modelData), selected);
                                    root.selectedSectors = [];
                                    root.selectedPeople = [];
                                    root.invalidateCustomAnalysis();
                                }
                            }
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 216
                    color: Theme.panel
                    border.color: Theme.border
                    radius: Theme.radius
                    opacity: root.usesSectorSelection ? 1.0 : 0.55
                    enabled: root.usesSectorSelection

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: Theme.gap

                        Label {
                            text: qsTr("Setores")
                            color: Theme.text
                            font.bold: true
                        }
                        AppTextField {
                            objectName: "analyticsSectorSearch"
                            Layout.fillWidth: true
                            placeholderText: qsTr("Pesquisar codigo, nome ou departamento")
                            text: root.sectorSearchText
                            onTextEdited: root.sectorSearchText = text
                        }
                        Label {
                            Layout.fillWidth: true
                            visible: !root.usesSectorSelection
                            text: qsTr("Ignorado nesta quebra (nao filtra a serie).")
                            color: Theme.mutedText
                            wrapMode: Text.Wrap
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.gap
                            visible: root.usesSectorSelection

                            ActionButton {
                                objectName: "analyticsSelectAllSectors"
                                Layout.preferredWidth: 130
                                text: qsTr("Selecionar todas")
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
                        ListView {
                            objectName: "analyticsSectorList"
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            enabled: root.usesSectorSelection
                            model: root.filteredDimensionList("sectors", root.sectorSearchText)
                            ScrollBar.vertical: ScrollBar {}

                            delegate: SelectionOption {
                                required property var modelData
                                value: String(modelData)
                                displayText: root.organizationalUnitLabel(value)
                                optionObjectName: "analyticsSectorOption-" + value
                                checked: root.isSelected(root.selectedSectors, String(modelData))
                                onToggled: selected => {
                                    root.selectedSectors = root.toggleValue(root.selectedSectors, String(modelData), selected);
                                    root.selectedPeople = [];
                                    root.invalidateCustomAnalysis();
                                }
                            }
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 216
                    color: Theme.panel
                    border.color: Theme.border
                    radius: Theme.radius
                    opacity: root.usesPeopleSelection ? 1.0 : 0.55
                    enabled: root.usesPeopleSelection

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: Theme.gap

                        Label {
                            text: qsTr("Pessoas")
                            color: Theme.text
                            font.bold: true
                        }
                        Label {
                            Layout.fillWidth: true
                            visible: !root.usesPeopleSelection
                            text: qsTr("Ignorado nesta quebra (nao filtra a serie).")
                            color: Theme.mutedText
                            wrapMode: Text.Wrap
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.gap
                            visible: root.usesPeopleSelection

                            ActionButton {
                                objectName: "analyticsSelectAllPeople"
                                Layout.preferredWidth: 130
                                text: qsTr("Selecionar todas")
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
                        Label {
                            Layout.fillWidth: true
                            visible: root.usesPeopleSelection && root.dimensionList("people").length === 0
                            text: qsTr("Nenhuma pessoa disponivel para a selecao atual")
                            color: Theme.mutedText
                            wrapMode: Text.Wrap
                        }
                        ListView {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            enabled: root.usesPeopleSelection
                            model: root.dimensionList("people")
                            ScrollBar.vertical: ScrollBar {}

                            delegate: SelectionOption {
                                required property var modelData
                                value: String(modelData)
                                optionObjectName: "analyticsPersonOption-" + value
                                checked: root.isSelected(root.selectedPeople, String(modelData))
                                onToggled: selected => {
                                    root.selectedPeople = root.toggleValue(root.selectedPeople, String(modelData), selected);
                                    root.invalidateCustomChart();
                                }
                            }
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
                title: root.chartTitle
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
