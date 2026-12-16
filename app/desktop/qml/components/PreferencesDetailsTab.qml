// Detalhes tab of Preferencias: the options and the width of the details panel, the columns of
// the compact fields, and the order and the shown fields in the tab itself (owner 2026-12-03,
// A24), the standard fields and the compact ones apart. Each change is a draft until "Aplicar"
// (owner 2026-12-07, P154 questionnaire 4).
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

Rectangle {
    id: root
    required property var viewModel
    // While the details follow the window the width shown is the one the share gives now.
    readonly property int detailsCurrentWidth: root.viewModel.ui.detailsWidthFollowsWindow ? root.viewModel.ui.detailsPreferredWidth : root.viewModel.ui.detailsPanelWidth
    readonly property int detailsWidthMin: root.viewModel.ui.detailsMinimumWidth
    readonly property int detailsWidthMax: root.viewModel.ui.detailsMaximumWidth
    readonly property string detailsWidthHelp: "Largura do painel de detalhes, em pixels: de " + root.detailsWidthMin + " a " + root.detailsWidthMax + " nesta janela (nunca mais que metade dela). Arrastar a divisória entre os detalhes e os filtros também grava a largura. Com \"Largura dos detalhes\" em \"Proporção da janela\" a largura vira uma proporção da janela."
    readonly property var yesNoLabels: ["Não", "Sim"]
    // The stored columns of the compact fields (0: the panel width chooses) behind the last three
    // choices of "Campos", in the same order.
    readonly property var compactColumnOptions: [0, 2, 3]
    // Owner 2026-12-16 (P179 (2)): all seven controls use Theme.settingsBoxWidth, so the two
    // long left labels wrap cleanly to keep both columns inside the 800 px window on every OS.
    readonly property int leftLabelMaxWidth: Math.round(136 * Math.max(1, Theme.fontScale))
    readonly property int leftLabelMinWidth: Math.round(105 * Math.max(1, Theme.fontScale))
    readonly property int rightLabelsWidth: Math.ceil(Math.max(widthModeLabel.implicitWidth, widthLabel.implicitWidth, widthShareLabel.implicitWidth))
    readonly property int rightUnitsWidth: Math.ceil(Math.max(widthUnitLabel.implicitWidth, widthShareUnitLabel.implicitWidth))
    readonly property int leftLabelWidth: Math.min(root.leftLabelMaxWidth, Math.max(root.leftLabelMinWidth, Math.floor(optionsContent.width - 2 * Theme.settingsBoxWidth - root.rightLabelsWidth - root.rightUnitsWidth - 4 * Theme.gap) - 1))
    // Room between the left and right halves; shrinks only when a wider OS font needs it.
    readonly property int fullPartsGap: 2 * Theme.cardPadding - Theme.gap
    readonly property int gridBaseWidth: Math.ceil(Math.max(showDetailsLabel.implicitWidth, fieldsLabel.implicitWidth, root.leftLabelWidth)) + 2 * Theme.settingsBoxWidth + root.rightLabelsWidth + root.rightUnitsWidth + 4 * Theme.gap
    readonly property int partsGap: Math.max(0, Math.min(root.fullPartsGap, Math.floor(optionsContent.width - root.gridBaseWidth)))

    color: Theme.surface
    border.color: Theme.border
    radius: Theme.radius

    ColumnLayout {
        id: optionsContent

        anchors.fill: parent
        anchors.margins: Theme.cardPadding
        spacing: Theme.cardGap

        // Owner 2026-12-09: what is shown at the left, the width of the panel at the right ("usou
        // as duas opcoes que se referem aos detalhes de largura e proporcao e acompanhar janela na
        // coluna da direita mantendo mostrar detalhes diagrama na esquerda"). One letter on every
        // line. Owner 2026-12-10 (P158 h, H3): every option a selection box, name left and box
        // right ("Sim/Nao nas tres primeiras; as duas que travam viram uma escolha so cada"):
        // "Campos" holds the compact switch and its columns, "Largura dos detalhes" the share
        // switch, and both number boxes stay open. Claude choices, not asked to the owner: one
        // grid, so the lines of both sides share their heights; "Campos" reaching under the width
        // part, which has no fourth line, so its long texts keep the window as wide as before; the
        // Nao/Sim boxes as wide as the number boxes; two cards' padding between the parts; "px"
        // after the width.
        GridLayout {
            id: optionsGrid
            objectName: "detailsOptionsGrid"
            columns: 5
            columnSpacing: Theme.gap
            rowSpacing: Theme.gap

            SettingsLabel {
                id: showDetailsLabel
                text: "Mostrar detalhes"
            }
            AppComboBox {
                objectName: "detailsVisibleCombo"
                Layout.preferredWidth: Theme.settingsBoxWidth
                model: root.yesNoLabels
                currentIndex: root.viewModel.ui.detailsVisible ? 1 : 0
                onActivated: index => root.viewModel.ui.detailsVisible = index === 1
            }
            // The share of the window or the width in pixels; the details follow the window
            // with the share.
            SettingsLabel {
                id: widthModeLabel
                objectName: "detailsWidthModeLabel"
                Layout.leftMargin: root.partsGap
                text: "Largura dos detalhes"
            }
            AppComboBox {
                id: widthModeCombo
                objectName: "detailsWidthModeCombo"
                Layout.columnSpan: 2
                Layout.preferredWidth: Theme.settingsBoxWidth
                model: ["Fixa em px", "Proporção da janela"]
                currentIndex: root.viewModel.ui.detailsWidthFollowsWindow ? 1 : 0
                ToolTip.visible: hovered
                ToolTip.text: "Proporção da janela: os detalhes ocupam essa porcentagem da janela e mudam de largura junto com ela. Fixa em px: ficam com a largura em pixels."
                ToolTip.delay: 500
                onActivated: index => root.viewModel.ui.detailsWidthFollowsWindow = index === 1
            }

            // Owner 2026-12-01 (lot E): only the details panel of the main window.
            SettingsLabel {
                Layout.preferredWidth: root.leftLabelWidth
                Layout.maximumWidth: root.leftLabelWidth
                wrapMode: Text.WordWrap
                text: "Diagrama de relações aberto ao iniciar"
            }
            AppComboBox {
                objectName: "detailsRelationsShownCheck"
                Layout.preferredWidth: Theme.settingsBoxWidth
                model: root.yesNoLabels
                currentIndex: root.viewModel.ui.detailsRelationsShown ? 1 : 0
                onActivated: index => root.viewModel.ui.detailsRelationsShown = index === 1
            }
            SettingsLabel {
                id: widthLabel
                objectName: "detailsWidthLabel"
                Layout.leftMargin: root.partsGap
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
                objectName: "detailsWidthInput"
                from: root.detailsWidthMin
                to: root.detailsWidthMax
                modelValue: root.detailsCurrentWidth
                stepSize: 5
                Layout.preferredWidth: Theme.settingsNumberWidth
                ToolTip.visible: hovered
                ToolTip.text: root.detailsWidthHelp
                ToolTip.delay: 500
                onValueModified: root.viewModel.ui.detailsPanelWidth = value
            }
            SettingsLabel {
                id: widthUnitLabel
                text: "px"
                color: Theme.mutedText
            }

            SettingsLabel {
                Layout.preferredWidth: root.leftLabelWidth
                Layout.maximumWidth: root.leftLabelWidth
                wrapMode: Text.WordWrap
                text: "Diagrama de relações abaixo dos campos"
            }
            AppComboBox {
                objectName: "detailsRelationsBelowCheck"
                Layout.preferredWidth: Theme.settingsBoxWidth
                model: root.yesNoLabels
                currentIndex: root.viewModel.ui.detailsRelationsBelow ? 1 : 0
                onActivated: index => root.viewModel.ui.detailsRelationsBelow = index === 1
            }
            // Item 15 (a): the width as a share of the window, so it grows and shrinks with it.
            SettingsLabel {
                id: widthShareLabel
                objectName: "detailsWidthShareLabel"
                Layout.leftMargin: root.partsGap
                text: "Proporção detalhes"
            }
            // Shows the share the details take now, also with the width fixed in pixels; a
            // share typed there is a share of the window (details_panel_width_percent above 0).
            AppSpinBox {
                objectName: "detailsWidthPercentInput"
                from: 1
                to: root.viewModel.ui.detailsMaximumWidthPercent
                modelValue: root.viewModel.ui.detailsWidthShare
                Layout.preferredWidth: Theme.settingsNumberWidth
                onValueModified: root.viewModel.ui.detailsPanelWidthPercent = value
            }
            SettingsLabel {
                id: widthShareUnitLabel
                text: "% da janela"
                color: Theme.mutedText
            }

            // Owner 2026-12-08 (questionnaire 11): the columns of the compact grid; they change
            // nothing in the standard fields. "Padrao" keeps the columns chosen before.
            SettingsLabel {
                id: fieldsLabel
                text: "Campos"
            }
            AppComboBox {
                id: fieldsCombo
                objectName: "detailsFieldsCombo"
                Layout.preferredWidth: Theme.settingsBoxWidth
                model: ["Padrão", "Compactos (automático)", "Compactos (2 colunas)", "Compactos (3 colunas)"]
                currentIndex: root.viewModel.ui.detailsCompactFields ? 1 + Math.max(0, root.compactColumnOptions.indexOf(root.viewModel.ui.detailsCompactColumns)) : 0
                onActivated: function (index) {
                    if (index > 0)
                        root.viewModel.ui.detailsCompactColumns = root.compactColumnOptions[index - 1];
                    root.viewModel.ui.detailsCompactFields = index > 0;
                }
            }
        }

        // Which order the list below edits: the standard fields or the compact ones. It opens on
        // the kind in use; a click on the other one keeps it. Claude reading of owner rule
        // 2026-12-08 (questionnaire item 10, standard tabs, asked for the Analyses window);
        // applying it to Preferences is a Claude choice, not asked to the owner: the tabs of the
        // details panel.
        BrowserTabBar {
            id: fieldOrderKind
            objectName: "preferencesFieldOrderKind"
            Layout.fillWidth: true
            // Owner 2026-12-09: keep the sub-tab bar the exact same height as the main tab bar.
            Layout.preferredHeight: Theme.tabHeight
            Layout.minimumHeight: Theme.tabHeight
            Layout.maximumHeight: Theme.tabHeight
            currentIndex: root.viewModel.ui.detailsCompactFields ? 1 : 0
            titles: ["Campos padrão", "Campos compactos"]
        }

        DetailsFieldOrderList {
            objectName: "preferencesFieldOrderList"
            Layout.fillWidth: true
            Layout.fillHeight: true
            ui: root.viewModel.ui
            compact: fieldOrderKind.currentIndex === 1
        }
    }
}
