// Main window: menu bar, search tabs, search bar with pager, SSA table, details and filter panes
// and status bar; it also opens the dialogs and secondary windows.
// Behavior contract: docs/contracts/gui-behavior.md.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import SsaConsultaRapida

ApplicationWindow {
    id: root
    required property var mainViewModel
    property var smokeController: null
    property string buildCompiler: "Compilador desconhecido"
    property string buildInformation: ""
    property string helpText: ""
    property url logFileUrl
    property var vm: mainViewModel
    // P126: the SAM tabs, only in builds with Qt WebEngine; loaded on the first SAM tab.
    readonly property var samArea: samAreaLoader.item
    readonly property bool samShown: root.samArea !== null && root.samArea.currentIndex >= 0
    // The details panel is destroyed while hidden: the collapsed relations of the session live here.
    property bool detailsRelationsCollapsed: !root.vm.ui.detailsRelationsShown
    readonly property int bottomSplitHandleHeight: 9
    // Width of the SAM column, saved (owner 2026-12-08, item 17): a drag or Preferencias sets
    // it; zero keeps the default 50/50 split (Claude recommendation, no owner answer on it).
    readonly property int samColumnPercent: root.vm.ui.samColumnPercent
    // The share of the split the SAM column takes: the saved whole percent, or the exact share a
    // drag of its handle left (saved rounded), so the column does not jump on the release.
    property real samColumnShare: root.vm.ui.samColumnPercent / 100
    property real samColumnDragStartWidth: 0
    // Width of the details when a handle beside them was pressed: only a drag saves a width
    // (RECOVERY_BACKLOG.md P148 (o3)).
    property real detailsDragStartWidth: 0
    readonly property var tabs: root.vm.tabs
    readonly property var activeBrowse: root.tabs.activeBrowse
    readonly property bool liveActive: !root.tabs.frozenActive
    property bool shutdownCloseAccepted: false
    // Owner 2026-12-03/04: the split of the work area (tests/smoke/LayoutLab.qml). Where the
    // details, the filters and the stage indicators go in each split: "band" under the table,
    // "side" in the column at the right, "none" not shown. A new split is one line here, one
    // value in ports::kMainLayoutValues and one entry in the Exibir menu.
    readonly property var splitPlaces: ({
            "today": {
                "details": "band",
                "filters": "band",
                "indicators": "none"
            },
            "a": {
                "details": "band",
                "filters": "band",
                "indicators": "band"
            },
            "b": {
                "details": "side",
                "filters": "band",
                "indicators": "side"
            },
            "b2": {
                "details": "side",
                "filters": "side",
                "indicators": "band"
            }
        })
    readonly property var places: root.splitPlaces[root.vm.ui.mainLayout]
    readonly property bool detailsAtSide: root.places.details === "side"
    readonly property bool detailsInBand: root.vm.ui.detailsVisible && !root.detailsAtSide
    // The column at the right holds the details; without them (hidden, or a SAM page in front)
    // the blocks of the column go back under the table.
    readonly property bool sideShown: root.detailsAtSide && root.vm.ui.detailsVisible && !root.samShown
    // The filters entry of the Exibir menu; the SAM column takes the place of the filters.
    readonly property bool filtersShown: root.vm.ui.filtersVisible && !root.samShown
    readonly property bool filtersAtSide: root.filtersShown && root.sideShown && root.places.filters === "side"
    readonly property bool filtersInBand: root.filtersShown && !root.filtersAtSide
    // The indicators show and count with the filters, for the live search only.
    readonly property bool indicatorsShown: root.liveActive && root.places.indicators !== "none" && root.filtersShown
    readonly property bool indicatorsAtSide: root.sideShown && root.places.indicators === "side"
    // Nothing to draw (no database) takes no room.
    readonly property bool indicatorsDrawn: root.indicatorsShown && (root.vm.stageIndicators.indicators.length > 0 || root.vm.stageIndicators.error.length > 0)
    readonly property bool indicatorsInBand: root.indicatorsDrawn && !root.indicatorsAtSide
    // The column of the band beside (or instead of) the details.
    readonly property bool bandColumnShown: root.filtersInBand || root.indicatorsInBand
    readonly property int filterPanelMinimumWidth: 520
    // With the details in the band, a height left by a drag (bottom_pane_height) replaces the
    // share of the window; the split view bounds it so the table keeps its minimum and the saved
    // value does not change. Without them the band follows the window, or is as tall as the
    // indicators when they are alone in it, and a drag is not saved. The filters alone take one
    // row of the table more (owner 2026-12-04).
    readonly property int bottomPaneHeight: !root.detailsAtSide ? (root.vm.ui.bottomPaneHeight > 0 ? root.vm.ui.bottomPaneHeight : root.vm.ui.mainLayout === "today" ? Theme.bottomPaneHeight(height) : Theme.bottomPaneCompactHeight(height)) : root.filtersInBand && root.indicatorsInBand ? Theme.bottomPaneCompactHeight(height) : root.filtersInBand ? Theme.filterBandHeight(height) + mainSsaTableView.rowHeight : mainIndicatorsBlock.implicitHeight
    property real bottomPaneDragStartHeight: 0
    readonly property int paneMinimumHeight: height <= 820 ? 200 : 280
    readonly property int bottomPaneMinimumHeight: !root.detailsAtSide ? (root.vm.ui.mainLayout === "today" ? root.paneMinimumHeight : Theme.bottomPaneCompactMinHeight) : root.filtersInBand ? Theme.filterBandMinHeight : mainIndicatorsBlock.implicitHeight
    // Switching or setting up the database relaunches the app, which would cancel these.
    readonly property bool dataOperationRunning: root.vm.actions.workflows.running || root.vm.actions.exports.running
    readonly property int forceShutdownDialogWidth: 500
    readonly property int forceShutdownPadding: 20
    // Owner rule 38: a fixed width never cuts the text.
    readonly property int forceShutdownContinueWidth: 180

    width: 1580
    height: 940
    minimumWidth: 1180
    minimumHeight: 760
    visible: true
    title: "Consulta Rapida de SSAs v" + (Qt.application.version.length > 0 ? Qt.application.version : "0.0.0") + " - " + root.vm.actions.currentWeek.value
    color: Theme.window
    font.family: Theme.fontFamily

    onClosing: function (close) {
        // P49: after the shutdown drain the process must end. Qt.quit() asks every window that
        // was ever shown to close and is cancelled when one refuses (the import report only
        // hides), leaving a windowless process; Qt.exit() cannot be refused.
        if (root.shutdownCloseAccepted || root.vm.shutdownReady) {
            Qt.callLater(Qt.exit, 0);
            return;
        }
        close.accepted = false;
        if (!root.vm.shutdownInProgress)
            root.vm.requestShutdown();
        else if (root.vm.forceCloseAvailable)
            forceShutdownDialog.open();
    }

    palette.toolTipBase: Theme.panelRaised
    palette.toolTipText: Theme.text

    background: Rectangle {
        color: Theme.window
    }

    // Checkable menu entry whose label lines up with the entries around it: the box sits at the
    // right. The box of the style pushed only this label to the right and barely showed. Drawn
    // with the menu palette, the colors the other entries use.
    component CheckMenuItem: MenuItem {
        id: checkItem
        readonly property int checkMenuBoxSize: 14
        readonly property color ink: checkItem.highlighted ? checkItem.palette.highlightedText : checkItem.palette.text

        checkable: true

        contentItem: Text {
            rightPadding: checkItem.indicator.width + checkItem.spacing
            text: checkItem.text
            textFormat: Text.PlainText
            font: checkItem.font
            color: checkItem.ink
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }

        // Same shape as AppCheckBox, at the size of the style's box.
        indicator: Rectangle {
            objectName: "checkMenuItemBox"
            x: checkItem.width - width - checkItem.rightPadding
            y: Math.round((checkItem.height - height) / 2)
            width: checkItem.checkMenuBoxSize
            height: checkItem.checkMenuBoxSize
            radius: Theme.radius
            color: "transparent"
            border.color: checkItem.ink

            Rectangle {
                visible: checkItem.checked
                anchors.centerIn: parent
                width: Theme.checkBoxMarkSize
                height: Theme.checkBoxMarkSize
                radius: 2
                color: checkItem.ink
            }
        }
    }

    // Owner 2026-12-17 (items a, e): confirmation dialog for slow maintenance and full reimport
    // workflows. Width (500 px) follows forceShutdownDialog (Claude choice, not asked to the owner).
    component WorkflowConfirmDialog: Dialog {
        id: confirmDialog
        required property string titleText
        required property string messageText
        required property string acceptText
        property string acceptObjectName: ""
        property string cancelObjectName: ""
        readonly property int preferredWidth: 500
        readonly property int borderWidth: 1

        parent: Overlay.overlay
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        width: Overlay.overlay !== null ? Math.min(confirmDialog.preferredWidth, Overlay.overlay.width - Theme.popupMargin * 2) : confirmDialog.preferredWidth
        padding: Theme.cardPadding

        background: Rectangle {
            color: Theme.panelRaised
            border.color: Theme.border
            border.width: confirmDialog.borderWidth
            radius: Theme.radius
        }

        contentItem: ColumnLayout {
            spacing: Theme.cardGap

            Label {
                Layout.fillWidth: true
                text: confirmDialog.titleText
                textFormat: Text.PlainText
                color: Theme.text
                font.bold: true
                font.pixelSize: Theme.fontSizeTitle
                wrapMode: Text.WordWrap
            }

            Label {
                Layout.fillWidth: true
                text: confirmDialog.messageText
                textFormat: Text.PlainText
                color: Theme.text
                font.pixelSize: Theme.fontSizeBody
                wrapMode: Text.WordWrap
            }

            RowLayout {
                Layout.alignment: Qt.AlignRight
                spacing: Theme.gap

                ActionButton {
                    objectName: confirmDialog.cancelObjectName
                    text: "Cancelar"
                    secondary: true
                    onClicked: confirmDialog.reject()
                }

                ActionButton {
                    objectName: confirmDialog.acceptObjectName
                    text: confirmDialog.acceptText
                    onClicked: confirmDialog.accept()
                }
            }
        }
    }

    menuBar: MenuBar {
        // Owner 2026-12-03 (A05): an entry of its own, without a menu, that opens the dialog.
        // shortcut: the menu bar is native only on macOS (Qt 6.8+), where an entry without a
        // menu is not documented; check it there when the macOS package is built again.
        // Owner 2026-12-09: added in code after the menus. Declared as a child, MenuBar
        // logged "cannot insert menu: menu is null" (Qt 6.12 contentData_append) and added it
        // anyway; insertItem adds it the same way without that path.
        property MenuBarItem preferencesEntry: MenuBarItem {
            objectName: "openPreferencesMenuItem"
            text: "Preferências"
            onTriggered: root.openPreferences()
        }

        // Owner 2026-12-10: left of Ajuda, the last menu ("corrija deixando na esquerda de
        // ajuda").
        Component.onCompleted: insertItem(count - 1, preferencesEntry)

        AppMenu {
            title: "Arquivo"

            MenuItem {
                text: "Carregar dados"
                enabled: !root.activeBrowse.status.loading
                onTriggered: root.activeBrowse.reload()
            }
            MenuItem {
                objectName: "configureDataMenuItem"
                text: "Configurar dados..."
                enabled: !root.vm.dataSetup.running && !root.dataOperationRunning
                onTriggered: dataSetupWizard.openOptional()
            }
            MenuItem {
                objectName: "openDatabaseMenuItem"
                text: "Carregar outro banco"
                enabled: !root.vm.databaseSwitch.running && !root.dataOperationRunning
                onTriggered: fileDialogs.openDatabase()
            }
            MenuItem {
                objectName: "exportResultsMenuItem"
                text: "Exportar resultados"
                enabled: !root.vm.actions.exports.running
                onTriggered: fileDialogs.openExportResults()
            }
            MenuSeparator {}
            MenuItem {
                text: "Abrir pasta de entrada"
                enabled: !root.vm.actions.commands.running
                onTriggered: root.vm.actions.commands.openInputFolder()
            }
            MenuItem {
                text: "Abrir pasta de processados"
                enabled: !root.vm.actions.commands.running
                onTriggered: root.vm.actions.commands.openProcessedFolder()
            }
            MenuItem {
                text: "Abrir pasta de redundantes"
                enabled: !root.vm.actions.commands.running
                onTriggered: root.vm.actions.commands.openRedundantFolder()
            }
            MenuSeparator {}
            MenuItem {
                text: "Sair"
                onTriggered: root.close()
            }
        }

        AppMenu {
            title: "Importação"
            enabled: root.liveActive

            MenuItem {
                objectName: "workflowProgressMenuItem"
                text: "Relatório da importação"
                enabled: workflowProgressDialog.operationLabel.length > 0
                onTriggered: workflowProgressDialog.open()
            }
            MenuSeparator {}
            MenuItem {
                objectName: "openImportDataMenuItem"
                text: "Importar XLSX externo"
                enabled: root.liveActive && !root.vm.actions.workflows.running
                onTriggered: fileDialogs.openImportData()
            }
            MenuItem {
                objectName: "openImportDerivationsMenuItem"
                text: "Importar derivadas"
                enabled: root.liveActive && !root.vm.actions.workflows.running
                onTriggered: fileDialogs.openImportDerivations()
            }
            // Owner 2026-12-17 (item a): clearer names and confirmation before full reimport.
            MenuItem {
                objectName: "rescanIncrementalMenuItem"
                text: "Importar planilhas novas"
                enabled: root.liveActive && !root.vm.actions.workflows.running
                onTriggered: root.vm.actions.workflows.rescanIncremental()
            }
            MenuItem {
                objectName: "rescanFullMenuItem"
                text: "Reimportar tudo (recria o banco)"
                enabled: root.liveActive && !root.vm.actions.workflows.running
                onTriggered: rescanFullConfirmDialog.open()
            }
            MenuSeparator {}
            MenuItem {
                objectName: "cleanOrphanDerivationsMenuItem"
                text: "Contar referências órfãs"
                enabled: root.liveActive && !root.vm.actions.workflows.running
                onTriggered: root.vm.actions.workflows.cleanOrphanDerivations()
            }
        }

        AppMenu {
            id: samMenu
            objectName: "samMenu"
            title: "SAM"

            Component.onCompleted: {
                if (root.vm.actions.samPage.available)
                    return;
                samMenu.removeItem(openSamProgramMenuItem);
                samMenu.removeItem(openSsaSamPageMenuItem);
            }

            // Owner 2026-12-07 (P153): with the SAM tabs the program comes first and the system
            // browser is named; without them the browser entries keep their old names.
            MenuItem {
                id: openSamProgramMenuItem
                objectName: "openSamProgramMenuItem"
                text: "Abrir SAM no programa"
                onTriggered: root.openSamPage(root.vm.actions.samPage.homeUrl)
            }
            MenuItem {
                text: root.vm.actions.samPage.available ? "Abrir SAM no navegador externo" : "Abrir SAM"
                onTriggered: root.vm.actions.commands.openSamHome()
            }
            // The SSA selected in the tab in front, a search tab included.
            MenuItem {
                id: openSsaSamPageMenuItem
                objectName: "openSsaSamPageMenuItem"
                text: "Abrir SSA selecionada no programa"
                enabled: root.activeBrowse.details.selectedSsaNumber.length > 0
                onTriggered: root.openSamPage(root.vm.actions.samPage.ssaUrl(root.activeBrowse.details.selectedSsaNumber))
            }
            MenuItem {
                text: root.vm.actions.samPage.available ? "Abrir SSA selecionada no navegador externo" : "Abrir SSA selecionada"
                enabled: root.activeBrowse.details.selectedSsaNumber.length > 0
                onTriggered: root.vm.selectionFlow.openSsa(root.activeBrowse.details.selectedSsaNumber)
            }
            MenuSeparator {}
            // Owner 2026-12-17 (items f, h): say why refresh is disabled when off; auto-refresh
            // switch lives only in Preferencias > SAM and the SAM refresh dialog.
            MenuItem {
                text: root.vm.actions.workflows.samRefreshEnabled ? "Atualizar agora" : "Atualizar agora (desligado em Preferências > SAM)"
                enabled: root.liveActive && root.vm.actions.workflows.samRefreshEnabled && !root.vm.actions.workflows.running
                onTriggered: root.vm.actions.workflows.refreshSamNow()
            }
            MenuItem {
                text: "Configurar atualização"
                enabled: root.liveActive
                onTriggered: root.openSamRefreshDialog()
            }
        }

        AppMenu {
            title: "Filtros"

            MenuItem {
                text: "Desfazer último filtro"
                enabled: root.activeBrowse.canUndoFilters
                onTriggered: root.activeBrowse.undoFilters()
            }
            AppMenu {
                id: undoFilterMenu
                title: "Voltar filtros"
                enabled: root.activeBrowse.canUndoFilters

                Instantiator {
                    model: root.activeBrowse.filterUndoDepth
                    delegate: MenuItem {
                        required property int index
                        text: index === 0 ? "Voltar 1 nível" : "Voltar " + (index + 1) + " níveis"
                        onTriggered: root.activeBrowse.undoFilterLevels(index + 1)
                    }
                    onObjectAdded: (index, object) => undoFilterMenu.insertItem(index, object)
                    onObjectRemoved: (index, object) => undoFilterMenu.removeItem(object)
                }
            }
            MenuItem {
                text: "Copiar histórico de filtros"
                enabled: root.activeBrowse.canUndoFilters
                onTriggered: root.vm.copyTextToClipboard(root.activeBrowse.filterHistoryText())
            }
            MenuSeparator {}
            MenuItem {
                objectName: "applyFiltersMenuItem"
                text: "Aplicar filtros"
                onTriggered: root.activeBrowse.apply()
            }
            MenuItem {
                text: "Abrir filtros avançados"
                onTriggered: {
                    if (root.samArea !== null)
                        root.samArea.currentIndex = -1;
                    root.vm.ui.filtersVisible = true;
                    mainFilterPanel.showAdvancedFilters();
                }
            }
            MenuItem {
                text: "Exportar lista"
                enabled: !root.vm.actions.exports.running
                onTriggered: fileDialogs.openExportResults()
            }
            MenuItem {
                objectName: "exportFiltersMenuItem"
                text: "Exportar filtros"
                enabled: root.liveActive
                onTriggered: fileDialogs.openExportFilters()
            }
            MenuItem {
                objectName: "importFiltersMenuItem"
                text: "Importar filtros"
                enabled: root.liveActive
                onTriggered: fileDialogs.openImportFilters()
            }
        }

        // Owner 2026-12-03 (A06, A07): the entries say what a click does, with no check mark.
        AppMenu {
            id: viewMenu
            objectName: "viewMenu"
            title: "Exibir"

            Component.onCompleted: {
                if (root.vm.actions.samPage.available)
                    return;
                viewMenu.removeItem(openSamPageMenuItem);
            }

            MenuItem {
                objectName: "toggleDetailsMenuItem"
                text: root.vm.ui.detailsVisible ? "Ocultar detalhes das SSAs" : "Exibir detalhes das SSAs"
                onTriggered: root.vm.ui.detailsVisible = !root.vm.ui.detailsVisible
            }
            MenuItem {
                objectName: "toggleFiltersMenuItem"
                text: root.vm.ui.filtersVisible ? "Ocultar filtros" : "Exibir filtros"
                enabled: !root.samShown
                onTriggered: root.vm.ui.filtersVisible = !root.vm.ui.filtersVisible
            }
            // Owner 2026-12-03: a choice among four, so the chosen one keeps its mark; the group
            // keeps a click on the chosen one from clearing it.
            AppMenu {
                objectName: "mainLayoutMenu"
                title: "Divisão da tela"

                ButtonGroup {
                    id: mainLayoutGroup
                }
                CheckMenuItem {
                    objectName: "mainLayoutTodayItem"
                    text: "Detalhes e filtros embaixo"
                    checked: root.vm.ui.mainLayout === "today"
                    ButtonGroup.group: mainLayoutGroup
                    onTriggered: root.vm.ui.mainLayout = "today"
                }
                CheckMenuItem {
                    objectName: "mainLayoutAItem"
                    text: "Faixa de baixo menor (padrão)"
                    checked: root.vm.ui.mainLayout === "a"
                    ButtonGroup.group: mainLayoutGroup
                    onTriggered: root.vm.ui.mainLayout = "a"
                }
                CheckMenuItem {
                    objectName: "mainLayoutBItem"
                    text: "Detalhes na lateral direita"
                    checked: root.vm.ui.mainLayout === "b"
                    ButtonGroup.group: mainLayoutGroup
                    onTriggered: root.vm.ui.mainLayout = "b"
                }
                CheckMenuItem {
                    objectName: "mainLayoutB2Item"
                    text: "Detalhes e filtros na lateral direita"
                    checked: root.vm.ui.mainLayout === "b2"
                    ButtonGroup.group: mainLayoutGroup
                    onTriggered: root.vm.ui.mainLayout = "b2"
                }
            }
            MenuItem {
                text: "Janela de detalhes (grafo)"
                enabled: root.activeBrowse.details.selectedSsaNumber.length > 0
                onTriggered: root.openDetailsWindow()
            }
            MenuItem {
                id: openSamPageMenuItem
                objectName: "openSamPageMenuItem"
                text: "Abrir SAM no programa"
                onTriggered: root.openSamPage(root.vm.actions.samPage.homeUrl)
            }
            MenuItem {
                id: freezeSearchMenuItem
                objectName: "freezeSearchMenuItem"
                text: "Abrir pesquisa em nova aba"
                enabled: root.tabs.canFreeze
                onTriggered: root.tabs.freeze()
            }
        }

        AppMenu {
            title: "Análises"
            // A preparation that found the database in use runs again (stress test 2026-12-10).
            onAboutToShow: {
                if (root.vm.analytics !== null)
                    root.vm.analytics.retryPreparation();
            }

            MenuItem {
                objectName: "openAnalyticsMenuItem"
                text: "Análises de SSA"
                // Ready after the startup preparation, which runs on a worker (owner 2026-12-04).
                enabled: root.vm.analytics !== null && root.vm.analytics.ready
                onTriggered: root.openAnalyticsWindow()
            }
        }

        // Owner 2026-12-17 (items b, e, i): import copies stay in Importacao only; compact asks
        // confirmation first; cancel says "Cancelar tudo".
        AppMenu {
            objectName: "maintenanceMenu"
            title: "Manutenção"

            MenuItem {
                objectName: "compactDatabaseMenuItem"
                text: "Compactar banco"
                enabled: root.liveActive && !root.vm.actions.workflows.running
                onTriggered: compactDatabaseConfirmDialog.open()
            }
            MenuSeparator {}
            MenuItem {
                objectName: "openLogHistoryMenuItem"
                text: "Histórico de logs e erros"
                onTriggered: root.openLogHistoryDialog()
            }
            MenuSeparator {}
            MenuItem {
                objectName: "cancelAllMenuItem"
                text: "Cancelar tudo"
                enabled: root.liveActive && root.vm.canCancelActivity
                onTriggered: root.vm.requestCancelAll()
            }
        }

        AppMenu {
            objectName: "helpMenu"
            title: "Ajuda"

            MenuItem {
                text: "Ajuda"
                onTriggered: root.openHelpDialog()
            }
            MenuItem {
                objectName: "installationGuideMenuItem"
                text: "Guia de instalação"
                enabled: !root.vm.actions.commands.running
                onTriggered: root.vm.actions.commands.openInstallationGuide()
            }
            MenuSeparator {}
            MenuItem {
                text: "Sobre"
                onTriggered: root.openAboutDialog()
            }
        }
    }

    // Owner 2026-12-09: the themes of the user, which the theme name may name.
    Binding {
        target: Theme
        property: "userThemes"
        value: root.vm.ui.userThemes
    }

    Binding {
        target: Theme
        property: "themeName"
        value: root.vm.ui.resolvedTheme
    }

    // Owner 2026-12-03: one option moves the whole family of font sizes.
    Binding {
        target: Theme
        property: "fontSize"
        value: root.vm.ui.fontSize
    }

    Binding {
        target: root.vm.ui
        property: "detailsViewportWidth"
        value: root.width
    }

    // Owner 2026-12-18 (P192): cap the shared attached ToolTip width once at the root window.
    ToolTipWidthPolicy {}

    // P114: unreadable preferences were set aside and the defaults are in use.
    MessageDialog {
        id: startupNoticeDialog
        objectName: "startupNoticeDialog"
        title: "Preferências restauradas para o padrão"
        text: root.vm.startupNotice
        buttons: MessageDialog.Ok
    }

    // 2026-11-30 (owner, item 9g): a SAM tab that does not open says why on screen, not only in
    // the log.
    MessageDialog {
        id: samNoticeDialog
        objectName: "samNoticeDialog"
        title: "SAM no programa"
        buttons: MessageDialog.Ok
    }

    Component.onCompleted: {
        if (!root.vm.hasDatabase)
            dataSetupWizard.openForced();
        else
            root.activeBrowse.load();
        if (root.vm.startupNotice !== "")
            startupNoticeDialog.open();
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.gap
        spacing: Theme.gap

        // Made with the first SAM tab: the bar needs the SAM area. On top while "Consulta" is in
        // front; with a SAM page in front the same bar heads the SAM column on the right.
        Loader {
            objectName: "samTabBarTop"
            Layout.fillWidth: true
            active: root.samArea !== null
            visible: active && root.samArea.count > 0 && !root.samShown
            sourceComponent: SamTabBar {
                area: root.samArea
            }
        }

        // Owner 2026-12-01 (lot E, option A): the search, the table and the details stay in view
        // with a SAM page in front; before, the SAM took the whole window and looked like another
        // program.
        FrozenSearchTabBar {
            Layout.fillWidth: true
            visible: root.tabs.entries.length > 1
            tabs: root.tabs
            onSwitching: columnSelectorPopup.close()
        }

        SearchAndPager {
            Layout.fillWidth: true
            viewModel: root.activeBrowse
            preferenceFlow: root.vm.preferenceFlow
            density: root.vm.ui.density
            currentWeekText: root.vm.actions.currentWeek.value
            ssaCountText: root.activeBrowse.totalRows + "/" + root.activeBrowse.totalRowsAll
            newSearchEnabled: freezeSearchMenuItem.enabled
            importEnabled: root.liveActive && !root.vm.actions.workflows.running
            preferencesEnabled: true
            savedFiltersEnabled: root.liveActive
            onNewSearchRequested: freezeSearchMenuItem.triggered()
            onImportRequested: fileDialogs.openImportData()
            onPreferencesRequested: root.openPreferences()
            onThemeDialogRequested: mainThemeDialog.open()
            onExportRequested: fileDialogs.openExportResults()
            onExportFiltersRequested: fileDialogs.openExportFilters()
            onImportFiltersRequested: fileDialogs.openImportFilters()
        }

        // The details panel below the table or, in split "b", at the right: one Loader each.
        Component {
            id: detailsPanelComponent

            DetailsPanel {
                viewModel: root.activeBrowse.details
                timelineViewModel: root.vm.timeline
                density: root.vm.ui.density
                // Owner 2026-12-09: a right click on a field opens the SSA, as in the table.
                internalBrowserAvailable: root.vm.actions.samPage.available
                onOpenSsaRequested: ssaNumber => root.openSsaInSam(ssaNumber)
                onOpenSsaExternalRequested: ssaNumber => root.vm.selectionFlow.openSsa(ssaNumber)
                // Owner 2026-12-03 (A26): the compact fields keep an order of their own.
                fieldOrder: root.vm.ui.detailsCompactFields ? root.vm.ui.detailsCompactFieldOrder.orderedKeys : root.vm.ui.detailsFieldOrder.orderedKeys
                // Owner 2026-12-08 (questionnaire 15): and a list of hidden fields of their own.
                hiddenFields: root.vm.ui.detailsCompactFields ? root.vm.ui.detailsCompactHiddenFields : root.vm.ui.detailsHiddenFields
                relationsShownAtStart: root.vm.ui.detailsRelationsShown
                relationsCollapsed: root.detailsRelationsCollapsed
                onRelationsCollapsedChanged: root.detailsRelationsCollapsed = relationsCollapsed
                relationsBelow: root.vm.ui.detailsRelationsBelow
                compactFields: root.vm.ui.detailsCompactFields
                compactColumnsChoice: root.vm.ui.detailsCompactColumns
                compactToggleable: true
                onCompactFieldsToggled: root.vm.ui.detailsCompactFields = !root.vm.ui.detailsCompactFields
                onGraphWindowRequested: root.openDetailsWindow()
                onCopyTextRequested: text => root.vm.copyTextToClipboard(text)
                onLoadRelationRequested: relationIndex => root.activeBrowse.details.requestLoadRelationAt(relationIndex)
            }
        }

        // Left: table over details and filters; right, with a SAM page in front: the SAM column
        // in the whole height below the search (the filters step aside meanwhile). In split "b"
        // the details column takes the right side while no SAM page is in front.
        SplitView {
            id: mainWorkSplitView
            objectName: "mainWorkSplitView"
            Layout.fillWidth: true
            Layout.fillHeight: true
            orientation: Qt.Horizontal
            handle: SplitBar {
                implicitWidth: Theme.splitHandleThickness
                implicitHeight: Theme.splitHandleThickness
                // A drag of the SAM column saves the share of the split it leaves (owner
                // 2026-12-10), kept across resizes; a click without drag saves nothing.
                // A drag of the details column is saved as "Largura detalhes", as below; a click
                // saves nothing, also when a minimum width holds the column wider than saved.
                SplitHandle.onPressedChanged: {
                    if (SplitHandle.pressed) {
                        root.samColumnDragStartWidth = samColumn.width;
                        root.detailsDragStartWidth = detailsSidePane.width;
                    } else if (root.samShown && Math.abs(samColumn.width - root.samColumnDragStartWidth) >= 1) {
                        // A split without room has no share to save (never a division by 0).
                        if (samColumn.splitRoom > 0) {
                            root.samColumnShare = samColumn.width / samColumn.splitRoom;
                            root.vm.ui.samColumnPercent = Math.round(100 * root.samColumnShare);
                        }
                    } else if (detailsSidePane.visible && Math.abs(detailsSidePane.width - root.detailsDragStartWidth) >= 1)
                        root.vm.ui.detailsPanelWidth = detailsSidePane.width;
                }
            }

            SplitView {
                id: mainContentSplitView
                objectName: "mainContentSplitView"
                SplitView.fillWidth: true
                // Beside the details column the filters band is never narrower than its panel.
                SplitView.minimumWidth: root.sideShown && root.filtersInBand ? root.filterPanelMinimumWidth + Theme.gap : 420
                orientation: Qt.Vertical
                handle: SplitBar {
                    implicitHeight: root.bottomSplitHandleHeight
                    // The height left by a drag is saved (bottom_pane_height); a click that moves
                    // nothing keeps the height it had, following the window or not. With the
                    // details at the right (splits "b" and "b2") the band saves nothing.
                    SplitHandle.onPressedChanged: {
                        if (SplitHandle.pressed)
                            root.bottomPaneDragStartHeight = mainBottomPane.height;
                        else if (!root.detailsAtSide && Math.abs(mainBottomPane.height - root.bottomPaneDragStartHeight) >= 1)
                            root.vm.ui.bottomPaneHeight = Math.round(mainBottomPane.height);
                    }
                }

                // Beside the details column the table keeps a theme gap from its handle, as the
                // blocks under it do, so its border shows (owner 2026-12-04).
                Item {
                    objectName: "mainSsaTableArea"
                    SplitView.fillWidth: true
                    SplitView.fillHeight: true
                    SplitView.minimumHeight: root.paneMinimumHeight

                    SsaTable {
                        id: mainSsaTableView
                        objectName: "mainSsaTable"
                        anchors.fill: parent
                        anchors.rightMargin: root.sideShown ? Theme.gap : 0
                        viewModel: root.activeBrowse
                        columnSettings: root.tabs.activeColumns
                        columnFlow: root.tabs.activeColumnFlow
                        density: root.vm.ui.density
                        internalBrowserAvailable: root.vm.actions.samPage.available
                        onCopyDerivationSvgRequested: root.vm.copyTextToClipboard(root.activeBrowse.details.graphModel.svg)
                        onCopyTextRequested: text => root.vm.copyTextToClipboard(text)
                        onOpenRequested: root.openSsaInSam(root.activeBrowse.details.selectedSsaNumber)
                        onOpenExternalRequested: root.vm.selectionFlow.openSsa(root.activeBrowse.details.selectedSsaNumber)
                        onConfigureColumnsRequested: trigger => columnSelectorPopup.openForTrigger(trigger)
                        onNavigateToRelationRequested: ssaNumber => root.openSsaInSam(ssaNumber)
                        onDetailsWindowRequested: root.openDetailsWindow()
                    }
                }

                SplitView {
                    id: mainBottomPane
                    objectName: "mainBottomPane"
                    visible: root.detailsInBand || root.bandColumnShown
                    SplitView.fillWidth: true
                    SplitView.preferredHeight: root.bottomPaneHeight
                    SplitView.minimumHeight: root.bottomPaneMinimumHeight
                    // The indicators alone are not stretched: the table keeps the rest.
                    SplitView.maximumHeight: root.detailsInBand || root.filtersInBand ? Number.POSITIVE_INFINITY : root.bottomPaneHeight
                    orientation: Qt.Horizontal
                    handle: SplitBar {
                        // The width left by a drag is saved as "Largura detalhes" (details_panel_width);
                        // a click that moves nothing keeps the saved width.
                        SplitHandle.onPressedChanged: {
                            if (SplitHandle.pressed)
                                root.detailsDragStartWidth = detailsPane.width;
                            else if (root.vm.ui.detailsVisible && Math.abs(detailsPane.width - root.detailsDragStartWidth) >= 1)
                                root.vm.ui.detailsPanelWidth = detailsPane.width;
                        }
                    }

                    Loader {
                        id: detailsPane
                        objectName: "mainDetailsPane"
                        SplitView.minimumWidth: root.vm.ui.detailsVisible ? root.vm.ui.detailsMinimumWidth : 0
                        SplitView.preferredWidth: root.vm.ui.detailsVisible ? root.vm.ui.detailsPreferredWidth : 0
                        // With the SAM column open the details take the width the filters leave.
                        // The same happens with the filters hidden in the Exibir menu.
                        SplitView.maximumWidth: !root.vm.ui.detailsVisible ? 0 : root.bandColumnShown ? root.vm.ui.detailsMaximumWidth : Number.POSITIVE_INFINITY
                        SplitView.fillWidth: !root.bandColumnShown
                        active: root.detailsInBand
                        visible: root.detailsInBand
                        focus: false

                        sourceComponent: detailsPanelComponent
                    }

                    // The places of the filters and of the indicators per stage under the table
                    // (tests/smoke/LayoutLab.qml, split "a"). Beside the details column the
                    // blocks keep a gap from its handle.
                    ColumnLayout {
                        id: filterColumn
                        SplitView.minimumWidth: root.filtersInBand ? root.filterPanelMinimumWidth : 0
                        SplitView.fillWidth: root.bandColumnShown
                        visible: root.bandColumnShown
                        spacing: Theme.gap

                        Item {
                            id: bandFiltersSlot
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            Layout.rightMargin: root.sideShown ? Theme.gap : 0
                            visible: root.filtersInBand

                            // One panel for every split: it moves to the place of the split
                            // and keeps its tab and its cards.
                            FilterPanel {
                                id: mainFilterPanel
                                objectName: "mainFilterPanel"
                                parent: root.filtersAtSide ? sideFiltersSlot : bandFiltersSlot
                                anchors.fill: parent
                                filterViewModel: root.activeBrowse.filters
                                ui: root.vm.ui
                                onApplyRequested: root.activeBrowse.apply()
                            }
                        }
                        Item {
                            id: bandIndicatorsSlot
                            Layout.fillWidth: true
                            Layout.preferredHeight: mainIndicatorsBlock.implicitHeight
                            Layout.rightMargin: root.sideShown ? Theme.gap : 0
                            visible: root.indicatorsInBand

                            // A row under the table, a grid of at most three per row under the
                            // details (owner 2026-12-04).
                            ColumnLayout {
                                id: mainIndicatorsBlock
                                parent: root.indicatorsAtSide ? sideIndicatorsSlot : bandIndicatorsSlot
                                anchors.fill: parent
                                spacing: Theme.gap

                                StageIndicatorStrip {
                                    id: mainStageIndicators
                                    objectName: "mainStageIndicators"
                                    Layout.fillWidth: true
                                    visible: root.vm.stageIndicators.indicators.length > 0
                                    maxColumns: root.indicatorsAtSide ? 3 : root.vm.stageIndicators.indicators.length
                                    indicators: root.vm.stageIndicators.indicators
                                    viewModel: root.vm.stageIndicators
                                    onOpenSsaDetailsRequested: ssaNumber => root.openDetailsWindowFor(ssaNumber)
                                    // Review 2026-12-04: the numbers of the previous search fade
                                    // while the new count runs.
                                    opacity: root.vm.stageIndicators.loading ? 0.5 : 1.0
                                }
                                Label {
                                    objectName: "mainStageIndicatorsError"
                                    Layout.fillWidth: true
                                    visible: text.length > 0
                                    text: root.vm.stageIndicators.error
                                    elide: Text.ElideRight
                                    color: Theme.mutedText
                                    font.family: Theme.fontFamily
                                    font.pixelSize: Theme.fontSizeLabel
                                }
                            }
                        }
                        // Hidden cards (split "today", filters hidden, a search tab in front)
                        // count nothing.
                        Binding {
                            target: root.vm.stageIndicators
                            property: "shown"
                            value: root.indicatorsShown
                        }
                    }
                }
            }

            // Splits "b" and "b2": the details at the right in the whole height of the work
            // area, over the blocks the split puts with them, a gap away from the handle.
            ColumnLayout {
                id: mainSideColumn
                objectName: "mainSideColumn"
                SplitView.minimumWidth: root.filtersAtSide ? Math.max(root.vm.ui.detailsMinimumWidth, root.filterPanelMinimumWidth + Theme.gap) : root.vm.ui.detailsMinimumWidth
                SplitView.preferredWidth: root.vm.ui.detailsPreferredWidth
                visible: root.sideShown
                spacing: Theme.gap

                Loader {
                    id: detailsSidePane
                    objectName: "mainDetailsSidePane"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    active: root.sideShown
                    visible: active
                    sourceComponent: detailsPanelComponent
                }
                Item {
                    id: sideFiltersSlot
                    Layout.fillWidth: true
                    Layout.preferredHeight: Theme.bottomPaneCompactHeight(root.height)
                    Layout.leftMargin: Theme.gap
                    visible: root.filtersAtSide
                }
                Item {
                    id: sideIndicatorsSlot
                    Layout.fillWidth: true
                    Layout.preferredHeight: mainIndicatorsBlock.implicitHeight
                    Layout.leftMargin: Theme.gap
                    visible: root.indicatorsAtSide && root.indicatorsDrawn
                }
            }

            ColumnLayout {
                id: samColumn
                objectName: "samColumn"
                // Owner 2026-12-10: a share of the split, 30% to 70%, 50 for half ("0,50
                // corresponde a metade ... deixar faixa entre 30% e 70%"); the left side keeps its
                // own minimum, so a narrow window gives the SAM less than 70%.
                readonly property real splitRoom: Math.max(0, mainWorkSplitView.width - Theme.splitHandleThickness)
                readonly property real widest: Math.max(0, Math.min(splitRoom * root.vm.ui.samMaximumColumnPercent / 100, splitRoom - mainContentSplitView.SplitView.minimumWidth))
                SplitView.preferredWidth: Math.round(splitRoom * root.samColumnShare)
                SplitView.minimumWidth: Math.min(splitRoom * root.vm.ui.samMinimumColumnPercent / 100, widest)
                SplitView.maximumWidth: widest
                visible: root.samShown
                spacing: Theme.gap

                Loader {
                    objectName: "samTabBarSide"
                    Layout.fillWidth: true
                    active: root.samArea !== null
                    visible: active && root.samShown
                    sourceComponent: SamTabBar {
                        area: root.samArea
                    }
                }

                // Loaded by file name: builds without Qt WebEngine have no SamArea.qml.
                Loader {
                    id: samAreaLoader
                    objectName: "samAreaLoader"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    // No gap under the tabs: the active SAM tab joins its page.
                    Layout.topMargin: -Theme.gap
                }
            }
        }

        StatusPill {
            id: mainStatusPill
            objectName: "mainStatusPill"
            Layout.fillWidth: true
            status: root.activeBrowse.status
            browse: root.activeBrowse
            weekModel: root.vm.actions.currentWeek
            activityController: root.vm
        }
    }

    PreferencesDialog {
        id: mainPreferencesDialog
        viewModel: root.vm
        browse: root.activeBrowse
        columns: root.tabs.activeColumns
        columnFlow: root.tabs.activeColumnFlow
        advancedCardChoices: mainFilterPanel.advancedCardChoices
        advancedShownKeys: mainFilterPanel.advancedShownKeys
        columnFilterChoices: mainFilterPanel.columnFilterChoices
        columnFilterShownKeys: mainFilterPanel.columnFilterShownKeys
    }

    ThemeDialog {
        id: mainThemeDialog
        viewModel: root.vm
    }

    WorkflowConfirmDialog {
        id: rescanFullConfirmDialog
        objectName: "rescanFullConfirmDialog"
        titleText: "Reimportar tudo"
        messageText: "Recria o banco com todas as planilhas de docs_entrada e docs_entrada\\processadas. Pode levar vários minutos."
        acceptText: "Reimportar tudo"
        acceptObjectName: "rescanFullConfirmAcceptButton"
        cancelObjectName: "rescanFullConfirmCancelButton"
        onAccepted: root.vm.actions.workflows.rescanFull()
    }

    WorkflowConfirmDialog {
        id: compactDatabaseConfirmDialog
        objectName: "compactDatabaseConfirmDialog"
        titleText: "Compactar banco"
        messageText: "Reescreve os arquivos do banco para ocupar menos espaço. Nenhum dado é apagado."
        acceptText: "Compactar"
        acceptObjectName: "compactDatabaseConfirmAcceptButton"
        cancelObjectName: "compactDatabaseConfirmCancelButton"
        onAccepted: root.vm.actions.workflows.compactDatabase()
    }

    Dialog {
        id: forceShutdownDialog
        objectName: "forceShutdownDialog"
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        width: root.forceShutdownDialogWidth
        padding: root.forceShutdownPadding

        background: Rectangle {
            color: Theme.panelRaised
            border.color: Theme.border
            border.width: 1
            radius: Theme.radius
        }

        header: Label {
            text: "Encerramento forçado"
            color: Theme.text
            font.bold: true
            font.pixelSize: Theme.fontSizeTitle
            padding: root.forceShutdownPadding
            bottomPadding: Theme.gap
        }

        contentItem: Label {
            text: "Ainda existem operações encerrando. Forçar a saída agora?"
            color: Theme.text
            wrapMode: Text.WordWrap
        }

        footer: Item {
            objectName: "forceShutdownFooter"
            implicitWidth: forceShutdownFooterRow.implicitWidth + Theme.spacingLg * 2
            implicitHeight: forceShutdownFooterRow.implicitHeight + Theme.spacingLg

            RowLayout {
                id: forceShutdownFooterRow
                objectName: "forceShutdownFooterRow"
                anchors.fill: parent
                anchors.leftMargin: Theme.spacingLg
                anchors.rightMargin: Theme.spacingLg
                anchors.bottomMargin: Theme.spacingLg
                spacing: Theme.spacingSm
                layoutDirection: Qt.RightToLeft

                ActionButton {
                    text: "Encerrar"
                    danger: true
                    onClicked: root.vm.requestForcedShutdown()
                }

                ActionButton {
                    text: "Continuar aguardando"
                    implicitWidth: Math.max(root.forceShutdownContinueWidth, Math.ceil(implicitContentWidth + leftPadding + rightPadding))
                    onClicked: forceShutdownDialog.close()
                }
            }
        }
    }

    // A share of the SAM column chosen elsewhere (Preferencias, a loaded default) replaces the
    // exact one a drag left; the save of that drag itself, its rounded share, does not.
    Connections {
        target: root.vm.ui

        function onSamBrowserOptionsChanged() {
            if (Math.round(root.samColumnShare * 100) !== root.vm.ui.samColumnPercent)
                root.samColumnShare = root.vm.ui.samColumnPercent / 100;
        }
    }

    Connections {
        target: root.vm

        function onShutdownStateChanged() {
            if (!root.vm.shutdownReady)
                return;
            root.shutdownCloseAccepted = true;
            Qt.callLater(root.close);
        }
    }

    // Asking to filter a column from the table shows the filters again, like "Abrir filtros
    // avancados". A change of search tab is not a request, so the signal is read, not the value.
    Connections {
        target: root.activeBrowse.filters

        function onFocusColumnRequestChanged() {
            if (root.samArea !== null)
                root.samArea.currentIndex = -1;
            root.vm.ui.filtersVisible = true;
        }
    }

    Loader {
        id: helpDialogLoader
        active: false
        sourceComponent: HelpDialog {
            visible: true
            helpText: root.helpText
            onClosing: helpDialogLoader.active = false
        }
    }

    Loader {
        id: aboutDialogLoader
        active: false
        sourceComponent: AboutDialog {
            visible: true
            compilerText: root.buildCompiler
            buildInformation: root.buildInformation
            onClosing: aboutDialogLoader.active = false
        }
    }

    Loader {
        id: logHistoryDialogLoader
        active: false
        sourceComponent: LogHistoryDialog {
            visible: true
            viewModel: root.vm
            onClosing: logHistoryDialogLoader.active = false
        }
    }

    Loader {
        id: samRefreshDialogLoader
        active: false
        sourceComponent: SamRefreshDialog {
            visible: true
            workflowViewModel: root.vm.actions.workflows
            onClosing: samRefreshDialogLoader.active = false
        }
    }

    Loader {
        id: analyticsWindowLoader
        objectName: "analyticsWindowLoader"
        active: false
        sourceComponent: AnalyticsWindow {
            analyticsViewModel: root.vm.analytics
            ui: root.vm.ui
        }
        onLoaded: {
            const window = item as AnalyticsWindow;
            if (window !== null)
                window.open();
        }
    }

    ColumnSelectorPopup {
        id: columnSelectorPopup
        objectName: "columnSelectorPopup"
        viewModel: root.vm
        columns: root.tabs.activeColumns
        columnFlow: root.tabs.activeColumnFlow
    }

    SmokeCaptureBridge {
        smokeController: root.smokeController
        rootContentItem: root.contentItem
        mainTable: mainSsaTableView
        bottomPane: mainBottomPane
        statusPill: mainStatusPill
        preferencesDialog: mainPreferencesDialog
        filterPanel: mainFilterPanel
        browseViewModel: root.activeBrowse
        onDetailsWindowRequested: root.openDetailsWindow()
    }

    FileWorkflowDialogs {
        id: fileDialogs
        viewModel: root.vm
    }

    DataSetupWizard {
        id: dataSetupWizard
        viewModel: root.vm.dataSetup
    }

    WorkflowProgressDialog {
        id: workflowProgressDialog
        objectName: "workflowProgressDialog"
        centerWindow: root
        workflowViewModel: root.vm.actions.workflows
        logFileUrl: root.logFileUrl
        onCopyTextRequested: text => root.vm.copyTextToClipboard(text)
    }

    // The columns window would stay open beside Preferences with columns staged twice.
    function openPreferences() {
        columnSelectorPopup.close();
        mainPreferencesDialog.open();
    }

    function openDetailsWindowFor(ssaNumber) {
        if (!ssaNumber || ssaNumber.length === 0)
            return;
        const window = detailsWindowComponent.createObject(root) as SsaDetailsWindow;
        if (window === null)
            return;
        window.detailsViewModel = root.activeBrowse.createDetailsWindowModel(ssaNumber, window);
        if (root.vm.timeline !== null)
            window.timelineViewModel = root.vm.timeline.createForWindow(window);
        window.visible = true;
    }

    function openDetailsWindow() {
        root.openDetailsWindowFor(root.activeBrowse.details.selectedSsaNumber);
    }

    function openHelpDialog() {
        helpDialogLoader.active = true;
    }

    function openAboutDialog() {
        aboutDialogLoader.active = true;
    }

    function openLogHistoryDialog() {
        logHistoryDialogLoader.active = true;
    }

    function openSamRefreshDialog() {
        samRefreshDialogLoader.active = true;
    }

    // The owner asked for table gestures on 2026-12-02 (P145); where the SSA opens is a Claude
    // choice 2026-12-03, not asked to the owner: an SSA opens in a SAM tab of the program when the
    // build has the tabs; the browser is then the explicit choice (cell menu, SAM menu), and the
    // only way otherwise.
    function openSsaInSam(ssaNumber) {
        if (root.vm.actions.samPage.available)
            root.openSamPage(root.vm.actions.samPage.ssaUrl(ssaNumber.trim()));
        else
            root.vm.selectionFlow.openSsa(ssaNumber);
    }

    function openSamPage(url) {
        if (!root.vm.actions.samPage.available)
            return;
        if (url.toString().length === 0) {
            console.warn("SAM tab not opened: the selected SSA has no valid number");
            samNoticeDialog.text = "A aba do SAM não abriu: a SSA selecionada não tem número válido.";
            samNoticeDialog.open();
            return;
        }
        if (samAreaLoader.item === null)
            samAreaLoader.setSource(Qt.resolvedUrl("components/SamArea.qml"), {
                viewModel: root.vm.actions.samPage,
                commands: root.vm.actions.commands,
                reportsViewModel: root.vm.actions.samReports,
                ui: root.vm.ui
            });
        if (root.samArea === null) {
            console.error("SAM tabs did not load:", samAreaLoader.status === Loader.Error ? "QML error, see the lines above" : "unknown");
            samNoticeDialog.text = "As abas do SAM não carregaram (detalhes no log). Use SAM > Abrir SAM no navegador externo.";
            samNoticeDialog.open();
            return;
        }
        root.samArea.openTab(url, null);
    }

    function openAnalyticsWindow() {
        if (root.vm.analytics === null || !root.vm.analytics.ready)
            return;
        if (!analyticsWindowLoader.active) {
            analyticsWindowLoader.active = true;
            return;
        }
        const window = analyticsWindowLoader.item as AnalyticsWindow;
        if (window !== null)
            window.open();
    }

    Component {
        id: detailsWindowComponent

        SsaDetailsWindow {
            fieldOrder: root.vm.ui.detailsFieldOrder.orderedKeys
            hiddenFields: root.vm.ui.detailsHiddenFields
            onCopyTextRequested: text => root.vm.copyTextToClipboard(text)
            // Owner 2026-12-09: a right click on a field or a graph node opens the SSA.
            internalBrowserAvailable: root.vm.actions.samPage.available
            onOpenSsaRequested: ssaNumber => root.openSsaInSam(ssaNumber)
            onOpenSsaExternalRequested: ssaNumber => root.vm.selectionFlow.openSsa(ssaNumber)
        }
    }
}
