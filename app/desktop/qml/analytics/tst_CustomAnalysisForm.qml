// Qt Quick Test of the custom analysis form against a view model of plain QML data (owner
// 2026-12-08, questionnaire items 1, 2, 4, 5, 6, 8, 9 and 24; each test names the assumed
// readings and pending questions). Each test builds its own form.
import QtQuick
import QtQuick.Controls
import QtTest
import SsaConsultaRapida
import "../components" as Components

Item {
    id: scene
    width: 1180
    height: 900

    readonly property var lists: ({
            "divisions": ["SMIN", "SMME", "SMIE"],
            "sectors": ["IEE1", "IEE3", "MEL1"],
            "people": ["Ana", "Bruno"]
        })
    readonly property var chartModel: ({
            "categories": ["IEE1", "IEE3"],
            "series": [
                {
                    "name": "total",
                    "values": [3, 5],
                    "trendValues": []
                }
            ],
            "subtitle": "",
            "qualityText": "",
            "available": true
        })

    Component {
        id: viewModelComponent

        QtObject {
            id: fake

            property bool loading: false
            property string errorMessage: ""
            property var dashboard: ({})
            property var customSeries: ({})
            property var dimensionValues: ({})
            property var warningWindowDays: 30
            // The status of each request kind, as ActivityAnalyticsViewModel names them.
            property string dimensionValuesStatus: "idle"
            property string customSeriesStatus: "idle"
            readonly property int maxWarningWindowDays: 365
            readonly property string quickReportDefaultDivision: "SMIN"
            readonly property string quickReportDefaultSector: "IEE3"
            readonly property var stateOptions: [
                {
                    "code": "ADM",
                    "description": "Aguardando Departamento de Manutencao"
                },
                {
                    "code": "SEE",
                    "description": "Servico em Execucao"
                }
            ]
            property int dimensionRequests: 0
            property var lastDimensionSelection: ({})
            property int customRequests: 0

            signal invalidated
            signal canceled
            signal exportFileWritten(bool succeeded)

            // The ISO weeks whose Thursday falls in the month.
            function isoMonthSelection(year, month) {
                const day = new Date(year, month - 1, 1);
                while (day.getDay() !== 4)
                    day.setDate(day.getDate() + 1);
                const first = fake.isoWeekOf(day);
                let last = first;
                for (; ; ) {
                    day.setDate(day.getDate() + 7);
                    if (day.getMonth() !== month - 1)
                        break;
                    last = fake.isoWeekOf(day);
                }
                return {
                    "year": year,
                    "month": month,
                    "firstYear": first.year,
                    "firstWeek": first.week,
                    "lastYear": last.year,
                    "lastWeek": last.week
                };
            }

            function isoWeekOf(date) {
                const utc = new Date(Date.UTC(date.getFullYear(), date.getMonth(), date.getDate()));
                const weekDay = utc.getUTCDay() || 7;
                utc.setUTCDate(utc.getUTCDate() + 4 - weekDay);
                const yearStart = new Date(Date.UTC(utc.getUTCFullYear(), 0, 1));
                return {
                    "year": utc.getUTCFullYear(),
                    "week": Math.ceil(((utc - yearStart) / 86400000 + 1) / 7)
                };
            }

            // As ActivityAnalyticsViewModel (owner 2026-12-09, Data inicial / Data final).
            function isoWeekOfDate(date) {
                return fake.isoWeekOf(date);
            }

            function isoWeekDays(year, week) {
                const january4 = new Date(year, 0, 4);
                const monday = new Date(year, 0, 4 - (january4.getDay() + 6) % 7 + 7 * (week - 1));
                const thursday = new Date(monday.getFullYear(), monday.getMonth(), monday.getDate() + 3);
                return {
                    "monday": monday,
                    "sunday": new Date(monday.getFullYear(), monday.getMonth(), monday.getDate() + 6),
                    "month": thursday.getMonth() + 1
                };
            }

            // 28 December is always in the last ISO week of its year.
            function isoWeeksInYear(year) {
                return fake.isoWeekOf(new Date(year, 11, 28)).week;
            }

            function currentIsoMonthSelection() {
                return fake.isoMonthSelection(2026, 11);
            }

            function currentIsoWeekSelection() {
                return {
                    "year": 2026,
                    "month": 12,
                    "firstYear": 2026,
                    "firstWeek": 50,
                    "lastYear": 2026,
                    "lastWeek": 50
                };
            }

            function yearToDateSelection() {
                return {
                    "year": 2026,
                    "month": 0,
                    "firstYear": 2026,
                    "firstWeek": 1,
                    "lastYear": 2026,
                    "lastWeek": 50
                };
            }

            function lastTwelveIsoMonthsSelection() {
                return {
                    "year": 2026,
                    "month": 11,
                    "firstYear": 2025,
                    "firstWeek": 49,
                    "lastYear": 2026,
                    "lastWeek": 48
                };
            }

            // The twelve ISO months of the year, as the calendar beside the period lists them.
            function isoYearCalendar(year) {
                const months = [];
                for (let month = 1; month <= 12; ++month) {
                    const period = fake.isoMonthSelection(year, month);
                    months.push({
                        "year": year,
                        "month": month,
                        "firstWeekLabel": String(period.firstYear * 100 + period.firstWeek),
                        "lastWeekLabel": String(period.lastYear * 100 + period.lastWeek)
                    });
                }
                return months;
            }

            function organizationalUnitLabel(code) {
                return String(code);
            }

            function customChartTitle(selection) {
                return "SSAs " + selection.firstYear + selection.firstWeek;
            }

            function sortedLegendEntries(entries, order, selection) {
                return entries;
            }

            function clearCustomSeries() {
                fake.customSeries = ({});
                fake.customSeriesStatus = "idle";
            }

            function requestCustomSeries(selection) {
                fake.customRequests += 1;
                fake.customSeriesStatus = "loading";
                return true;
            }

            function publishSeries(model) {
                fake.customSeriesStatus = "ready";
                fake.customSeries = model;
            }

            // Held until the test publishes, like the real one finishing on its worker.
            function requestDimensionValues(selection) {
                fake.dimensionRequests += 1;
                fake.lastDimensionSelection = selection;
                fake.dimensionValuesStatus = "loading";
                return true;
            }

            // The real view model sets the status before it announces the lists, and announces
            // every result: a copy, so the same lists published twice still notify.
            function publish(values) {
                fake.dimensionValuesStatus = "ready";
                fake.dimensionValues = Object.assign({}, values);
            }

            function cancel() {
                if (fake.dimensionValuesStatus === "loading")
                    fake.dimensionValuesStatus = "canceled";
                if (fake.customSeriesStatus === "loading")
                    fake.customSeriesStatus = "canceled";
                fake.canceled();
            }

            function writeExportFile(path, content) {
            }

            function reportExportFailure() {
            }
        }
    }

    Component {
        id: formComponent

        AnalyticsCustomAnalysis {
            height: 900
        }
    }

    // The Analises tab of Preferencias, whose lists repeat the ones of this form.
    Component {
        id: preferencesTabComponent

        Components.PreferencesAnalyticsTab {
            width: 700
            height: 900
            viewModel: ({
                    "ui": {
                        "analyticsOptions": {
                            "tab": 0,
                            "dashboard_period": 0,
                            "custom_period": 0,
                            "calendar_visible": 0,
                            "metric": 1,
                            "grain": 0,
                            "breakdown_division": 1,
                            "breakdown_sector": 0,
                            "breakdown_person": 0,
                            "person_role": 2,
                            "category_sort": 0,
                            "legend": 0,
                            "quick_reports": 0,
                            "hide_zero_categories": 0,
                            "hide_zero_series": 0,
                            "include_empty_people": 0,
                            "list_zero_values": 0,
                            "chart_table": 0
                        },
                        "setAnalyticsOption": function (key, value) {}
                    }
                })
        }
    }

    TestCase {
        id: testCase
        name: "CustomAnalysisForm"
        when: windowShown

        // A form of the given width with its lists asked; the test publishes them.
        function makeForm(width) {
            const model = createTemporaryObject(viewModelComponent, testCase);
            const form = createTemporaryObject(formComponent, scene, {
                "analyticsViewModel": model,
                "width": width === undefined ? scene.width : width
            });
            verify(form !== null);
            form.active = true;
            compare(model.dimensionRequests, 1);
            return {
                "model": model,
                "form": form
            };
        }

        function box(form, name) {
            const item = findChild(form, name);
            verify(item !== null, name);
            return item.mapToItem(form, 0, 0, item.width, item.height);
        }

        // Item 5 (owner 2026-12-08): three boxes. Assumed reading (owner questionnaire 2, block
        // E2): Divisao alone at the start; a box drops the chart and asks no list.
        function test_breakdown_is_three_boxes() {
            const t = makeForm();
            t.model.publish(scene.lists);
            const division = findChild(t.form, "analyticsBreakdownDivision");
            const sector = findChild(t.form, "analyticsBreakdownSector");
            const person = findChild(t.form, "analyticsBreakdownPerson");
            verify(division.checked && !sector.checked && !person.checked);
            t.model.publishSeries(scene.chartModel);
            verify(t.form.hasChartResult);

            sector.click();
            verify(t.form.breakdownSector);
            verify(!t.form.hasChartResult);
            compare(t.model.dimensionRequests, 1);
            const selection = t.form.requestSelection();
            compare(selection.breakdownDivision, true);
            compare(selection.breakdownSector, true);
            compare(selection.breakdownPerson, false);

            // The boxes follow a breakdown set by the program (a quick report) after a click.
            t.form.setBreakdown(false, false, true);
            verify(!division.checked && !sector.checked && person.checked);
            // No box is the total (B-Q2 recommendation): with the lists ready it can run.
            t.form.setBreakdown(false, false, false);
            verify(t.form.canAnalyze);
            compare(findChild(t.form, "analyticsRefreshOptions"), null);
            compare(findChild(t.form, "analyticsUnknownStateWarning"), null);
        }

        // Item 5 (B-Q3, assumed reading of owner item 4, pending owner questionnaire 2, block
        // E1 (b)): the three lists filter whatever the boxes say.
        function test_lists_filter_outside_the_breakdown() {
            const t = makeForm();
            t.model.publish(scene.lists);
            t.form.selectSector("IEE3");
            t.form.selectPerson("Ana");
            const selection = t.form.requestSelection();
            compare(selection.sectors, ["IEE3"]);
            compare(selection.people, ["Ana"]);
            compare(t.model.lastDimensionSelection.sectors, ["IEE3"]);
        }

        // Items 1 and 2: the person box outlines the people list until someone is chosen; an
        // empty list of people is no missing field but a chart with no data.
        function test_person_box_outlines_the_people_list() {
            const t = makeForm();
            t.model.publish(scene.lists);
            t.form.setBreakdown(false, true, true);
            const outline = findChild(t.form, "analyticsPeopleBoxRequired");
            verify(outline !== null);
            verify(outline.visible);
            verify(!t.form.canAnalyze);
            t.form.selectPerson("Ana");
            verify(!outline.visible);
            verify(t.form.canAnalyze);

            t.form.clearPeople();
            t.form.refreshDimensions();
            t.model.publish({
                "divisions": ["SMIN"],
                "sectors": ["IEE3"],
                "people": []
            });
            verify(t.form.noPeopleToChoose);
            verify(!outline.visible);
            verify(!t.form.canAnalyze);
            const card = findChild(t.form, "customAnalysisChart");
            // With its accents since 2026-12-09 (owner: accents in every text on screen).
            compare(card.emptyMessage, "Sem dados disponíveis para o período selecionado");
        }

        // Items 1 and 2: an unknown state and a missing warning window outline their fields.
        function test_unknown_state_and_missing_warning_outline_their_fields() {
            const t = makeForm();
            t.model.publish(scene.lists);
            t.form.setMetricIndex(0);
            t.model.publish(scene.lists);
            const state = findChild(t.form, "analyticsStateFilterRequired");
            verify(!state.visible);
            t.form.setStateFilterText("see, xyz");
            verify(state.visible);
            verify(state.hint.indexOf("XYZ") >= 0);
            verify(!t.form.canAnalyze);
            t.form.setStateFilterText("see");
            verify(!state.visible);
            verify(t.form.canAnalyze);

            t.form.setMetricIndex(8);
            t.model.publish(scene.lists);
            const field = findChild(t.form, "analyticsCustomWarningField");
            const warning = findChild(t.form, "analyticsCustomWarningRequired");
            field.text = "";
            verify(warning.visible);
            verify(!t.form.canAnalyze);
            field.text = "14";
            verify(!warning.visible);
            verify(t.form.canAnalyze);
        }

        // Owner 2026-12-08 (item 4): nothing deleted or emptied without a warning; 2026-12-03:
        // "Ano ate agora" stops clearing. Assumed reading (coordinator), pending owner
        // questionnaire A-Q3: a new division clears no sector and no person; new lists without
        // them keep them checked, first and without data (the look: design recommendation,
        // pending owner questionnaire A-Q1).
        function test_division_change_and_new_lists_keep_every_pick() {
            const t = makeForm();
            t.model.publish(scene.lists);
            t.form.setBreakdown(false, true, true);
            t.form.selectSector("IEE3");
            t.model.publish(scene.lists);
            t.form.selectPerson("Ana");
            t.form.selectDivision("SMME");
            compare(t.form.selectedSectors, ["IEE3"]);
            compare(t.form.selectedPeople, ["Ana"]);
            const requests = t.model.dimensionRequests;
            t.model.publish({
                "divisions": ["SMIN", "SMME"],
                "sectors": ["MEL1"],
                "people": ["Dora"]
            });
            compare(t.model.dimensionRequests, requests);
            compare(t.form.selectedSectors, ["IEE3"]);
            compare(t.form.selectedPeople, ["Ana"]);
            const sectors = findChild(t.form, "analyticsSectorList");
            tryCompare(sectors, "count", 2);
            const kept = findChild(t.form, "analyticsSectorOption-IEE3");
            const listed = findChild(t.form, "analyticsSectorOption-MEL1");
            verify(kept !== null && listed !== null);
            verify(kept.withoutData);
            verify(!listed.withoutData);
            verify(kept.y < listed.y);
            verify(findChild(t.form, "analyticsPersonOption-Ana").withoutData);
        }

        // Owner item 4 and 2026-12-03 ("Ano ate agora" stops clearing): a period shortcut whose
        // new lists lack the chosen division keeps the division and the sector checked; only a
        // quick report falls back to the default scope (review R2-02, 2026-12-09).
        // [2026-12-09 evening: no quick report falls back any more; the owner named the default
        // scope a defect. See test_quick_report_with_nothing_chosen_picks_no_division.]
        function test_period_shortcut_keeps_a_division_its_lists_lack() {
            const t = makeForm();
            t.model.publish(scene.lists);
            t.form.setBreakdown(false, true, false);
            t.form.selectDivision("SMME");
            t.form.selectSector("MEL1");
            t.model.publish(scene.lists);
            t.form.applyYearToDate();
            const requests = t.model.dimensionRequests;
            t.model.publish({
                "divisions": ["SMIN"],
                "sectors": ["IEE3"],
                "people": ["Ana"]
            });
            compare(t.form.selectedDivisions, ["SMME"]);
            compare(t.form.selectedSectors, ["MEL1"]);
            compare(t.model.dimensionRequests, requests);
        }

        // Owner 2026-12-09: a quick report never picks a division or a sector by itself ("de que
        // caralho de lugar o defeito virou algo a se manter", about "SMMU e MMU1"): with nothing
        // chosen it covers every division; a report by sector checks the sectors of its lists.
        function test_quick_report_with_nothing_chosen_picks_no_division() {
            const t = makeForm();
            t.model.publish(scene.lists);
            compare(t.form.selectedDivisions, []);
            findChild(t.form, "analyticsOverdueByArea").click();
            t.model.publish(scene.lists);
            compare(t.form.selectedDivisions, []);
            verify(findChild(t.form, "analyticsDivisionAll").checked);
            compare(t.form.selectedSectors, scene.lists.sectors);
            compare(t.model.dimensionRequests, 2);
        }

        // Item 4: "Selecionar todas" checks what the search shows and keeps the hidden picks.
        function test_select_all_checks_only_what_the_search_shows() {
            const t = makeForm();
            t.model.publish(scene.lists);
            t.form.divisionSearchText = "smi";
            t.form.selectAllDivisions();
            compare(t.form.selectedDivisions, ["SMIN", "SMIE"]);
            t.form.divisionSearchText = "smme";
            t.form.selectAllDivisions();
            compare(t.form.selectedDivisions, ["SMIN", "SMIE", "SMME"]);
            verify(!findChild(t.form, "analyticsDivisionAll").checked);
            t.form.clearDivisions();
            verify(findChild(t.form, "analyticsDivisionAll").checked);
        }

        // Item 9: "Tentar de novo" only after a cancel or a failure of the lists.
        function test_retry_shows_only_after_a_cancel() {
            const t = makeForm();
            const retry = findChild(t.form, "analyticsRetryDivisions");
            verify(!retry.visible);
            t.model.cancel();
            verify(retry.visible);
            verify(findChild(t.form, "analyticsRetryPeople").visible);
            verify(!findChild(t.form, "analyticsDivisionSearch").visible);
            retry.click();
            compare(t.model.dimensionRequests, 2);
            verify(!retry.visible);
            t.model.publish(scene.lists);
            verify(findChild(t.form, "analyticsDivisionSearch").visible);
        }

        // Review R4 2026-12-09 (finding 10): item 9 names a failure too; failed lists show
        // "Tentar de novo" as a cancel does.
        function test_retry_shows_after_a_failure_of_the_lists() {
            const t = makeForm();
            const retry = findChild(t.form, "analyticsRetryDivisions");
            verify(!retry.visible);
            t.model.dimensionValuesStatus = "failed";
            verify(retry.visible);
            verify(findChild(t.form, "analyticsRetryPeople").visible);
            verify(!findChild(t.form, "analyticsDivisionSearch").visible);
        }

        // Review R2-09 2026-12-09: only the deadline metric sends the warning window, so a window
        // saved on the Painel does not change the request of another metric.
        function test_warning_window_goes_only_with_the_deadline_metric() {
            const t = makeForm();
            t.model.publish(scene.lists);
            t.form.setMetricIndex(8);
            t.model.publish(scene.lists);
            findChild(t.form, "analyticsCustomWarningField").text = "14";
            compare(t.form.requestSelection().warningWindowDays, 14);
            t.form.setMetricIndex(0);
            t.model.publish(scene.lists);
            verify(!("warningWindowDays" in t.form.requestSelection()));
        }

        // External review 2026-12-28: a new saved value replaced the number typed for this analysis alone.
        function test_a_saved_warning_window_never_replaces_the_typed_one() {
            const t = makeForm();
            const field = findChild(t.form, "analyticsCustomWarningField");
            compare(field.text, "30");
            t.model.warningWindowDays = 45;
            compare(field.text, "45");
            field.text = "14";
            t.model.warningWindowDays = 60;
            compare(field.text, "14");
        }

        // Item 9 (owner 2026-12-08) and spec D 10a (assumed reading, not asked to the owner): a
        // stepped year asks for the lists once, when the steps stop, and the chart waits for them.
        function test_stepped_year_asks_the_lists_once() {
            const t = makeForm();
            t.model.publish(scene.lists);
            verify(t.form.canAnalyze);
            // 2026-12-09: the year of the month line is gone (owner: Mes inicial / Mes final);
            // the first year steps the same way.
            const year = findChild(t.form, "analyticsCustomFirstYear");
            year.value = 2025;
            year.valueModified();
            year.value = 2024;
            year.valueModified();
            compare(t.form.firstYear, 2024);
            compare(t.model.dimensionRequests, 1);
            verify(!t.form.canAnalyze);
            tryCompare(t.model, "dimensionRequests", 2, Theme.typedPeriodListsDelayMs * 8);
            wait(Theme.typedPeriodListsDelayMs * 2);
            compare(t.model.dimensionRequests, 2);
        }

        // Item 4 (owner 2026-12-08: screen and filtered data agree). Assumed reading: the card has
        // a title only with a result; the month shows only a month range.
        function test_title_and_month_follow_the_request() {
            const t = makeForm();
            t.model.publish(scene.lists);
            const card = findChild(t.form, "customAnalysisChart");
            compare(card.title, "");
            compare(card.emptyMessage, "");
            t.model.publishSeries(scene.chartModel);
            compare(card.title, t.form.chartTitle);

            // Owner 2026-12-09: "Mes inicial" and "Mes final" show the months of the range, from
            // its weeks (was: one month combo, "-" for a range of more months); the ISO text is
            // always there and names the weeks.
            const monthStart = findChild(t.form, "analyticsCustomMonthStart");
            const monthEnd = findChild(t.form, "analyticsCustomMonthEnd");
            const summary = findChild(t.form, "analyticsCustomIsoRangeSummary");
            t.form.applyLastTwelveMonths();
            compare(t.form.periodMonth, 0);
            compare(monthStart.displayText, "Dez");
            compare(monthEnd.displayText, "Nov");
            verify(summary.visible && summary.text.indexOf("202549") >= 0 && summary.text.indexOf("202648") >= 0, summary.text);
            // Owner 2026-12-10 (P158 c): the Thursday of the first and of the last week, by date.
            verify(summary.text.indexOf("quintas-feiras de 04/12/2025 a 26/11/2026") >= 0, summary.text);
            compare(card.title, "");
            t.form.applyLastMonth();
            compare(t.form.periodMonth, 11);
            compare(monthStart.displayText, "Nov");
            compare(monthEnd.displayText, "Nov");
        }

        // Owner 2026-12-09 (Mes inicial / Mes final): a month picked starts or ends the range at
        // its first or last ISO week; a start after the end moves the end with it, an end before
        // the start moves the start; a month after the running one ends at the running week.
        function test_month_boxes_set_the_first_and_the_last_week() {
            const t = makeForm();
            t.model.publish(scene.lists);
            const monthStart = findChild(t.form, "analyticsCustomMonthStart");
            const monthEnd = findChild(t.form, "analyticsCustomMonthEnd");
            compare(monthStart.width, t.form.periodColumnWidth);
            compare(monthEnd.width, t.form.periodColumnWidth);
            t.form.firstYear = 2026;
            t.form.lastYear = 2026;
            monthStart.value = 3;
            monthStart.valueModified();
            const march = t.model.isoMonthSelection(2026, 3);
            compare([t.form.firstYear, t.form.firstWeek], [march.firstYear, march.firstWeek]);
            compare(t.form.firstMonth, 3);
            monthEnd.value = 5;
            monthEnd.valueModified();
            const may = t.model.isoMonthSelection(2026, 5);
            compare([t.form.lastYear, t.form.lastWeek], [may.lastYear, may.lastWeek]);
            compare([t.form.firstMonth, t.form.lastMonth], [3, 5]);
            compare(t.form.periodScope, 0);
            // A start after the end: the end follows.
            monthStart.value = 7;
            monthStart.valueModified();
            compare([t.form.firstMonth, t.form.lastMonth], [7, 7]);
            compare(t.form.periodScope, 2);
            // An end before the start: the start follows.
            monthEnd.value = 2;
            monthEnd.valueModified();
            compare([t.form.firstMonth, t.form.lastMonth], [2, 2]);
            // December of the running year (the fake runs in week 50 of 2026): the running week.
            monthEnd.value = 12;
            monthEnd.valueModified();
            compare([t.form.lastYear, t.form.lastWeek], [2026, 50]);
            // Typed: the short name or the number.
            compare(monthStart.valueFromText("abr", Qt.locale()), 4);
            compare(monthStart.valueFromText("9", Qt.locale()), 9);
            compare(monthStart.textFromValue(3, Qt.locale()), "Mar");
        }

        // Owner 2026-12-09 (later the same day): no check box to turn the calendar on; the dates
        // are the first line, always open to a pick (a calendar of the month; Esc closes without
        // picking); the day picked waits, shown in its field, until the Enter button applies it.
        function test_dates_pick_the_weeks_and_enter_applies_them() {
            const t = makeForm();
            t.model.publish(scene.lists);
            compare(findChild(t.form, "analyticsCustomCalendarSelection"), null);
            const firstDate = findChild(t.form, "analyticsCustomFirstDate");
            const lastDate = findChild(t.form, "analyticsCustomLastDate");
            const apply = findChild(t.form, "analyticsCustomApplyDates");
            compare(apply.symbol, "enter");
            verify(firstDate.enabled && lastDate.enabled && !apply.enabled);
            // The first line of the period, in the columns of the fields under it.
            verify(box(t.form, "analyticsCustomFirstDate").y < box(t.form, "analyticsCustomFirstYear").y);
            compare(box(t.form, "analyticsCustomFirstDate").x, box(t.form, "analyticsCustomFirstYear").x);
            compare(box(t.form, "analyticsCustomLastDate").x, box(t.form, "analyticsCustomLastYear").x);
            // The dates show the range: the Monday of the first week, the Sunday of the last.
            const monday = t.model.isoWeekDays(t.form.firstYear, t.form.firstWeek).monday;
            compare(firstDate.text, Qt.formatDate(monday, "dd/MM/yyyy"));

            // Esc closes the calendar and changes nothing.
            const before = [t.form.firstYear, t.form.firstWeek, t.form.lastYear, t.form.lastWeek];
            firstDate.openCalendar();
            const picker = findChild(firstDate, "analyticsDatePicker");
            tryVerify(() => picker.opened);
            keyClick(Qt.Key_Escape);
            tryVerify(() => !picker.visible);
            compare([t.form.firstYear, t.form.firstWeek, t.form.lastYear, t.form.lastWeek], before);

            // A day picked waits in its field; Enter makes its ISO week the start.
            firstDate.picked(new Date(2026, 8, 16));
            compare(firstDate.text, "16/09/2026");
            compare([t.form.firstYear, t.form.firstWeek, t.form.lastYear, t.form.lastWeek], before);
            verify(apply.enabled);
            apply.clicked();
            compare([t.form.firstYear, t.form.firstWeek], [2026, 38]);
            compare([t.form.lastYear, t.form.lastWeek], [before[2], before[3]]);
            verify(!apply.enabled);
            compare(t.form.periodScope, 0);
            // A start after the end moves the end with it.
            t.form.applyDateRange(new Date(2026, 11, 2), null);
            compare([t.form.firstYear, t.form.firstWeek], [2026, 49]);
            verify(t.form.lastYear * 100 + t.form.lastWeek >= 202649);
            // A pick left unapplied gives way to a shortcut.
            lastDate.picked(new Date(2026, 11, 31));
            t.form.applyLastMonth();
            verify(!apply.enabled);
        }

        // PR #18 review: the calendar ends inside the window when it opens, and again after the
        // window shrinks under it while it is open.
        function test_calendar_stays_inside_the_window() {
            const t = makeForm();
            t.model.publish(scene.lists);
            const lastDate = findChild(t.form, "analyticsCustomLastDate");
            lastDate.openCalendar();
            const picker = findChild(lastDate, "analyticsDatePicker");
            tryVerify(() => picker.opened);
            const overlay = picker.parent;
            const inside = () => picker.x >= 0 && picker.y >= 0 && picker.x + picker.width <= overlay.width && picker.y + picker.height <= overlay.height;
            verify(inside(), "open: " + picker.y + " + " + picker.height + " in " + overlay.height);
            const win = overlay.Window.window;
            const savedHeight = win.height;
            // Shorter than the bottom of the calendar where it is now.
            const shorter = Math.floor(picker.y + picker.height) - 40;
            console.info("calendar", picker.x, picker.y, picker.width, picker.height, "window", win.width, win.height, "overlay", overlay.width, overlay.height, "shorter", shorter);
            win.height = shorter;
            tryCompare(overlay, "height", shorter);
            console.info("calendar after", picker.x, picker.y, picker.width, picker.height, "overlay", overlay.width, overlay.height);
            tryVerify(inside, 1000, "calendar outside the shorter window");
            keyClick(Qt.Key_Escape);
            tryVerify(() => !picker.visible);
            win.height = savedHeight;
            tryCompare(overlay, "height", savedHeight);
        }

        // Owner 2026-12-09: the shortcuts in a box of their own inside the period box, with what
        // each one selects behind its "?".
        function test_shortcuts_box_inside_the_period_with_its_help() {
            const t = makeForm();
            waitForRendering(t.form);
            const period = box(t.form, "analyticsCustomPeriodArea");
            const shortcuts = box(t.form, "analyticsCustomPeriodShortcutsArea");
            verify(shortcuts.x > period.x && shortcuts.x + shortcuts.width < period.x + period.width);
            verify(shortcuts.y > period.y && shortcuts.y + shortcuts.height < period.y + period.height);
            const button = findChild(t.form, "analyticsCustomPeriodShortcutsAreaHelp");
            verify(button !== null && button.visible);
            mouseClick(button);
            const helpPopup = findChild(t.form, "analyticsAreaHelpPopup");
            tryVerify(() => helpPopup.opened);
            verify(helpPopup.text.indexOf("Últimos 12 meses") >= 0);
            keyClick(Qt.Key_Escape);
            tryVerify(() => !helpPopup.visible);
        }

        // Spec B 3.5: the reports by area check the sector box alone, the reports by person the
        // sector and person boxes. Every report puts the people aside (review R2-01 2026-12-09:
        // people kept from before narrowed a report by area unseen); a report by person fills
        // them from its lists.
        function test_quick_reports_check_their_boxes() {
            const t = makeForm();
            t.model.publish(scene.lists);
            // A division chosen: the reports keep it instead of the default scope.
            t.form.selectDivision("SMIN");
            t.model.publish(scene.lists);
            t.form.selectPerson("Ana");
            findChild(t.form, "analyticsOverdueByArea").click();
            compare([t.form.breakdownDivision, t.form.breakdownSector, t.form.breakdownPerson], [false, true, false]);
            compare(t.form.selectedPeople, []);
            t.model.publish(scene.lists);
            compare(t.form.selectedSectors, scene.lists.sectors);
            findChild(t.form, "analyticsExecutedByPerson").click();
            compare([t.form.breakdownDivision, t.form.breakdownSector, t.form.breakdownPerson], [false, true, true]);
            compare(t.form.selectedPeople, []);
            t.model.publish(scene.lists);
            compare(t.form.selectedPeople, ["Ana", "Bruno"]);
        }

        // Item 24 (owner 2026-12-08): the lists follow the states. Assumed reading: when the edit
        // ends, once per set of codes.
        function test_state_edit_asks_the_lists_when_it_ends() {
            const t = makeForm();
            t.model.publish(scene.lists);
            t.form.setMetricIndex(0);
            t.model.publish(scene.lists);
            const requests = t.model.dimensionRequests;
            t.form.setStateFilterText("see");
            compare(t.model.dimensionRequests, requests);
            t.form.commitStateFilter();
            compare(t.model.dimensionRequests, requests + 1);
            compare(t.model.lastDimensionSelection.states, ["SEE"]);
            t.model.publish(scene.lists);
            t.form.commitStateFilter();
            compare(t.model.dimensionRequests, requests + 1);
            t.form.setStateFilterText("see, xyz");
            t.form.commitStateFilter();
            compare(t.model.dimensionRequests, requests + 1);
        }

        // Owner 2026-12-09 (replaces item 6 of 2026-12-08, "two bubbles"): the period is one box,
        // its fields and its four shortcuts inside it with no box of their own; the SOM/ISO
        // calendar beside it, as high, or under it in a narrow row; every year, month and week
        // field exactly as wide as a year, in two aligned columns.
        function test_period_is_one_box_with_the_calendar_beside() {
            for (const width of [1180, 760]) {
                const t = makeForm(width);
                waitForRendering(t.form);
                const area = box(t.form, "analyticsCustomPeriodArea");
                const shortcuts = box(t.form, "analyticsCustomPeriodShortcutsArea");
                const calendar = box(t.form, "analyticsIsoMonthCalendar");
                compare(area.width, t.form.periodAreaWidth);
                verify(shortcuts.x >= area.x && shortcuts.x + shortcuts.width <= area.x + area.width, "shortcuts inside the period box");
                verify(shortcuts.y >= area.y && shortcuts.y + shortcuts.height <= area.y + area.height, "shortcuts inside the period box");
                if (width === 1180) {
                    verify(t.form.periodShortcutsBeside);
                    verify(t.form.periodCalendarBeside);
                }
                if (t.form.periodCalendarBeside) {
                    verify(calendar.x >= area.x + area.width);
                    compare(calendar.y, area.y);
                    compare(calendar.height, area.height);
                } else {
                    verify(calendar.y >= area.y + area.height);
                }
                verify(findChild(t.form, "analyticsIsoMonthCalendarFlick") !== null);
                const names = ["analyticsCustomYearToDate", "analyticsCustomLastTwelveMonths", "analyticsCustomLastMonth", "analyticsCustomCurrentMonthToDate"];
                for (const name of names) {
                    const shortcut = box(t.form, name);
                    compare(shortcut.width, t.form.periodShortcutWidth, name);
                    compare(shortcut.x, box(t.form, names[0]).x, name);
                }
                const firstColumn = ["analyticsCustomFirstYear", "analyticsCustomMonthStart", "analyticsCustomFirstWeek"];
                const lastColumn = ["analyticsCustomLastYear", "analyticsCustomMonthEnd", "analyticsCustomLastWeek"];
                for (const name of firstColumn.concat(lastColumn)) {
                    compare(box(t.form, name).width, t.form.periodColumnWidth, name);
                    verify(box(t.form, name).x + box(t.form, name).width <= area.x + area.width, name);
                }
                for (const name of firstColumn.concat(["analyticsCustomFirstDate"]))
                    compare(box(t.form, name).x, box(t.form, firstColumn[0]).x, name);
                for (const name of lastColumn.concat(["analyticsCustomLastDate"]))
                    compare(box(t.form, name).x, box(t.form, lastColumn[0]).x, name);
                // Nothing of the old month line or the calendar command is left.
                for (const name of ["analyticsCustomMonthCombo", "analyticsCustomPreviousMonth", "analyticsCustomNextMonth", "analyticsCustomPeriodYear", "analyticsCustomCalendarToggle"])
                    compare(findChild(t.form, name), null, name);
                compare(findChild(t.form, "analyticsStateChooserButton").symbol, "more");
                // The fields of Metricas and Grafico keep one width; a row of controls does not
                // fill its cell.
                for (const name of ["analyticsBreakdownBoxes", "analyticsStateFilterRow", "analyticsCustomWarningField"])
                    compare(box(t.form, name).width, t.form.metricsFieldWidth, name);
            }
        }

        // Owner 2026-12-09: "Metricas" holds the data, "Grafico" the options of the chart (the
        // former "Quebra" first, then Legenda, Ordenacao and Granularidade), each with a help at
        // [later the same day: the help is a "?" beside the title]
        // its right; the pairs of a row far apart; "Grafico" before "Relatorios rapidos", the last
        // box before the lists; Pessoas has a search; the list commands are icons.
        function test_metrics_and_chart_options_with_their_help() {
            const t = makeForm();
            t.model.publish(scene.lists);
            waitForRendering(t.form);
            const metrics = findChild(t.form, "analyticsCustomMetricsArea");
            const chart = findChild(t.form, "analyticsCustomChartArea");
            for (const name of ["analyticsMetric", "analyticsPersonRole", "analyticsStateFilterRow", "analyticsCustomWarningField"])
                verify(box(t.form, name).y < box(t.form, "analyticsCustomMetricsArea").y + metrics.height, name);
            for (const name of ["analyticsBreakdownBoxes", "analyticsLegendMode", "analyticsCategorySort", "analyticsGrain"])
                verify(findChild(chart, name) !== null, name);
            const choices = ["analyticsBreakdownBoxes", "analyticsLegendMode", "analyticsCategorySort", "analyticsGrain"].map(name => box(t.form, name));
            const middle = rect => rect.y + rect.height / 2;
            // Owner 2026-12-09 23h ("reagrupar deixando sempre as caixas de marcar na parte
            // superior"): the former Quebra first on a line of its own, Legenda under the check
            // boxes in its column, Ordenacao beside Legenda (were: Quebra and Legenda on one line,
            // Ordenacao on the next line under Quebra).
            verify(choices[1].y > choices[0].y && choices[1].x === choices[0].x, "the former Quebra first, then Legenda: " + JSON.stringify(choices.slice(0, 2)) + " pairs " + t.form.metricsPairsPerRow);
            verify(Math.abs(middle(choices[2]) - middle(choices[1])) <= 1 && choices[2].x > choices[1].x, "Ordenacao beside Legenda");
            // The two pairs of a row far apart.
            verify(box(t.form, "analyticsPersonRole").x - (box(t.form, "analyticsMetric").x + t.form.metricsFieldWidth) >= Theme.spacingLg * 3);
            // Owner 2026-12-09 (later the same day: "tire a ajuda ... somente deixe uma opcao
            // pequena de ajuda ao lado do titulo"): a "?" beside the title opens the help; no box
            // of help in the area.
            for (const name of ["analyticsCustomMetricsHelp", "analyticsCustomChartHelp"])
                compare(findChild(t.form, name), null, name);
            const helpPopup = findChild(t.form, "analyticsAreaHelpPopup");
            for (const [area, words] of [["analyticsCustomMetricsArea", "Situação atual"], ["analyticsCustomChartArea", "Granularidade no tempo"]]) {
                const button = findChild(t.form, area + "Help");
                verify(button !== null && button.visible, area);
                compare(button.symbol, "help");
                const title = box(t.form, area);
                verify(box(t.form, area + "Help").y < title.y + Theme.controlHeight * 1.5, "the ? on the title line of " + area);
                mouseClick(button);
                tryVerify(() => helpPopup.opened, 2000, area);
                verify(helpPopup.text.indexOf(words) >= 0, area);
                keyClick(Qt.Key_Escape);
                tryVerify(() => !helpPopup.visible, 2000, area);
            }
            // The check boxes start in the columns of the labels above them.
            compare(box(t.form, "analyticsHideZeroCategories").x, box(t.form, "analyticsBreakdownBoxes").x - t.form.metricsLabelWidth - Theme.gap);
            // Owner 2026-12-09 23h: the second pair of a row is Ordenacao now (was Legenda).
            compare(box(t.form, "analyticsIncludeEmptyPeople").x, box(t.form, "analyticsCategorySort").x - t.form.metricsLabelWidth - Theme.gap);
            verify(box(t.form, "analyticsCustomChartArea").y < box(t.form, "analyticsCustomQuickReportsArea").y);
            verify(box(t.form, "analyticsCustomQuickReportsArea").y < box(t.form, "analyticsDivisionBox").y);
            // The warning window shows only with "Prazo das pendentes".
            compare(findChild(t.form, "analyticsCustomWarningField").opacity, 0);
            t.form.setMetricIndex(8);
            compare(findChild(t.form, "analyticsCustomWarningField").opacity, 1);
            // The metric asks the lists again.
            t.model.publish(scene.lists);
            // Pessoas: a search, and icons for "select all" and "clear".
            const search = findChild(t.form, "analyticsPeopleSearch");
            verify(search !== null);
            t.form.peopleSearchText = "br";
            compare(t.form.listedValues("people", t.form.selectedPeople, t.form.peopleSearchText), ["Bruno"]);
            findChild(t.form, "analyticsSelectAllPeople").click();
            compare(t.form.selectedPeople, ["Bruno"]);
            for (const name of ["analyticsSelectAllDivisions", "analyticsSelectAllSectors", "analyticsSelectAllPeople"])
                compare(findChild(t.form, name).symbol, "select-all", name);
            for (const name of ["analyticsClearDivisions", "analyticsClearSectors", "analyticsClearPeople"])
                compare(findChild(t.form, name).symbol, "close", name);
        }

        // Owner 2026-12-09 23h, on the "Grafico" box: "deixar como esta mas reagrupar deixando
        // sempre as caixas de marcar na parte superior". The seven check boxes above the three
        // selection boxes, in columns; the selection boxes in the grid of pairs, in the order
        // they had; the two commands in the bottom right corner; in a wide and a narrow window.
        function test_chart_box_check_boxes_above_the_selection_boxes() {
            for (const width of [1180, 760]) {
                const t = makeForm(width);
                t.model.publish(scene.lists);
                waitForRendering(t.form);
                const area = box(t.form, "analyticsCustomChartArea");
                const breakdown = ["analyticsBreakdownDivision", "analyticsBreakdownSector", "analyticsBreakdownPerson"].map(name => box(t.form, name));
                const [hide, include, hideSeries, list] = ["analyticsHideZeroCategories", "analyticsIncludeEmptyPeople", "analyticsHideZeroSeries", "analyticsListZeroValues"].map(name => box(t.form, name));
                const [legend, sort, grain] = ["analyticsLegendMode", "analyticsCategorySort", "analyticsGrain"].map(name => box(t.form, name));
                const bottom = rect => rect.y + rect.height;
                // Still check boxes (owner rule 58), the three of the breakdown on one line.
                for (const name of ["analyticsBreakdownDivision", "analyticsBreakdownSector", "analyticsBreakdownPerson", "analyticsHideZeroCategories", "analyticsIncludeEmptyPeople", "analyticsHideZeroSeries", "analyticsListZeroValues"])
                    verify(findChild(t.form, name).checkable && findChild(t.form, name).indicator !== null, name);
                compare(breakdown[1].y, breakdown[0].y, width);
                compare(breakdown[2].y, breakdown[0].y, width);
                // The four options under that line, the selection boxes under every check box.
                for (const option of [hide, include, hideSeries, list])
                    verify(option.y >= bottom(breakdown[0]), width + " option under the breakdown: " + JSON.stringify(option));
                for (const combo of [legend, sort, grain])
                    for (const check of breakdown.concat([hide, include, hideSeries, list]))
                        verify(combo.y >= bottom(check), width + " selection box under the check boxes: " + JSON.stringify(combo) + " " + JSON.stringify(check));
                // Columns: the options begin where the labels do, one column per pair of the row.
                const labelColumn = legend.x - t.form.metricsLabelWidth - Theme.gap;
                compare(hide.x, labelColumn, width);
                compare(hideSeries.x, hide.x, width);
                compare(list.x, include.x, width);
                compare(legend.x, breakdown[0].x, width);
                compare(grain.x, legend.x, width);
                for (const combo of [legend, sort, grain])
                    compare(combo.width, t.form.chartFieldWidth, width);
                if (t.form.metricsPairsPerRow === 2) {
                    compare(include.y, hide.y);
                    compare(list.y, hideSeries.y);
                    verify(hideSeries.y >= bottom(hide));
                    compare(include.x, sort.x - t.form.metricsLabelWidth - Theme.gap);
                    compare(sort.y, legend.y);
                    verify(grain.y >= bottom(legend));
                } else {
                    compare(include.x, hide.x);
                    verify(hide.y < include.y && include.y < hideSeries.y && hideSeries.y < list.y);
                    verify(legend.y < sort.y && sort.y < grain.y);
                    compare(sort.x, legend.x);
                }
                // The commands: under everything, at the right, with the margin of the box.
                const generate = box(t.form, "analyticsGenerateChart");
                const cancel = box(t.form, "analyticsCancelCustomAnalysis");
                verify(generate.y >= bottom(grain), width);
                verify(cancel.x > generate.x + generate.width - 1, width);
                compare(area.x + area.width - (cancel.x + cancel.width), Theme.cardGap, width);
                compare(bottom(area) - bottom(cancel), Theme.cardGap, width);
            }
        }

        // Owner 2026-12-09 (rule 87): Esc leaves the list of situations, which stays as it was.
        function test_escape_closes_the_state_chooser() {
            const t = makeForm();
            t.model.publish(scene.lists);
            t.form.setMetricIndex(1);
            t.model.publish(scene.lists);
            waitForRendering(t.form);
            const chooser = findChild(t.form, "analyticsStateChooser");
            mouseClick(findChild(t.form, "analyticsStateChooserButton"));
            tryVerify(() => chooser.opened);
            keyClick(Qt.Key_Escape);
            tryVerify(() => !chooser.visible);
            compare(t.form.stateFilterText, "");
        }

        // External review 2026-12-28: the open list stayed where its button had been.
        function test_open_state_chooser_takes_its_place_again() {
            failOnWarning(/TypeError/);
            const chooser = findChild(makeForm().form, "analyticsStateChooser");
            chooser.open();
            tryVerify(() => chooser.opened);
            const y = chooser.y;
            // The window changes its size.
            chooser.x = -1000;
            chooser.parent.widthChanged();
            tryVerify(() => chooser.x > -1000);
            // The list itself gets wider.
            chooser.x = -1000;
            chooser.leftPadding += 4;
            tryVerify(() => chooser.x > -1000);
            compare(chooser.y, y);
            chooser.close();
        }

        // Owner 2026-12-09 (review): the three columns of the SOM/ISO calendar spread over the
        // box instead of crowding its left side.
        function test_calendar_columns_spread_over_the_box() {
            const t = makeForm();
            waitForRendering(t.form);
            const flick = box(t.form, "analyticsIsoMonthCalendarFlick");
            const month = box(t.form, "analyticsIsoMonthCalendarRow-1");
            const first = box(t.form, "analyticsIsoMonthCalendarFirstWeek-1");
            const last = box(t.form, "analyticsIsoMonthCalendarLastWeek-1");
            compare(month.x, flick.x);
            // One width, to the pixel the layout rounds.
            verify(Math.abs(first.x - month.x - (last.x - first.x)) <= 1, JSON.stringify([month.x, first.x, last.x]));
            verify(last.x - flick.x > flick.width / 2, "last column in the right half: " + JSON.stringify(last) + " in " + JSON.stringify(flick));
        }

        // P206: the bar of the calendar is on screen only while its months do not all fit.
        function test_calendar_scroll_bar_shows_only_when_needed() {
            const t = makeForm();
            const flick = findChild(t.form, "analyticsIsoMonthCalendarFlick");
            const bar = flick.ScrollBar.vertical;
            tryVerify(() => flick.contentHeight > flick.height && bar.visible);
            findChild(t.form, "analyticsIsoMonthCalendar").months = [];
            tryVerify(() => flick.contentHeight <= flick.height && !bar.visible);
        }

        // Owner 2026-12-08 (items 18, 19): the choices kept in Preferencias open the form, at
        // the period chosen for the opening; a change made here goes back, and one made in
        // Preferencias shows here.
        function test_kept_choices_open_the_form_and_follow_preferencias() {
            const model = createTemporaryObject(viewModelComponent, testCase);
            const kept = {
                "tab": 1,
                "dashboard_period": 0,
                "custom_period": 2,
                "calendar_visible": 1,
                "metric": 7,
                "grain": 2,
                "breakdown_division": 0,
                "breakdown_sector": 1,
                "breakdown_person": 0,
                "person_role": 0,
                "category_sort": 1,
                "legend": 2,
                "quick_reports": 1,
                "hide_zero_categories": 1,
                "hide_zero_series": 0,
                "include_empty_people": 0,
                "list_zero_values": 1,
                "chart_table": 1
            };
            const form = createTemporaryObject(formComponent, scene, {
                "analyticsViewModel": model,
                "width": scene.width,
                "options": kept
            });
            verify(form !== null);
            compare(form.metricIndex, 7);
            compare(form.grainIndex, 2);
            compare(form.personRoleIndex, 0);
            compare(form.categorySortIndex, 1);
            compare(form.legendModeIndex, 2);
            verify(!form.breakdownDivision && form.breakdownSector && !form.breakdownPerson);
            // "calendar_visible" keeps nothing since 2026-12-09 (the calendar is always shown and
            // the dates always open to a pick).
            verify(form.hideZeroCategories && !form.hideZeroSeries && form.listZeroValues);
            compare(findChild(form, "analyticsQuickReportsMode").currentIndex, 1);
            verify(findChild(form, "customAnalysisChart").tableVisible);
            // "Ultimos 12 meses", and no list asked for a form not yet opened.
            compare(form.periodScope, 3);
            compare(form.firstYear, 2025);
            compare(form.firstWeek, 49);
            compare(form.lastWeek, 48);
            compare(model.dimensionRequests, 0);

            const edited = [];
            form.optionEdited.connect((key, value) => edited.push(key + ":" + value));
            form.changeMetric(1);
            form.setBreakdown(true, true, false);
            findChild(form, "customAnalysisChart").tableVisible = false;
            compare(edited, ["metric:1", "breakdown_division:1", "chart_table:0"]);

            const next = Object.assign({}, kept);
            next.metric = 0;
            next.legend = 0;
            next.breakdown_division = 1;
            next.chart_table = 0;
            form.options = next;
            compare(form.metricIndex, 0);
            compare(form.legendModeIndex, 0);
            verify(!findChild(form, "customAnalysisChart").tableVisible);
            // The period is the opening one only: a later change of it moves nothing.
            next.custom_period = 3;
            form.options = Object.assign({}, next);
            compare(form.periodScope, 3);
            compare(form.firstYear, 2025);
        }

        // The lists of Preferencias > Analises are the ones of this form, in the same order: the
        // kept value is an index into them.
        function test_preferencias_lists_are_the_form_lists() {
            const t = makeForm();
            const tab = createTemporaryObject(preferencesTabComponent, scene);
            verify(tab !== null);
            const pairs = [["preferencesAnalyticsMetric", "analyticsMetric"], ["preferencesAnalyticsGrain", "analyticsGrain"], ["preferencesAnalyticsPersonRole", "analyticsPersonRole"], ["preferencesAnalyticsCategorySort", "analyticsCategorySort"], ["preferencesAnalyticsLegend", "analyticsLegendMode"]];
            for (const [preferencesName, formName] of pairs)
                compare(findChild(tab, preferencesName).model, findChild(t.form, formName).model, formName);
            compare(findChild(tab, "preferencesAnalyticsQuickReports").model, findChild(t.form, "analyticsQuickReportsMode").titles);
            const shortcuts = ["analyticsCustomLastMonth", "analyticsCustomCurrentMonthToDate", "analyticsCustomLastTwelveMonths", "analyticsCustomYearToDate"];
            compare(findChild(tab, "preferencesAnalyticsCustomPeriod").model, shortcuts.map(name => findChild(t.form, name).text));
        }

        // Without kept choices (the tests of the form alone) the form keeps its own defaults; a
        // change is still announced, and a window without Preferencias drops it.
        function test_no_kept_choices_keeps_the_defaults() {
            const t = makeForm();
            const edited = [];
            t.form.optionEdited.connect((key, value) => edited.push(key + ":" + value));
            compare(t.form.metricIndex, 1);
            compare(t.form.personRoleIndex, 2);
            compare(t.form.periodScope, 2);
            verify(t.form.breakdownDivision && !t.form.breakdownSector);
            t.form.changeMetric(3);
            compare(edited, ["metric:3"]);
        }

        // Owner 2026-12-09: shrinking a wide window to 760 px wraps the calendar, the pairs and
        // the lists instead of clipping the right edge; action buttons in a group share one width
        // and the three lists keep Theme.spacingSm between items.
        function test_narrow_window_wraps_without_overflow_and_buttons_share_width() {
            const t = makeForm(1180);
            t.model.publish(scene.lists);
            waitForRendering(t.form);
            verify(t.form.periodCalendarBeside);
            compare(t.form.metricsPairsPerRow, 2);

            const generate = findChild(t.form, "analyticsGenerateChart");
            const cancel = findChild(t.form, "analyticsCancelCustomAnalysis");
            compare(generate.width, cancel.width);
            compare(generate.width, t.form.chartCommandWidth);

            const quickMode = findChild(t.form, "analyticsQuickReportsMode");
            quickMode.currentIndex = 1;
            const quickOverdue = findChild(t.form, "analyticsQuickOverdueByArea");
            const quickWeekSector = findChild(t.form, "analyticsQuickWeekSector");
            const quickWeekPerson = findChild(t.form, "analyticsQuickWeekSectorPerson");
            tryVerify(() => quickOverdue.visible && quickWeekSector.visible && quickWeekPerson.visible && quickOverdue.width === t.form.quickReportWidth && quickWeekSector.width === t.form.quickReportWidth && quickWeekPerson.width === t.form.quickReportWidth, 5000);
            compare(quickOverdue.width, t.form.quickReportWidth);
            compare(quickWeekSector.width, t.form.quickReportWidth);
            compare(quickWeekPerson.width, t.form.quickReportWidth);
            quickMode.currentIndex = 0;

            for (const listName of ["analyticsDivisionList", "analyticsSectorList", "analyticsPeopleList"])
                compare(findChild(t.form, listName).spacing, Theme.spacingSm, listName);

            t.form.width = 760;
            tryVerify(() => !t.form.periodCalendarBeside && t.form.metricsPairsPerRow === 1 && box(t.form, "analyticsCustomChartArea").width <= t.form.width + 0.5, 5000);
            waitForRendering(t.form);
            const bounded = ["analyticsCustomPeriodArea", "analyticsIsoMonthCalendar", "analyticsCustomMetricsArea", "analyticsCustomChartArea", "analyticsGenerateChart", "analyticsCancelCustomAnalysis", "analyticsCustomQuickReportsArea", "analyticsDivisionBox", "analyticsSectorBox", "analyticsPeopleBox"];
            for (const name of bounded) {
                const rect = box(t.form, name);
                verify(rect.x >= 0 && rect.x + rect.width <= t.form.width + 0.5, name + " overflows 760 px: " + JSON.stringify(rect));
            }
            verify(box(t.form, "analyticsIsoMonthCalendar").y >= box(t.form, "analyticsCustomPeriodArea").y + box(t.form, "analyticsCustomPeriodArea").height);
            verify(box(t.form, "analyticsPeopleBox").y >= box(t.form, "analyticsSectorBox").y + box(t.form, "analyticsSectorBox").height);
        }

        // P156 (2): with the three wrappers without callers removed, the controls still update
        // grain, person role and first week of the form.
        function test_controls_update_grain_role_and_first_week() {
            const t = makeForm();
            const grain = findChild(t.form, "analyticsGrain");
            const role = findChild(t.form, "analyticsPersonRole");
            const firstWeek = findChild(t.form, "analyticsCustomFirstWeek");
            verify(grain !== null && role !== null && firstWeek !== null);

            grain.currentIndex = 2;
            grain.activated(2);
            compare(t.form.grainIndex, 2);

            role.currentIndex = 0;
            role.activated(0);
            compare(t.form.personRoleIndex, 0);

            firstWeek.value = 12;
            firstWeek.valueModified();
            compare(t.form.firstWeek, 12);
        }

        // Review 2026-12-24: a year without a week 53 takes the week back to 52, on the field and
        // in the request; the request of 2027-W53 was refused.
        function test_year_without_a_week_53_moves_the_week_to_52() {
            const t = makeForm();
            t.model.publish(scene.lists);
            for (const side of ["First", "Last"]) {
                const year = findChild(t.form, "analyticsCustom" + side + "Year");
                const week = findChild(t.form, "analyticsCustom" + side + "Week");
                const weekName = side.toLowerCase() + "Week";
                t.form[side.toLowerCase() + "Year"] = 2026;
                t.form[weekName] = 53;
                compare(week.value, 53, side);

                year.value = 2027;
                year.valueModified();
                compare(t.form[weekName], 52, side);
                compare(week.to, 52, side);
                compare(week.value, 52, side);
                compare(t.form.requestSelection()[weekName], 52, side);
            }
        }

        // Owner 2026-12-16 (P177 (5)): in the zero-values table, the text column "Serie" aligns
        // left and the numeric column "Valor" stays right-aligned.
        function test_zero_values_table_aligns_serie_left_and_valor_right() {
            const t = makeForm();
            t.form.listZeroValues = true;
            t.model.customSeries = {
                "categories": ["IEE1", "IEE3"],
                "series": [
                    {
                        "name": "Executadas",
                        "values": [0, 4],
                        "trendValues": []
                    }
                ],
                "subtitle": "",
                "qualityText": "",
                "available": true
            };
            const table = findChild(t.form, "analyticsZeroValuesTable");
            verify(table !== null);
            tryVerify(() => table.visible && findChild(table, "analyticsChartTableValue-0-0") !== null, 5000);
            compare(table.leftAlignedColumns, [0]);
            compare(findChild(table, "analyticsChartTableHeader-0").horizontalAlignment, Text.AlignLeft);
            compare(findChild(table, "analyticsChartTableValue-0-0").horizontalAlignment, Text.AlignLeft);
            compare(findChild(table, "analyticsChartTableHeader-1").horizontalAlignment, Text.AlignRight);
            compare(findChild(table, "analyticsChartTableValue-0-1").horizontalAlignment, Text.AlignRight);
        }
    }
}
