// Preferences window with tabs for appearance, details, table columns, advanced filter cards,
// spreadsheet import and SAM refresh. Behavior contract: docs/contracts/gui-behavior.md.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import SsaConsultaRapida

Window {
    id: root
    objectName: DesktopSmokeObjectNames.preferencesDialog

    required property var viewModel
    // The search tab on screen: its rows per page, the same value the pager shows.
    required property var browse
    property var themeDialog: null
    // Cards of the advanced filter panel ([{key, label}]) and the keys it shows now.
    property var advancedCardChoices: []
    property var advancedShownKeys: []
    // While the details follow the window the width shown is the one the share gives now.
    readonly property int detailsCurrentWidth: root.viewModel.ui.detailsWidthFollowsWindow ? root.viewModel.ui.detailsPreferredWidth : root.viewModel.ui.detailsPanelWidth
    readonly property int detailsWidthMin: root.viewModel.ui.detailsMinimumWidth
    readonly property int detailsWidthMax: root.viewModel.ui.detailsMaximumWidth
    readonly property string detailsWidthHelp: "Largura do painel de detalhes, em pixels: de " + root.detailsWidthMin + " a " + root.detailsWidthMax + " nesta janela (nunca mais que metade dela). Arrastar a divisoria entre os detalhes e os filtros tambem grava a largura. Com \"Acompanhar a janela\" a largura vira uma proporcao da janela."
    readonly property int availableScreenWidth: Screen.desktopAvailableWidth > 0 ? Screen.desktopAvailableWidth : 1280
    readonly property int availableScreenHeight: Screen.desktopAvailableHeight > 0 ? Screen.desktopAvailableHeight : 840
    readonly property int availableScreenX: Screen.virtualX
    readonly property int availableScreenY: Screen.virtualY
    function centeredCoordinate(availableOrigin, availableSize, windowSize) {
        return availableOrigin + Math.min(Math.max(0, Math.round((availableSize - windowSize) / 2)), Math.max(0, availableSize - windowSize));
    }

    // Width of a combo that shows its longest choice whole (AppComboBox pads its text twice).
    function choiceComboWidth(combo, choices) {
        // A binding follows properties, not advanceWidth(): until the metrics have the font of
        // the combo the measure is of another font, and reading it here measures again then.
        if (choiceMetrics.font.family !== combo.font.family || choiceMetrics.font.pixelSize !== combo.font.pixelSize)
            return combo.implicitWidth;
        let widest = 0;
        for (const choice of choices)
            widest = Math.max(widest, choiceMetrics.advanceWidth(choice));
        return Math.ceil(widest) + 2 + 2 * (combo.leftPadding + combo.rightPadding);
    }

    title: "Preferencias"
    modality: Qt.ApplicationModal
    // No minimize button: a minimized modal window leaves the main window blocked and out of reach.
    flags: Qt.Window | Qt.WindowTitleHint | Qt.WindowSystemMenuHint | Qt.WindowMaximizeButtonHint | Qt.WindowCloseButtonHint
    color: Theme.window
    minimumWidth: Math.min(900, availableScreenWidth)
    minimumHeight: Math.min(620, availableScreenHeight)
    width: Math.min(availableScreenWidth, Math.max(minimumWidth, Math.min(1120, availableScreenWidth - 160)))
    height: Math.min(availableScreenHeight, Math.max(minimumHeight, Math.min(760, availableScreenHeight - 120)))

    // Centered once. As bindings, x and y moved the window back to the center on every resize.
    Component.onCompleted: {
        root.x = root.centeredCoordinate(root.availableScreenX, root.availableScreenWidth, root.width);
        root.y = root.centeredCoordinate(root.availableScreenY, root.availableScreenHeight, root.height);
    }

    FontMetrics {
        id: choiceMetrics
        font: themeCombo.font
    }

    function open() {
        root.show();
        root.raise();
        root.requestActivate();
    }

    function applyColumnChanges() {
        root.viewModel.columnFlow.applyColumnSettings();
    }

    function discardColumnChanges() {
        root.viewModel.columnFlow.discardColumnSettings();
    }

    // gui-behavior.md: closing without applying discards the pending column edits.
    onVisibleChanged: {
        if (!visible) {
            preferencesColumnList.dropPendingFilter();
            root.discardColumnChanges();
        } else {
            preferencesColumnList.applyOwnFilter();
        }
    }

    // A tab of label/control rows at the top of a surface card.
    component SettingsPage: Rectangle {
        default property alias content: pageGrid.data

        color: Theme.surface
        border.color: Theme.border
        radius: Theme.radius

        GridLayout {
            id: pageGrid
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.margins: Theme.cardPadding
            // As wide as its rows: stretched to the card, the controls drifted to mid-window.
            width: Math.min(implicitWidth, parent.width - 2 * Theme.cardPadding)
            columns: 2
            columnSpacing: Theme.gap
            rowSpacing: Theme.gap
        }
    }

    component SettingsLabel: Label {
        color: Theme.text
        font.bold: true
    }

    // As wide as its title: the equal split of the bar cropped the long titles over each other.
    component PreferencesTab: FilterTabButton {
        horizontalPadding: Theme.cardGap
        width: implicitWidth
    }

    DetailsFieldOrderDialog {
        id: detailsFieldOrderDialog
        ui: root.viewModel.ui
        transientParent: root
    }

    Rectangle {
        anchors.fill: parent
        anchors.margins: 10
        color: Theme.panel
        border.color: Theme.border
        border.width: 1
        radius: Theme.radius

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 14
            spacing: Theme.cardGap

            TabBar {
                id: preferencesTabs
                objectName: "preferencesTabs"
                Layout.preferredHeight: Theme.controlHeight

                PreferencesTab {
                    text: "Aparencia"
                }
                PreferencesTab {
                    text: "Detalhes"
                }
                PreferencesTab {
                    text: "Tabela"
                }
                PreferencesTab {
                    text: "Filtros avancados"
                }
                // Not "Importacao": the menu bar already has that title.
                PreferencesTab {
                    text: "Importar planilhas"
                }
                // Not "SAM": the menu bar already has that title.
                PreferencesTab {
                    text: "Atualizacao SAM"
                }
            }

            StackLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                currentIndex: preferencesTabs.currentIndex

                SettingsPage {
                    SettingsLabel {
                        text: "Tema"
                    }
                    AppComboBox {
                        id: themeCombo
                        objectName: "preferencesThemeCombo"
                        Layout.preferredWidth: root.choiceComboWidth(themeCombo, Theme.themeOptions)
                        model: Theme.themeOptions
                        currentIndex: Theme.themeOptions.indexOf(root.viewModel.ui.theme) >= 0 ? Theme.themeOptions.indexOf(root.viewModel.ui.theme) : Theme.themeOptions.indexOf("system")
                        onActivated: function (index) {
                            root.viewModel.ui.theme = Theme.themeOptions[index];
                        }
                    }

                    SettingsLabel {
                        text: "Densidade"
                    }
                    AppComboBox {
                        id: densityCombo
                        objectName: "preferencesDensityCombo"
                        readonly property var densityOptions: ["compact", "normal", "comfortable"]
                        // What the list shows for each stored value above, in the same order.
                        readonly property var densityLabels: ["Compacta", "Normal", "Confortavel"]
                        readonly property int densityIndex: densityOptions.indexOf(root.viewModel.ui.density)

                        Layout.preferredWidth: root.choiceComboWidth(densityCombo, densityLabels)
                        model: densityLabels
                        currentIndex: densityIndex >= 0 ? densityIndex : densityOptions.indexOf("normal")
                        onActivated: function (index) {
                            root.viewModel.ui.density = densityOptions[index];
                        }
                    }

                    SettingsLabel {
                        text: "Cores"
                    }
                    ActionButton {
                        text: "Personalizar tema..."
                        implicitWidth: 150
                        enabled: root.themeDialog !== null
                        onClicked: root.themeDialog.open()
                    }
                }

                SettingsPage {
                    AppCheckBox {
                        Layout.columnSpan: 2
                        text: "Mostrar detalhes"
                        checked: root.viewModel.ui.detailsVisible
                        onToggled: root.viewModel.ui.detailsVisible = checked
                    }

                    // Owner 2026-12-01 (lot E): only the details panel of the main window.
                    AppCheckBox {
                        objectName: "detailsRelationsShownCheck"
                        Layout.columnSpan: 2
                        text: "Diagrama de relacoes aberto ao iniciar"
                        checked: root.viewModel.ui.detailsRelationsShown
                        onToggled: root.viewModel.ui.detailsRelationsShown = checked
                    }

                    AppCheckBox {
                        objectName: "detailsRelationsBelowCheck"
                        Layout.columnSpan: 2
                        text: "Diagrama de relacoes abaixo dos campos"
                        checked: root.viewModel.ui.detailsRelationsBelow
                        onToggled: root.viewModel.ui.detailsRelationsBelow = checked
                    }

                    AppCheckBox {
                        objectName: "detailsCompactFieldsCheck"
                        Layout.columnSpan: 2
                        text: "Campos compactos (colunas pela largura)"
                        checked: root.viewModel.ui.detailsCompactFields
                        onToggled: root.viewModel.ui.detailsCompactFields = checked
                    }

                    SettingsLabel {
                        objectName: "detailsWidthLabel"
                        text: "Largura detalhes"
                        ToolTip.visible: detailsWidthLabelHover.hovered
                        ToolTip.text: root.detailsWidthHelp
                        ToolTip.delay: 500

                        HoverHandler {
                            id: detailsWidthLabelHover
                        }
                    }
                    AppSpinBox {
                        id: detailsWidthInput
                        from: root.detailsWidthMin
                        to: root.detailsWidthMax
                        modelValue: root.detailsCurrentWidth
                        stepSize: 5
                        Layout.preferredWidth: 120
                        ToolTip.visible: hovered
                        ToolTip.text: root.detailsWidthHelp
                        ToolTip.delay: 500
                        onValueModified: root.viewModel.ui.detailsPanelWidth = value
                    }

                    // Item 15 (a): the width as a share of the window, so it grows and shrinks with it.
                    SettingsLabel {
                        text: "Proporcao detalhes"
                    }
                    RowLayout {
                        spacing: Theme.gap

                        AppCheckBox {
                            objectName: "detailsWidthFollowsWindowCheck"
                            text: "Acompanhar a janela"
                            checked: root.viewModel.ui.detailsWidthFollowsWindow
                            onToggled: root.viewModel.ui.detailsWidthFollowsWindow = checked
                        }
                        // Shows the share the details take now, also while it is off.
                        AppSpinBox {
                            objectName: "detailsWidthPercentInput"
                            from: 1
                            to: root.viewModel.ui.detailsMaximumWidthPercent
                            modelValue: root.viewModel.ui.detailsWidthShare
                            enabled: root.viewModel.ui.detailsWidthFollowsWindow
                            Layout.preferredWidth: 120
                            onValueModified: root.viewModel.ui.detailsPanelWidthPercent = value
                        }
                        Label {
                            text: "% da largura da janela"
                            color: Theme.mutedText
                        }
                    }

                    SettingsLabel {
                        text: "Campos"
                    }
                    ActionButton {
                        objectName: "detailsFieldOrderButton"
                        text: "Ordem dos campos..."
                        implicitWidth: 150
                        ToolTip.visible: hovered
                        ToolTip.text: "Ordem dos campos no painel e na janela de detalhes da SSA"
                        onClicked: detailsFieldOrderDialog.open()
                    }
                }

                // In a card with the same padding as the other tabs: without it the rows touched the
                // edge of the window frame and the content jumped sideways between tabs.
                Rectangle {
                    color: Theme.surface
                    border.color: Theme.border
                    radius: Theme.radius

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: Theme.cardPadding
                        spacing: Theme.cardGap

                        RowLayout {
                            spacing: Theme.gap

                            SettingsLabel {
                                text: "Linhas por pagina"
                            }
                            PageSizeSpinBox {
                                objectName: "preferencesPageSize"
                                browse: root.browse
                                Layout.preferredWidth: 120
                            }
                        }

                        Label {
                            Layout.fillWidth: true
                            text: "Colunas visiveis e largura da tabela"
                            color: Theme.mutedText
                            elide: Text.ElideRight
                        }

                        ColumnConfigList {
                            id: preferencesColumnList

                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            // The card already gives the margin.
                            contentMargin: 0
                            viewModel: root.viewModel.columns
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.gap

                            ActionButton {
                                text: "Selecionar tudo"
                                implicitWidth: 132
                                onClicked: root.viewModel.columns.selectAll()
                            }
                            ActionButton {
                                text: "Restaurar padrao"
                                implicitWidth: 140
                                onClicked: root.viewModel.columnFlow.resetColumnSettings()
                            }

                            Item {
                                Layout.fillWidth: true
                            }

                            ActionButton {
                                text: "Aplicar colunas"
                                implicitWidth: 140
                                onClicked: root.applyColumnChanges()
                            }
                            ActionButton {
                                text: "Reverter colunas"
                                implicitWidth: 148
                                onClicked: root.discardColumnChanges()
                            }
                        }
                    }
                }

                Rectangle {
                    color: Theme.surface
                    border.color: Theme.border
                    radius: Theme.radius

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: Theme.cardPadding
                        spacing: Theme.gap

                        Label {
                            Layout.fillWidth: true
                            text: "Filtros exibidos na aba Avancados (o mesmo que o botao Campos... do painel de filtros)"
                            color: Theme.mutedText
                            elide: Text.ElideRight
                        }

                        AdvancedCardChoiceList {
                            objectName: "preferencesAdvancedCardChoices"
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            ui: root.viewModel.ui
                            cards: root.advancedCardChoices
                            shownKeys: root.advancedShownKeys
                        }
                    }
                }

                SettingsPage {
                    SettingsLabel {
                        text: "Linhas por lote"
                    }
                    AppSpinBox {
                        from: 1
                        to: 1000
                        modelValue: root.viewModel.actions.workflows.importRowsPerChunk
                        stepSize: 1
                        Layout.preferredWidth: 120
                        onValueModified: root.viewModel.actions.workflows.importRowsPerChunk = value
                    }

                    SettingsLabel {
                        text: "Espera SQLite (ms)"
                    }
                    AppSpinBox {
                        from: 0
                        to: 3000
                        modelValue: root.viewModel.actions.workflows.importSqliteBusyWaitMs
                        stepSize: 5
                        Layout.preferredWidth: 120
                        onValueModified: root.viewModel.actions.workflows.importSqliteBusyWaitMs = value
                    }
                }

                Rectangle {
                    color: Theme.surface
                    border.color: Theme.border
                    radius: Theme.radius

                    SamRefreshSettings {
                        objectName: "preferencesSamRefreshSettings"
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: Theme.cardPadding
                        workflowViewModel: root.viewModel.actions.workflows
                    }
                    ActionButton {
                        objectName: "preferencesSamRefreshNowButton"
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        anchors.margins: Theme.cardPadding
                        text: "Atualizar agora"
                        enabled: root.viewModel.actions.workflows.samRefreshEnabled && !root.viewModel.actions.workflows.running
                        implicitWidth: 140
                        onClicked: root.viewModel.actions.workflows.refreshSamNow()
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true

                Item {
                    Layout.fillWidth: true
                }

                ActionButton {
                    text: "Fechar"
                    implicitWidth: 104
                    onClicked: root.close()
                }
            }
        }
    }
}
