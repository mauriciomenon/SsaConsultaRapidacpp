// Qt Quick Test of the custom analysis form against a view model of plain QML data (owner
// 2026-12-08, questionnaire items 1, 2, 4, 5, 6, 8, 9 and 24; each test names the Claude
// readings and pending questions). Each test builds its own form.
import QtQuick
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

        // Item 5 (owner 2026-12-08): three boxes. Claude reading (owner questionnaire 2, block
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

        // Item 5 (B-Q3, Claude reading of owner item 4, pending owner questionnaire 2, block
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
            compare(card.emptyMessage, "Sem dados disponiveis para o periodo selecionado");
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
        // "Ano ate agora" stops clearing. Claude reading (coordinator), pending owner
        // questionnaire A-Q3: a new division clears no sector and no person; new lists without
        // them keep them checked, first and without data (the look: Claude recommendation,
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

        // Item 9 (owner 2026-12-08) and spec D 10a (Claude reading, not asked to the owner): a
        // stepped year asks for the lists once, when the steps stop, and the chart waits for them.
        function test_stepped_year_asks_the_lists_once() {
            const t = makeForm();
            t.model.publish(scene.lists);
            verify(t.form.canAnalyze);
            const year = findChild(t.form, "analyticsCustomPeriodYear");
            year.value = 2025;
            year.valueModified();
            year.value = 2024;
            year.valueModified();
            compare(t.form.periodYear, 2024);
            compare(t.model.dimensionRequests, 1);
            verify(!t.form.canAnalyze);
            tryCompare(t.model, "dimensionRequests", 2, Theme.typedPeriodListsDelayMs * 8);
            wait(Theme.typedPeriodListsDelayMs * 2);
            compare(t.model.dimensionRequests, 2);
        }

        // Item 4 (owner 2026-12-08: screen and filtered data agree). Claude reading: the card has
        // a title only with a result; the month shows only a month range.
        function test_title_and_month_follow_the_request() {
            const t = makeForm();
            t.model.publish(scene.lists);
            const card = findChild(t.form, "customAnalysisChart");
            compare(card.title, "");
            compare(card.emptyMessage, "");
            t.model.publishSeries(scene.chartModel);
            compare(card.title, t.form.chartTitle);

            const combo = findChild(t.form, "analyticsCustomMonthCombo");
            const summary = findChild(t.form, "analyticsCustomIsoRangeSummary");
            t.form.applyLastTwelveMonths();
            compare(t.form.periodMonth, 0);
            compare(combo.displayText, "-");
            compare(summary.opacity, 0);
            compare(card.title, "");
            t.form.applyLastMonth();
            compare(t.form.periodMonth, 11);
            compare(combo.displayText, "Novembro");
            compare(summary.opacity, 1);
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

        // Item 24 (owner 2026-12-08): the lists follow the states. Claude reading: when the edit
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

        // Item 6 (owner 2026-12-08): the shortcuts are a bubble of their own, in one column.
        // Claude reading (owner questionnaire 2, block E3): the period bubble is as wide as its
        // fields, the shortcuts take one width, and they stand beside it when the row holds both.
        function test_period_is_two_bubbles_that_do_not_fill_the_row() {
            for (const width of [1180, 760]) {
                const t = makeForm(width);
                waitForRendering(t.form);
                const row = box(t.form, "analyticsCustomPeriodRow");
                const area = box(t.form, "analyticsCustomPeriodArea");
                const shortcuts = box(t.form, "analyticsCustomPeriodShortcutsArea");
                compare(area.width, t.form.periodAreaWidth);
                if (width === 1180) {
                    verify(t.form.periodShortcutsBeside);
                    verify(shortcuts.x > area.x + area.width);
                    verify(shortcuts.x + shortcuts.width < row.x + row.width);
                } else if (!t.form.periodShortcutsBeside) {
                    verify(shortcuts.y >= area.y + area.height);
                }
                const names = ["analyticsCustomYearToDate", "analyticsCustomLastTwelveMonths", "analyticsCustomLastMonth", "analyticsCustomCurrentMonthToDate"];
                for (const name of names) {
                    const shortcut = box(t.form, name);
                    compare(shortcut.width, t.form.periodShortcutWidth, name);
                    compare(shortcut.x, box(t.form, names[0]).x, name);
                    verify(shortcut.x >= shortcuts.x && shortcut.x + shortcut.width <= shortcuts.x + shortcuts.width, name);
                }
                const fields = ["analyticsCustomFirstYear", "analyticsCustomLastYear", "analyticsCustomPeriodYear", "analyticsCustomFirstWeek", "analyticsCustomLastWeek"];
                for (const name of fields) {
                    compare(box(t.form, name).width, t.form.periodFieldWidth, name);
                    verify(box(t.form, name).x + box(t.form, name).width <= area.x + area.width, name);
                }
                compare(box(t.form, "analyticsCustomLastYear").x, box(t.form, "analyticsCustomPeriodYear").x);
                compare(box(t.form, "analyticsCustomLastWeek").x, box(t.form, "analyticsCustomPeriodYear").x);
                compare(box(t.form, "analyticsCustomPreviousMonth").x, box(t.form, "analyticsCustomFirstYear").x);
                const calendar = box(t.form, "analyticsCustomCalendarToggle");
                verify(calendar.x + calendar.width <= area.x + area.width);
                const previous = findChild(t.form, "analyticsCustomPreviousMonth");
                compare(previous.symbol, "chevron-left");
                compare(findChild(t.form, "analyticsCustomNextMonth").symbol, "chevron-right");
                compare(findChild(t.form, "analyticsStateChooserButton").symbol, "more");
                // The metrics fields keep one width; a row of controls does not fill its cell.
                for (const name of ["analyticsBreakdownBoxes", "analyticsStateFilterRow", "analyticsCustomWarningField"])
                    compare(box(t.form, name).width, t.form.metricsFieldWidth, name);
            }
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
            verify(form.isoCalendarVisible && form.hideZeroCategories && !form.hideZeroSeries && form.listZeroValues);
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
    }
}
