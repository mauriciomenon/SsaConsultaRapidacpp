// Report panel tab: period and warning window controls above the fixed set of report charts
// (executed, registered, pending, deadline and issued SSAs).
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

Item {
    id: root
    objectName: "analyticsDashboard"

    required property var analyticsViewModel
    // The choices kept in Preferencias (AnalyticsWindow.qml); this tab reads the period at opening.
    property var options: ({})

    // Chart grid switches from 1 to 2 columns at or above this flickable width.
    readonly property int twoColumnChartMinWidth: 1080
    // ISO week controls sit in one row at or above this tab width, and wrap into two rows below it.
    readonly property int isoControlsSingleRowMinWidth: 1200
    readonly property int isoControlsWideColumns: 12
    readonly property int isoControlsNarrowColumns: 6
    readonly property int yearFieldWidth: 88
    readonly property int warningFieldWidth: 100
    // Owner rule 38: a fixed width never cuts the text.
    readonly property int saveWarningButtonWidth: 120
    readonly property int refreshButtonWidth: 126

    readonly property var initialPeriod: analyticsViewModel.currentMonthSelection()
    property int reportFirstYear: initialPeriod.firstYear
    property int reportFirstWeek: initialPeriod.firstWeek
    property int reportLastYear: initialPeriod.lastYear
    property int reportLastWeek: initialPeriod.lastWeek
    property int periodYear: initialPeriod.year
    property int periodMonth: initialPeriod.month
    property int periodScope: 0
    property alias warningText: warningField.text
    readonly property var monthNames: [qsTr("Janeiro"), qsTr("Fevereiro"), qsTr("Março"), qsTr("Abril"), qsTr("Maio"), qsTr("Junho"), qsTr("Julho"), qsTr("Agosto"), qsTr("Setembro"), qsTr("Outubro"), qsTr("Novembro"), qsTr("Dezembro")]
    readonly property var monthModel: root.periodScope === 1 ? [qsTr("Todos")] : root.monthNames
    readonly property int monthComboIndex: root.periodScope === 1 ? 0 : root.periodMonth - 1
    property var lastCompletePeriod: analyticsViewModel.currentMonthSelection()
    readonly property bool canNavigateNextMonth: root.periodScope === 0 && periodYear * 12 + periodMonth < lastCompletePeriod.year * 12 + lastCompletePeriod.month

    // Lot F (cleanup asked by the owner 2026-12-01, "faxina"); grouping by subject proposed by a
    // design review, not asked to the owner: the charts come in subject groups, same
    // order as before.
    readonly property var chartSections: [qsTr("Executadas"), qsTr("Cadastradas"), qsTr("Pendentes"), qsTr("Emitidas")]
    readonly property var chartDefinitions: [
        {
            "key": "executedBySector",
            "section": 0,
            "title": qsTr("SSAs executadas no período"),
            "chartType": "stackedBar"
        },
        {
            "key": "executedMonthly",
            "section": 0,
            "title": qsTr("Histórico de executadas"),
            "chartType": "bar"
        },
        {
            "key": "registeredBySector",
            "section": 1,
            "title": qsTr("SSAs cadastradas no período"),
            "chartType": "bar"
        },
        {
            "key": "registeredMonthly",
            "section": 1,
            "title": qsTr("Histórico de cadastradas"),
            "chartType": "bar"
        },
        {
            "key": "partialAttentionBySector",
            "section": 2,
            "title": qsTr("Pendentes com atenção parcial"),
            "chartType": "stackedBar"
        },
        {
            "key": "spgBySector",
            "section": 2,
            "title": qsTr("Estoque SPG"),
            "chartType": "stackedBar"
        },
        {
            "key": "apgBySector",
            "section": 2,
            "title": qsTr("Estoque APG"),
            "chartType": "stackedBar"
        },
        {
            "key": "aplBySector",
            "section": 2,
            "title": qsTr("Estoque APL"),
            "chartType": "stackedBar"
        },
        {
            "key": "pendingBySector",
            "section": 2,
            "title": qsTr("Total pendente"),
            "chartType": "bar"
        },
        {
            "key": "pendingMonthly",
            "section": 2,
            "title": qsTr("Histórico pendente"),
            "chartType": "bar"
        },
        {
            "key": "pendingDeadlinePercentage",
            "section": 2,
            "title": qsTr("Prazo das pendentes (percentual)"),
            "chartType": "percentStackedBar"
        },
        {
            "key": "pendingDeadlineQuantity",
            "section": 2,
            "title": qsTr("Prazo das pendentes (quantidade)"),
            "chartType": "stackedBar"
        },
        {
            "key": "issuedByDivision",
            "section": 3,
            "title": qsTr("SSAs emitidas"),
            "chartType": "bar"
        },
        {
            "key": "issuedMonthly",
            "section": 3,
            "title": qsTr("Histórico de emitidas"),
            "chartType": "bar"
        }
    ]
    readonly property int chartCount: chartDefinitions.length
    readonly property int columnCount: dashboardFlick.width >= root.twoColumnChartMinWidth ? 2 : 1
    readonly property int controlColumnCount: dashboardIsoControls.columns
    readonly property real compactControlScale: root.width < Theme.analyticsCompactWidth ? Theme.analyticsCompactScale : 1.0
    readonly property int compactControlSpacing: root.width < Theme.analyticsCompactWidth ? Theme.analyticsCompactSpacing : Theme.gap
    readonly property real scrollPosition: dashboardFlick.contentY
    property bool waitingForWarningLoad: false
    property bool dashboardRefreshQueued: false
    property bool reloadPending: false

    function warningValue() {
        if (warningField.text.trim().length === 0)
            return undefined;
        const value = Number(warningField.text);
        return Number.isInteger(value) && value >= 0 && value <= root.analyticsViewModel.maxWarningWindowDays ? value : undefined;
    }

    function dashboardSelection() {
        const selection = {
            "reportFirstYear": root.reportFirstYear,
            "reportFirstWeek": root.reportFirstWeek,
            "reportLastYear": root.reportLastYear,
            "reportLastWeek": root.reportLastWeek
        };
        const warning = root.warningValue();
        if (warning !== undefined)
            selection.warningWindowDays = warning;
        return selection;
    }

    function refreshDashboard() {
        return root.analyticsViewModel.requestDashboard(root.dashboardSelection());
    }

    function setPeriod(period, scope) {
        root.periodScope = scope === undefined ? 0 : scope;
        root.periodYear = period.year;
        root.periodMonth = period.month;
        root.reportFirstYear = period.firstYear;
        root.reportFirstWeek = period.firstWeek;
        root.reportLastYear = period.lastYear;
        root.reportLastWeek = period.lastWeek;
    }

    function applyPeriod(period, scope) {
        root.setPeriod(period, scope);
        root.queueDashboardRefresh();
    }

    // Owner 2026-12-08 (item 18): the period at opening is the shortcut chosen in Preferencias
    // (0, the last complete civil month, is the one above).
    function setOpeningPeriod() {
        if (root.options.dashboard_period === 1)
            root.setPeriod(root.analyticsViewModel.yearToDateSelection(), 1);
        else if (root.options.dashboard_period === 2)
            root.setPeriod(root.analyticsViewModel.currentIsoMonthSelection(), 2);
    }

    function applyCalendarMonth(year, month) {
        if (year * 12 + month > root.lastCompletePeriod.year * 12 + root.lastCompletePeriod.month) {
            root.applyPeriod(root.lastCompletePeriod, 0);
            return;
        }
        root.applyPeriod(root.analyticsViewModel.calendarMonthSelection(year, month), 0);
    }

    function previousMonth() {
        const previous = new Date(root.periodYear, root.periodMonth - 2, 1);
        root.applyCalendarMonth(previous.getFullYear(), previous.getMonth() + 1);
    }

    function nextMonth() {
        if (!root.canNavigateNextMonth)
            return;
        const next = new Date(root.periodYear, root.periodMonth, 1);
        root.applyCalendarMonth(next.getFullYear(), next.getMonth() + 1);
    }

    function useCurrentMonth() {
        root.applyPeriod(root.analyticsViewModel.currentMonthSelection(), 0);
    }

    function applyYearToDate() {
        root.applyPeriod(root.analyticsViewModel.yearToDateSelection(), 1);
    }

    function applyIsoMonth() {
        root.applyPeriod(root.analyticsViewModel.currentIsoMonthSelection(), 2);
    }

    function queueDashboardRefresh() {
        if (root.dashboardRefreshQueued)
            return;
        root.dashboardRefreshQueued = true;
        Qt.callLater(function () {
            root.dashboardRefreshQueued = false;
            root.refreshDashboard();
        });
    }

    function saveWarning() {
        const value = root.warningValue();
        if (value === undefined)
            return false;
        return root.analyticsViewModel.saveWarningWindowDays(value);
    }

    function setWarningText(value) {
        warningField.text = String(value);
    }

    function chartModel(key) {
        const dashboard = root.analyticsViewModel.dashboard;
        return dashboard && dashboard[key] ? dashboard[key] : ({});
    }

    function scrollToBottom() {
        dashboardFlick.contentY = Math.max(0, dashboardFlick.contentHeight - dashboardFlick.height);
    }

    // Loads the warning window first when it is unknown (startup, database switch).
    function reload() {
        root.reloadPending = false;
        const value = root.analyticsViewModel.warningWindowDays;
        if (value === undefined || value === null) {
            root.waitingForWarningLoad = true;
            root.analyticsViewModel.loadWarningWindowDays();
        } else {
            warningField.text = String(value);
            root.queueDashboardRefresh();
        }
    }

    Component.onCompleted: {
        root.setOpeningPeriod();
        root.reload();
    }

    Connections {
        target: root.analyticsViewModel

        // A cancel during the first warning-window load never finishes it: stop waiting so a
        // later save refreshes the charts, and reload them on the next open.
        function onCanceled() {
            if (!root.waitingForWarningLoad)
                return;
            root.waitingForWarningLoad = false;
            root.reloadPending = true;
        }

        // An import cleared the charts; a closed window reloads them when it opens again.
        function onInvalidated() {
            if (root.Window.window !== null && root.Window.window.visible)
                root.reload();
            else
                root.reloadPending = true;
        }

        function onWarningWindowDaysChanged() {
            const value = root.analyticsViewModel.warningWindowDays;
            warningField.text = value === undefined || value === null ? "" : String(value);
            if (!root.waitingForWarningLoad)
                root.queueDashboardRefresh();
        }

        function onWarningWindowLoadFinished(successful) {
            if (!root.waitingForWarningLoad)
                return;
            root.waitingForWarningLoad = false;
            const value = root.analyticsViewModel.warningWindowDays;
            warningField.text = value === undefined || value === null ? "" : String(value);
            root.queueDashboardRefresh();
        }
    }

    Flickable {
        id: dashboardFlick

        anchors.fill: parent
        contentWidth: width
        contentHeight: dashboardColumn.implicitHeight
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        ScrollBar.vertical: ScrollBar {}

        ColumnLayout {
            id: dashboardColumn

            width: dashboardFlick.width
            spacing: Theme.cardGap

            Rectangle {
                Layout.fillWidth: true
                Layout.margins: Theme.gap
                Layout.bottomMargin: 0
                Layout.preferredHeight: dashboardControls.implicitHeight + Theme.cardGap * 2
                color: Theme.panel
                border.color: Theme.border
                radius: Theme.radius

                ColumnLayout {
                    id: dashboardControls

                    anchors.fill: parent
                    anchors.margins: Theme.cardGap
                    spacing: Theme.gap

                    Flickable {
                        id: dashboardPeriodControls

                        objectName: "analyticsDashboardPeriodControls"
                        Layout.fillWidth: true
                        Layout.preferredHeight: dashboardPeriodRow.implicitHeight + (contentWidth > width ? dashboardPeriodScrollbar.implicitHeight : 0)
                        contentWidth: Math.max(width, dashboardPeriodRow.implicitWidth)
                        contentHeight: dashboardPeriodRow.implicitHeight
                        boundsBehavior: Flickable.StopAtBounds
                        clip: true
                        ScrollBar.horizontal: ScrollBar {
                            id: dashboardPeriodScrollbar

                            policy: dashboardPeriodControls.contentWidth > dashboardPeriodControls.width ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff
                        }

                        RowLayout {
                            id: dashboardPeriodRow

                            width: implicitWidth
                            height: implicitHeight
                            spacing: root.compactControlSpacing

                            // Lot F: the names say which calendar each control uses.
                            Label {
                                text: qsTr("Mês civil")
                                color: Theme.text
                            }
                            // Owner 2026-12-08 (questionnaire item 15; F3 D09): the arrows
                            // are icons, as in the custom analysis.
                            IconButton {
                                objectName: "analyticsDashboardPreviousMonth"
                                hint: qsTr("Mês anterior")
                                symbol: "chevron-left"
                                onClicked: root.previousMonth()
                            }
                            AppComboBox {
                                Layout.preferredWidth: 150 * root.compactControlScale
                                model: root.monthModel
                                currentIndex: root.monthComboIndex
                                enabled: root.periodScope !== 1
                                onActivated: {
                                    root.applyCalendarMonth(root.periodYear, currentIndex + 1);
                                    // A later month is clamped: show the month actually applied.
                                    currentIndex = Qt.binding(() => root.monthComboIndex);
                                }
                            }
                            AppSpinBox {
                                objectName: "analyticsDashboardPeriodYear"
                                Layout.preferredWidth: root.yearFieldWidth * root.compactControlScale
                                from: 2000
                                to: 2200
                                // P120: a year has no thousands separator ("2026", not "2.026").
                                locale: Qt.locale("C")
                                modelValue: root.periodYear
                                editable: true
                                onValueModified: root.applyCalendarMonth(value, root.periodMonth)
                            }
                            IconButton {
                                objectName: "analyticsDashboardNextMonth"
                                hint: qsTr("Próximo mês")
                                symbol: "chevron-right"
                                enabled: root.canNavigateNextMonth
                                onClicked: root.nextMonth()
                            }
                            ActionButton {
                                Layout.preferredWidth: Math.max(implicitWidth, 160 * root.compactControlScale)
                                text: qsTr("Último mês civil completo")
                                onClicked: root.useCurrentMonth()
                            }
                            ActionButton {
                                objectName: "analyticsDashboardYearToDate"
                                Layout.preferredWidth: Math.max(implicitWidth, 140 * root.compactControlScale)
                                text: qsTr("Ano até agora")
                                onClicked: root.applyYearToDate()
                            }
                            ActionButton {
                                objectName: "analyticsDashboardIsoMonth"
                                Layout.preferredWidth: Math.max(implicitWidth, 160 * root.compactControlScale)
                                text: qsTr("Último mês ISO completo")
                                onClicked: root.applyIsoMonth()
                            }
                        }
                    }

                    GridLayout {
                        id: dashboardIsoControls

                        Layout.fillWidth: true
                        columns: root.width >= root.isoControlsSingleRowMinWidth ? root.isoControlsWideColumns : root.isoControlsNarrowColumns
                        columnSpacing: Theme.gap
                        rowSpacing: Theme.gap

                        Label {
                            text: qsTr("Ano inicial")
                            color: Theme.text
                        }
                        AppSpinBox {
                            objectName: "analyticsDashboardFirstYear"
                            Layout.preferredWidth: root.yearFieldWidth
                            from: 2000
                            to: 2200
                            locale: Qt.locale("C")
                            modelValue: root.reportFirstYear
                            editable: true
                            onValueModified: {
                                root.reportFirstYear = value;
                                // Not every year has a week 53.
                                root.reportFirstWeek = Math.min(root.reportFirstWeek, root.analyticsViewModel.isoWeeksInYear(value));
                                root.periodScope = 0;
                                root.queueDashboardRefresh();
                            }
                        }
                        Label {
                            text: qsTr("Semana inicial")
                            color: Theme.text
                        }
                        AppSpinBox {
                            objectName: "analyticsDashboardFirstWeek"
                            from: 1
                            to: root.analyticsViewModel.isoWeeksInYear(root.reportFirstYear)
                            modelValue: root.reportFirstWeek
                            editable: true
                            onValueModified: {
                                root.reportFirstWeek = value;
                                root.periodScope = 0;
                                root.queueDashboardRefresh();
                            }
                        }
                        Label {
                            text: qsTr("Ano final")
                            color: Theme.text
                        }
                        AppSpinBox {
                            objectName: "analyticsDashboardLastYear"
                            Layout.preferredWidth: root.yearFieldWidth
                            from: 2000
                            to: 2200
                            locale: Qt.locale("C")
                            modelValue: root.reportLastYear
                            editable: true
                            onValueModified: {
                                root.reportLastYear = value;
                                root.reportLastWeek = Math.min(root.reportLastWeek, root.analyticsViewModel.isoWeeksInYear(value));
                                root.periodScope = 0;
                                root.queueDashboardRefresh();
                            }
                        }
                        Label {
                            text: qsTr("Semana final")
                            color: Theme.text
                        }
                        AppSpinBox {
                            objectName: "analyticsDashboardLastWeek"
                            from: 1
                            to: root.analyticsViewModel.isoWeeksInYear(root.reportLastYear)
                            modelValue: root.reportLastWeek
                            editable: true
                            onValueModified: {
                                root.reportLastWeek = value;
                                root.periodScope = 0;
                                root.queueDashboardRefresh();
                            }
                        }
                        Label {
                            text: qsTr("Janela de alerta em dias")
                            color: Theme.text
                        }
                        AppTextField {
                            id: warningField

                            objectName: "analyticsDashboardWarningField"
                            Layout.preferredWidth: root.warningFieldWidth
                            placeholderText: qsTr("Sem valor")
                            validator: IntValidator {
                                bottom: 0
                                top: root.analyticsViewModel.maxWarningWindowDays
                            }
                            inputMethodHints: Qt.ImhDigitsOnly
                            Accessible.name: qsTr("Janela de alerta em dias")
                        }
                        ActionButton {
                            text: qsTr("Salvar alerta")
                            Layout.preferredWidth: Math.max(root.saveWarningButtonWidth, implicitWidth)
                            enabled: root.warningValue() !== undefined && !root.analyticsViewModel.loading
                            onClicked: root.saveWarning()
                        }
                        ActionButton {
                            objectName: "analyticsDashboardRefresh"
                            Layout.preferredWidth: Math.max(root.refreshButtonWidth, implicitWidth)
                            text: qsTr("Atualizar painel")
                            enabled: !root.analyticsViewModel.loading
                            onClicked: root.refreshDashboard()
                        }
                    }
                }
            }

            Label {
                Layout.fillWidth: true
                Layout.leftMargin: Theme.gap
                Layout.rightMargin: Theme.gap
                visible: warningField.text.trim().length === 0
                text: qsTr("Configure a janela de alerta para habilitar os dois gráficos de prazo.")
                color: Theme.mutedText
                wrapMode: Text.Wrap
            }

            ColumnLayout {
                id: dashboardSections

                Layout.fillWidth: true
                Layout.leftMargin: Theme.gap
                Layout.rightMargin: Theme.gap
                Layout.bottomMargin: Theme.gap
                spacing: Theme.cardGap

                Repeater {
                    model: root.chartSections

                    ColumnLayout {
                        id: sectionBlock

                        required property int index
                        required property string modelData

                        Layout.fillWidth: true
                        spacing: Theme.gap

                        Label {
                            objectName: "analyticsDashboardSection-" + sectionBlock.index
                            Layout.fillWidth: true
                            Layout.topMargin: sectionBlock.index > 0 ? Theme.gap : 0
                            text: sectionBlock.modelData
                            color: Theme.text
                            font.bold: true
                            font.pixelSize: Theme.fontSizeBody + 1
                        }

                        GridLayout {
                            Layout.fillWidth: true
                            columns: root.columnCount
                            columnSpacing: Theme.cardGap
                            rowSpacing: Theme.cardGap

                            Repeater {
                                model: root.chartDefinitions.filter(definition => definition.section === sectionBlock.index)

                                AnalyticsChartCard {
                                    required property var modelData

                                    Layout.fillWidth: true
                                    Layout.alignment: Qt.AlignTop
                                    Layout.preferredHeight: preferredCardHeight
                                    objectName: "analyticsChartCard-" + modelData.key
                                    title: modelData.title
                                    chartType: modelData.chartType
                                    chartModel: root.chartModel(modelData.key)
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
