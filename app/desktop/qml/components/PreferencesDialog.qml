// Preferences window with tabs for appearance, details, table columns, advanced filter cards,
// SAM (browser and refresh), the Analises window and the other options (spreadsheet import and the
// global defaults); each option tab is a file of its own.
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
    // Owner 2026-12-09: the four commands of the footer share one width, the widest implicitWidth
    // of the group.
    readonly property int footerButtonWidth: Math.ceil(Math.max(saveDefaultButton.implicitWidth, loadDefaultButton.implicitWidth, discardButton.implicitWidth, applyButton.implicitWidth))
    property var advancedCardChoices: []
    property var advancedShownKeys: []
    // The same for the lines of the per-column filters.
    property var columnFilterChoices: []
    property var columnFilterShownKeys: []
    // The bottom band of the main window, for Aparencia (PreferencesAppearanceTab).
    property int bottomPaneShownHeight: 0
    property int bottomPaneMaximumHeight: 0
    property bool bottomPaneHeightKept: true
    readonly property int availableScreenWidth: Screen.desktopAvailableWidth > 0 ? Screen.desktopAvailableWidth : 1280
    readonly property int availableScreenHeight: Screen.desktopAvailableHeight > 0 ? Screen.desktopAvailableHeight : 840
    readonly property int availableScreenX: Screen.virtualX
    readonly property int availableScreenY: Screen.virtualY
    function centeredCoordinate(availableOrigin, availableSize, windowSize) {
        return availableOrigin + Math.min(Math.max(0, Math.round((availableSize - windowSize) / 2)), Math.max(0, availableSize - windowSize));
    }

    // Owner 2026-12-09: the tabs have one width ("devem ter sempre o mesmo tamanho") and the
    // window is no wider than it needs ("porque a janela tao larga?"). Each tab is as wide as the
    // widest title with the gap on both sides, and the window as wide as that bar (a screen too
    // narrow for it gives each tab an equal share of what it has); that the bar sets the width (it
    // is the widest content) is a design choice, measured 2026-12-09.
    // Owner 2026-12-08 (item 18): "Analises"; before "Outros", which stays last, is a design choice.
    readonly property var tabTitles: ["Aparência", "Detalhes", "Tabela", "Filtros avançados", "SAM", "Análises", "Outros"]
    // Owner 2026-12-10 (P158 i): "janela em 800px, nao adianta fixar de forma rigida porque o
    // numero de abas pode mudar. o melhor e deixar o numero dividido o mais igualmente possivel e a
    // sobra dividir ... para quem precisa ... sem exageros"; replaces the window as wide as a bar
    // of tabs of the widest title (2026-12-09). The bar is shared below; the screen still caps it.
    // 800 at the normal letter, scaled with the letter (design choice, not asked to the owner: at a
    // fixed 800 the larger letters cut "Filtros avancados" and Aparencia and Detalhes needed up to
    // 82 px more, measured 2026-12-10).
    // Design choice 2026-12-10 (owner informed): never narrower than 800 px, it grows only with
    // the larger letters; at the small letter (736 px) "Filtros avancados" had 7 px each side,
    // under the Theme.gap of the breathing-room rule.
    readonly property int windowWidth: Math.round(800 * Math.max(1, Theme.fontScale))
    // The tab whose title is the longest takes the rest of the equal split (a few px): it needs
    // room the most ("no caso atual temos somente filtros avancados"). By letters, not measured.
    readonly property int roomiestTab: tabTitles.reduce((widest, title, index) => title.length > tabTitles[widest].length ? index : widest, 0)

    title: "Preferências"
    modality: Qt.ApplicationModal
    // No minimize button: a minimized modal window leaves the main window blocked and out of reach.
    flags: Qt.Window | Qt.WindowTitleHint | Qt.WindowSystemMenuHint | Qt.WindowMaximizeButtonHint | Qt.WindowCloseButtonHint
    color: Theme.window
    // Audit 2026-12-10: the screen caps the window less Theme.windowEdgeMargin on each side, room
    // for its frame and title bar (as ThemeDialog.qml); capped at the whole work area, the footer
    // went under the taskbar of a 1366x768 laptop at 150% (910x485 logical). The width never goes
    // under 800 px (owner: "janela em 800px"): on a work area narrower than 848 px the window
    // fills it, without that room, as before (design choice, not asked to the owner).
    minimumWidth: Theme.clampedWindowDimension(availableScreenWidth, windowWidth, Math.min(availableScreenWidth, 800))
    minimumHeight: Theme.clampedWindowDimension(availableScreenHeight, 620, 0)
    width: minimumWidth
    height: Theme.clampedWindowDimension(availableScreenHeight, Math.max(620, Math.min(760, availableScreenHeight - 120)), 0)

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

    // gui-behavior.md: closing without applying discards the pending column edits. And every
    // option changed since the opening ("Descartar", owner 2026-12-07, questionnaire 4); that the
    // close does it too is a design choice 2026-12-07, kept by the owner for the loaded default on
    // 2026-12-08 (item 23).
    onVisibleChanged: {
        if (!visible) {
            preferencesAppearanceTab.dropColorTest();
            preferencesTableTab.columnList.dropPendingFilter();
            root.columnFlow.discardColumnSettings();
            root.viewModel.preferenceFlow.discardOptionsEdit();
        } else {
            root.viewModel.preferenceFlow.beginOptionsEdit();
            preferencesTableTab.columnList.applyOwnFilter();
        }
    }

    // Owner 2026-12-09 (rule 87, "Esc sai de qualquer caixa sem escolher nada"): Esc closes the
    // window as "Descartar" does, like the column window (ColumnSelectorPopup.qml). A list or a
    // question open inside the window takes the Esc first and only closes itself.
    Shortcut {
        sequence: "Esc"
        onActivated: root.close()
    }

    // As wide as its title: the equal split of the bar cropped the long titles over each other.
    // The title in the label size (A23). Assumed reading of owner rule 2026-12-08 (questionnaire
    // item 10, standard tabs, asked for the Analyses window); applying it to Preferences is a
    // design choice 2026-12-08, not asked to the owner: the face and the height of the search and
    // details tabs (TabFace, as in BrowserTabBar.qml); the Fusion tab was 21 px in a bar of 30.
    component PreferencesTab: TabButton {
        id: preferencesTab
        // Owner 2026-12-09: Theme.spacingSm padding and Theme.fontSizeBody match BrowserTabBar
        // and keep all seven equal-width tabs untruncated inside an 800 px window.
        horizontalPadding: Theme.spacingSm
        implicitHeight: Theme.tabHeight

        background: TabFace {
            active: preferencesTab.checked
            hot: preferencesTab.hovered
        }
        contentItem: Text {
            text: preferencesTab.text
            color: Theme.text
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeBody
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            // Only on a screen narrower than the bar of seven tabs: the title ends in "..."
            // inside its tab instead of over the next one.
            elide: Text.ElideRight
        }
    }

    Rectangle {
        anchors.fill: parent
        anchors.margins: Theme.dialogFrameMargin
        color: Theme.panel
        border.color: Theme.border
        border.width: 1
        radius: Theme.radius

        ColumnLayout {
            id: preferencesContent
            anchors.fill: parent
            anchors.margins: Theme.cardPadding
            spacing: Theme.cardGap

            // Owner 2026-12-07 (questionnaire 3): the tabs reach the end of the area. Owner
            // 2026-12-09: all of one width, an equal share of the bar. Owner 2026-12-10 (P158 i):
            // the bar of the 800 px window, shared equally; the tab of the longest title takes
            // the rounding rest (was the last tab). Whole pixels, so no tab border falls between
            // two pixels. The bar takes the width it is given and never widens the window.
            TabBar {
                id: preferencesTabs
                objectName: "preferencesTabs"
                // Owner 2026-12-09: "Navegador do SAM" above "Atualizacao do SAM" in one tab, "SAM";
                // "Importar planilhas" and "Padroes globais" in "Outros".
                readonly property var titles: root.tabTitles
                // From the window, whose width is known when it is made: the column has none until
                // the layout runs, and the list of the bar keeps the tabs where they were first
                // laid out when they widen afterwards (2026-12-09 they began 244 px left of the
                // bar). Not from the bar: until the layout sets it, its width is the sum of the
                // tabs (a binding loop).
                readonly property real room: root.width - 2 * (Theme.dialogFrameMargin + Theme.cardPadding) - leftPadding - rightPadding
                readonly property int share: Math.floor((room - spacing * (titles.length - 1)) / titles.length)
                readonly property real roomiestWidth: room - (share + spacing) * (titles.length - 1)

                Layout.fillWidth: true
                Layout.preferredWidth: 0
                // Owner 2026-12-09: lock the main tab bar to Theme.tabHeight.
                Layout.preferredHeight: Theme.tabHeight
                Layout.minimumHeight: Theme.tabHeight
                Layout.maximumHeight: Theme.tabHeight
                spacing: Theme.tabSpacing

                // The line under the tabs of BrowserTabBar.qml; the Fusion one followed the system
                // palette, 8 px under the tabs.
                background: Item {
                    Rectangle {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        height: 1
                        color: Theme.border
                    }
                }

                Repeater {
                    model: preferencesTabs.titles

                    PreferencesTab {
                        required property string modelData
                        required property int index

                        text: modelData
                        width: index === root.roomiestTab ? preferencesTabs.roomiestWidth : preferencesTabs.share
                    }
                }
            }

            StackLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                currentIndex: preferencesTabs.currentIndex

                PreferencesAppearanceTab {
                    id: preferencesAppearanceTab
                    viewModel: root.viewModel
                    bottomPaneShownHeight: root.bottomPaneShownHeight
                    bottomPaneMaximumHeight: root.bottomPaneMaximumHeight
                    bottomPaneHeightKept: root.bottomPaneHeightKept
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
                    columnChoices: root.columnFilterChoices
                    columnShownKeys: root.columnFilterShownKeys
                }

                PreferencesSamTab {
                    viewModel: root.viewModel
                }

                PreferencesAnalyticsTab {
                    viewModel: root.viewModel
                }

                PreferencesOtherTab {
                    viewModel: root.viewModel
                }
            }

            // Owner 2026-12-07 (questionnaire 4): the user's default, then apply or discard what
            // the tabs show; the program default lives apart, in Padroes globais, behind its
            // confirmation. One footer, with the user's default of every tab at once, is a design
            // choice 2026-12-07, not asked to the owner.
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
                    id: saveDefaultButton

                    objectName: "preferencesSaveUserDefault"
                    Layout.preferredWidth: root.footerButtonWidth
                    Layout.minimumWidth: root.footerButtonWidth
                    text: "Salvar como padrão"
                    secondary: true
                    onClicked: root.viewModel.preferenceFlow.saveAllAsUserDefault()
                }
                ActionButton {
                    id: loadDefaultButton

                    objectName: "preferencesLoadUserDefault"
                    Layout.preferredWidth: root.footerButtonWidth
                    Layout.minimumWidth: root.footerButtonWidth
                    text: "Carregar padrão"
                    secondary: true
                    enabled: preferencesFooter.userDefaultSaved
                    onClicked: root.viewModel.preferenceFlow.restoreAllUserDefaults()
                }
                Label {
                    objectName: "preferencesDefaultsMessage"
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    text: root.viewModel.preferenceFlow.defaultsMessage
                    color: Theme.mutedText
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeBody
                    horizontalAlignment: Text.AlignHCenter
                    // One line, so the footer keeps its height; a message cut here (a file path)
                    // shows whole under the mouse.
                    elide: Text.ElideRight
                    ToolTip.visible: truncated && messageHover.hovered
                    ToolTip.text: text
                    ToolTip.delay: Theme.toolTipDelayMs

                    HoverHandler {
                        id: messageHover
                    }
                }
                ActionButton {
                    id: discardButton

                    objectName: "preferencesDiscard"
                    Layout.preferredWidth: root.footerButtonWidth
                    Layout.minimumWidth: root.footerButtonWidth
                    text: "Descartar"
                    secondary: true
                    // Closing discards (onVisibleChanged).
                    onClicked: root.close()
                }
                ActionButton {
                    id: applyButton

                    objectName: "preferencesApply"
                    Layout.preferredWidth: root.footerButtonWidth
                    Layout.minimumWidth: root.footerButtonWidth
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
