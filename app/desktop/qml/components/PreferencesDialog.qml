// Preferences window with tabs for appearance, details, table columns, advanced filter cards,
// spreadsheet import, SAM refresh and the global defaults; each option tab is a file of its own.
// The footer saves or reads the user's default and applies or discards the changes.
// Behavior contract: docs/contracts/gui-behavior.md.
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
    // The columns of that search tab and the flow that applies them.
    required property var columns
    required property var columnFlow
    // Cards of the advanced filter panel ([{key, label}]) and the keys it shows now.
    property var advancedCardChoices: []
    property var advancedShownKeys: []
    readonly property int availableScreenWidth: Screen.desktopAvailableWidth > 0 ? Screen.desktopAvailableWidth : 1280
    readonly property int availableScreenHeight: Screen.desktopAvailableHeight > 0 ? Screen.desktopAvailableHeight : 840
    readonly property int availableScreenX: Screen.virtualX
    readonly property int availableScreenY: Screen.virtualY
    function centeredCoordinate(availableOrigin, availableSize, windowSize) {
        return availableOrigin + Math.min(Math.max(0, Math.round((availableSize - windowSize) / 2)), Math.max(0, availableSize - windowSize));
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

    // Owner 2026-12-03 (A22): every opening centers the window on the work area of the screen of
    // the main window; until then it used one screen's origin with the whole desktop's size and
    // could land on another monitor. Placed here and not bound: as bindings, x and y moved the
    // window back to the center on every resize.
    function open() {
        const owner = root.transientParent;
        const area = owner ? root.viewModel.actions.workflows.availableWindowGeometry(owner) : Qt.rect(root.availableScreenX, root.availableScreenY, root.availableScreenWidth, root.availableScreenHeight);
        root.x = root.centeredCoordinate(area.x, area.width, root.width);
        root.y = root.centeredCoordinate(area.y, area.height, root.height);
        root.show();
        root.raise();
        root.requestActivate();
    }

    // gui-behavior.md: closing without applying discards the pending column edits. Owner
    // 2026-12-07 (questionnaire 4): and every option changed since the opening ("Descartar").
    onVisibleChanged: {
        if (!visible) {
            preferencesTableTab.columnList.dropPendingFilter();
            root.columnFlow.discardColumnSettings();
            root.viewModel.preferenceFlow.discardOptionsEdit();
        } else {
            root.viewModel.preferenceFlow.beginOptionsEdit();
            preferencesTableTab.columnList.applyOwnFilter();
        }
    }

    // As wide as its title: the equal split of the bar cropped the long titles over each other.
    // The title in the label size (A23): the text of FilterTabButton keeps the default font.
    component PreferencesTab: FilterTabButton {
        id: preferencesTab
        horizontalPadding: Theme.cardGap

        contentItem: Text {
            text: preferencesTab.text
            color: preferencesTab.checked ? Theme.readableText(Theme.accent, Theme.accentText) : Theme.readableText(Theme.panelRaised, Theme.text)
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeLabel
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
    }

    Rectangle {
        anchors.fill: parent
        anchors.margins: Theme.cardGap
        color: Theme.panel
        border.color: Theme.border
        border.width: 1
        radius: Theme.radius

        ColumnLayout {
            id: preferencesContent
            anchors.fill: parent
            anchors.margins: Theme.cardPadding
            spacing: Theme.cardGap

            // Owner 2026-12-07 (questionnaire 3): the tabs reach the end of the area. Each one is its
            // title plus an equal share of the free width, the last one takes the rounding rest;
            // the bar takes the width it is given and never widens the window.
            TabBar {
                id: preferencesTabs
                objectName: "preferencesTabs"
                // Not "Importacao" nor "SAM": the menu bar already has those titles.
                readonly property var titles: ["Aparencia", "Detalhes", "Tabela", "Filtros avancados", "Importar planilhas", "Atualizacao SAM", "Padroes globais"]
                readonly property real titlesWidth: {
                    let sum = 0;
                    for (let index = 0; index < count; ++index)
                        sum += itemAt(index).implicitWidth;
                    return sum;
                }
                // From the column and not from the bar: until the layout sets it, the width of the
                // bar is its implicit width, the sum of the tabs (a binding loop). The style may
                // overlap the tab frames (a negative spacing).
                readonly property real freeWidth: Math.max(0, preferencesContent.width - leftPadding - rightPadding - titlesWidth - spacing * (count - 1))

                Layout.fillWidth: true
                Layout.preferredWidth: 0
                Layout.preferredHeight: Theme.controlHeight

                Repeater {
                    model: preferencesTabs.titles

                    PreferencesTab {
                        required property string modelData
                        required property int index
                        readonly property real share: Math.floor(preferencesTabs.freeWidth / preferencesTabs.titles.length)

                        text: modelData
                        width: implicitWidth + (index === preferencesTabs.titles.length - 1 ? preferencesTabs.freeWidth - share * index : share)
                    }
                }
            }

            StackLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                currentIndex: preferencesTabs.currentIndex

                PreferencesAppearanceTab {
                    viewModel: root.viewModel
                }

                PreferencesDetailsTab {
                    viewModel: root.viewModel
                }

                PreferencesTableTab {
                    id: preferencesTableTab
                    viewModel: root.viewModel
                    browse: root.browse
                    columns: root.columns
                    columnFlow: root.columnFlow
                }

                PreferencesAdvancedFiltersTab {
                    viewModel: root.viewModel
                    cards: root.advancedCardChoices
                    shownKeys: root.advancedShownKeys
                }

                PreferencesImportTab {
                    viewModel: root.viewModel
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

                PreferencesDefaultsTab {
                    viewModel: root.viewModel
                }
            }

            // Owner 2026-12-07 (questionnaire 4): the user's default for every tab at once, then
            // apply or discard what the tabs show; the program default lives apart, in Padroes
            // globais, behind its confirmation.
            RowLayout {
                id: preferencesFooter
                // A call, not a property: read again each time a user default is saved or read.
                property bool userDefaultSaved: root.viewModel.preferenceFlow.hasAnyUserDefault()

                Layout.fillWidth: true
                spacing: Theme.gap

                Connections {
                    function onUserDefaultsChanged() {
                        preferencesFooter.userDefaultSaved = root.viewModel.preferenceFlow.hasAnyUserDefault();
                    }

                    target: root.viewModel.preferenceFlow
                }

                ActionButton {
                    objectName: "preferencesSaveUserDefault"
                    text: "Salvar como padrao"
                    secondary: true
                    onClicked: root.viewModel.preferenceFlow.saveAllAsUserDefault()
                }
                ActionButton {
                    objectName: "preferencesLoadUserDefault"
                    text: "Carregar padrao"
                    secondary: true
                    enabled: preferencesFooter.userDefaultSaved
                    onClicked: root.viewModel.preferenceFlow.restoreAllUserDefaults()
                }
                Label {
                    objectName: "preferencesDefaultsMessage"
                    Layout.fillWidth: true
                    text: root.viewModel.preferenceFlow.defaultsMessage
                    color: Theme.mutedText
                    font.pixelSize: Theme.fontSizeBody
                    horizontalAlignment: Text.AlignHCenter
                    // One line, so the footer keeps its height; a message cut here (a file path)
                    // shows whole under the mouse.
                    elide: Text.ElideRight
                    ToolTip.visible: truncated && messageHover.hovered
                    ToolTip.text: text

                    HoverHandler {
                        id: messageHover
                    }
                }
                ActionButton {
                    objectName: "preferencesDiscard"
                    text: "Descartar"
                    secondary: true
                    // Closing discards (onVisibleChanged).
                    onClicked: root.close()
                }
                ActionButton {
                    objectName: "preferencesApply"
                    text: "Aplicar"
                    onClicked: {
                        root.columnFlow.applyColumnSettings();
                        root.viewModel.preferenceFlow.applyOptionsEdit();
                        root.close();
                    }
                }
            }
        }
    }
}
