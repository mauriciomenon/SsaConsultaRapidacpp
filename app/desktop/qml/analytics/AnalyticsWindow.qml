// Analytics window: tabs for the report panel and the custom analysis, with the loading
// indicator, cancel button and error message. Its choices are kept in Preferencias.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import SsaConsultaRapida

ApplicationWindow {
    id: root
    objectName: "analyticsWindow"

    required property var analyticsViewModel
    // Owner 2026-12-08 (items 18, 19): the choices kept in Preferencias (UiSettingsViewModel). The
    // tests of the window alone give none, and the window keeps its own defaults.
    property var ui: null
    readonly property var options: root.ui === null ? ({}) : root.ui.analyticsOptions

    function editOption(key, value) {
        if (root.ui !== null)
            root.ui.setAnalyticsOption(key, value);
    }

    Component.onCompleted: {
        if (root.options.tab !== undefined)
            analyticsTabs.currentIndex = root.options.tab;
    }

    title: qsTr("Análises de SSA")
    width: Math.min(1180, Screen.desktopAvailableWidth)
    height: Math.min(760, Screen.desktopAvailableHeight)
    minimumWidth: Math.min(760, Screen.desktopAvailableWidth)
    minimumHeight: Math.min(600, Screen.desktopAvailableHeight)
    visible: false
    // Not a transient of the main window: the main window must come in front of it and stay usable.
    transientParent: null
    color: Theme.window
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontSizeBody // the texts with no size of their own

    palette.toolTipBase: Theme.panelRaised
    palette.toolTipText: Theme.text

    // The window lives for the whole session; a month can turn while it is open, so the last
    // complete month is read again each time it is shown or activated. The custom form reads the
    // running month when a month box changes (2026-12-09: "Mes inicial" / "Mes final" in place
    // of the month arrows), so it keeps no copy.
    function refreshCurrentPeriods() {
        dashboard.lastCompletePeriod = root.analyticsViewModel.currentMonthSelection();
    }

    function open() {
        root.refreshCurrentPeriods();
        root.show();
        root.raise();
        root.requestActivate();
        if (dashboard.reloadPending)
            dashboard.reload();
        custom.ensureDimensions();
    }

    function selectTab(index) {
        if (index >= 0 && index < analyticsTabs.count)
            analyticsTabs.currentIndex = index;
    }

    onActiveChanged: {
        if (root.active)
            root.refreshCurrentPeriods();
    }

    // Closing cancels what is still loading; the next open asks for it again.
    onClosing: {
        if (root.analyticsViewModel.dashboardLoading())
            dashboard.reloadPending = true;
        if (root.analyticsViewModel.dimensionValuesLoading())
            custom.initialDimensionsRequested = false;
        root.analyticsViewModel.cancel();
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.gap
        spacing: Theme.gap

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.gap

            // The tabs of the search and of the details (owner 2026-12-08, item 10); with no close
            // mark (assumed reading).
            BrowserTabBar {
                id: analyticsTabs

                objectName: "analyticsTabs"
                Layout.fillWidth: true
                Layout.preferredHeight: Theme.controlHeight
                titles: [qsTr("Painel do relatório"), qsTr("Análise customizada")]
                tabObjectNames: ["analyticsDashboardTab", "analyticsCustomTab"]
                onCurrentIndexChanged: root.editOption("tab", currentIndex)
            }

            SlowLoadingTimer {
                id: slowTimer

                running: root.analyticsViewModel.loading
            }

            BusyIndicator {
                objectName: "analyticsBusy"
                running: root.analyticsViewModel.loading && slowTimer.elapsed
                visible: running
                implicitWidth: Theme.controlHeight
                implicitHeight: Theme.controlHeight
                Accessible.name: qsTr("Carregando análises")
            }

            ActionButton {
                text: qsTr("Cancelar")
                visible: root.analyticsViewModel.loading
                enabled: root.analyticsViewModel.loading
                danger: true
                onClicked: root.analyticsViewModel.cancel()
            }
        }

        Label {
            objectName: "analyticsErrorMessage"
            Layout.fillWidth: true
            visible: root.analyticsViewModel.errorMessage.length > 0
            text: root.analyticsViewModel.errorMessage
            textFormat: Text.PlainText
            color: Theme.dangerStrong
            wrapMode: Text.Wrap
            Accessible.name: qsTr("Falha na análise: ") + text
        }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: analyticsTabs.currentIndex

            AnalyticsDashboard {
                id: dashboard

                analyticsViewModel: root.analyticsViewModel
                options: root.options
            }

            AnalyticsCustomAnalysis {
                id: custom

                analyticsViewModel: root.analyticsViewModel
                options: root.options
                active: analyticsTabs.currentIndex === 1
                onOptionEdited: (key, value) => root.editOption(key, value)
            }
        }
    }
}
