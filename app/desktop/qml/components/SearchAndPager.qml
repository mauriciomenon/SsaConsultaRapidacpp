// Top bar of a search: general search field with undo, clear and apply, current week and SSA
// count, import, preferences, theme and new tab buttons, the filter summary, the saved filters
// and the pager row.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

Rectangle {
    id: root
    required property var viewModel
    required property var preferenceFlow
    property string density: "normal"
    property string currentWeekText: ""
    property string ssaCountText: ""
    property bool newSearchEnabled: false
    property bool importEnabled: true
    property bool preferencesEnabled: true
    // The Filtros menu, switched apart from Preferencias and the theme button.
    property bool savedFiltersEnabled: true
    readonly property var filterViewModel: viewModel.filters
    readonly property int compactControlHeight: Theme.densityValue(root.density, 24, 28, 32)
    // Owner 2026-12-04: the search field and the applied filters bar have one height.
    readonly property int barHeight: Theme.densityValue(root.density, 30, 34, 38)
    readonly property int appliedFilterInset: 3
    readonly property int searchGroupMinWidth: 260
    readonly property int searchInputMinWidth: 120
    signal newSearchRequested
    signal importRequested
    signal preferencesRequested
    signal themeDialogRequested
    signal exportRequested
    signal exportFiltersRequested
    signal importFiltersRequested
    focus: true

    function focusSearchInput() {
        if (root.visible) {
            searchInput.forceActiveFocus();
        }
    }

    function openSaveFilterDialog() {
        savedFilterControls.openSaveFilterDialog();
    }

    Component.onCompleted: Qt.callLater(root.focusSearchInput)
    onVisibleChanged: {
        if (visible) {
            Qt.callLater(root.focusSearchInput);
        }
    }

    // Owner 2026-12-03: the fixed height counts the scroll bar room under the applied filters;
    // while they fit the width, that room goes to the table below. Owner 2026-12-04: 6 px more
    // for the search field as tall as the applied filters bar.
    Layout.preferredHeight: Theme.densityValue(root.density, 132, 148, 164) - filterSummary.scrollBarHeight + filterSummary.scrollBarReserve
    color: Theme.surface
    border.color: Theme.border
    radius: Theme.radius

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.densityValue(root.density, 6, 8, 10)
        spacing: Theme.densityValue(root.density, 5, Theme.gap, 10)

        RowLayout {
            Layout.fillWidth: true
            spacing: 0

            // Owner 2026-12-04: the search is a field (filled box, accent border while typing);
            // the applied filters bar under it only shows tags and has no fill.
            Rectangle {
                id: searchGroup
                objectName: "mainSearchGroup"
                Layout.fillWidth: true
                Layout.minimumWidth: root.searchGroupMinWidth
                Layout.preferredHeight: root.barHeight
                color: Theme.panelRaised
                border.color: searchInput.activeFocus ? Theme.accent : Theme.border
                radius: Theme.radius

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.spacingSm
                    anchors.rightMargin: Theme.spacingSm
                    spacing: 2

                    // Owner 2026-12-04: the drawings and the box of the icon buttons, as the
                    // clear button of the applied filters under it.
                    IconButton {
                        objectName: "mainUndoButton"
                        symbol: "undo"
                        hint: "Desfazer"
                        density: root.density
                        enabled: root.viewModel.canUndoFilters
                        onClicked: root.viewModel.undoFilters()
                    }
                    AppTextField {
                        id: searchInput
                        objectName: "mainSearchInput"
                        Layout.fillWidth: true
                        Layout.minimumWidth: root.searchInputMinWidth
                        implicitHeight: root.barHeight - 2
                        text: root.viewModel.search.text
                        placeholderText: "Buscar"
                        placeholderTextColor: Theme.mutedText
                        font.pixelSize: Theme.fontSizeBody
                        background: Rectangle {
                            color: "transparent"
                            border.width: 0
                        }
                        onTextEdited: root.viewModel.search.edit(text)
                        onAccepted: root.viewModel.search.apply()
                    }
                    IconButton {
                        objectName: "mainClearButton"
                        symbol: "backspace"
                        hint: "Limpar"
                        density: root.density
                        onClicked: root.viewModel.search.clear()
                    }
                    IconButton {
                        objectName: "mainApplyButton"
                        symbol: "enter"
                        hint: "Aplicar"
                        density: root.density
                        onClicked: root.viewModel.search.apply()
                    }
                }
            }
            // Owner 2026-12-04: the week, the SSA count and the import button stand a comfortable
            // theme room apart, the week in the font of the count.
            Label {
                objectName: "mainWeekLabel"
                Layout.leftMargin: Theme.spacingLg
                Layout.preferredHeight: root.compactControlHeight
                text: root.currentWeekText
                color: Theme.accent
                font.pixelSize: Theme.fontSizeTitle
                font.weight: Font.DemiBold
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                ToolTip.visible: weekHover.hovered
                ToolTip.text: "Semana atual"
                ToolTip.delay: Theme.toolTipDelayMs

                HoverHandler {
                    id: weekHover
                }
            }
            Row {
                // Owner 2026-12-03: the same theme gap on both sides of the SSA count.
                Layout.leftMargin: Theme.spacingLg
                Layout.preferredHeight: root.compactControlHeight
                spacing: Theme.spacingSm

                // Whole-pixel widths: the layout rounds the Row up, so a fractional glyph width
                // would shift the next control by a pixel on macOS.
                Label {
                    objectName: "mainSsaCountLabel"
                    width: Math.ceil(implicitWidth)
                    height: parent.height
                    text: root.ssaCountText
                    color: Theme.accent
                    font.pixelSize: Theme.fontSizeTitle
                    font.weight: Font.DemiBold
                    verticalAlignment: Text.AlignVCenter
                }
                Label {
                    objectName: "mainSsaCountSuffixLabel"
                    width: Math.ceil(implicitWidth)
                    height: parent.height
                    text: "SSAs"
                    color: Theme.accent
                    font.pixelSize: Theme.fontSizeTitle
                    font.weight: Font.Normal
                    verticalAlignment: Text.AlignVCenter
                }
            }
            // Owner 2026-12-04: icons with a hint in place of boxes with text.
            IconButton {
                id: importButton
                objectName: "mainImportXlsxButton"
                Layout.leftMargin: Theme.spacingLg
                // Owner 2026-12-09: the arrow of the import points up ("a seta e PARA CIMA").
                // Owner 2026-12-16 reversed it: "eu estava errado, realmente o icone svg para
                // importacao deve ser um icone para baixo e nao para cima".
                symbol: "download"
                hint: "Importar XLSX"
                density: root.density
                enabled: root.importEnabled
                onClicked: root.importRequested()
            }
            IconButton {
                objectName: "mainPreferencesButton"
                Layout.leftMargin: Theme.gap
                symbol: "settings"
                hint: "Preferências"
                density: root.density
                enabled: root.preferencesEnabled
                onClicked: root.preferencesRequested()
            }
            // Owner 2026-12-03: the icon button box with a sample of the theme color in place of
            // a drawing.
            IconButton {
                objectName: "mainThemeButton"
                enabled: root.preferencesEnabled
                Layout.leftMargin: Theme.gap
                density: root.density
                hint: "Tema"
                Accessible.name: "Selecionar tema"
                onClicked: root.themeDialogRequested()

                Rectangle {
                    objectName: "mainThemeColorSample"
                    anchors.centerIn: parent
                    width: Theme.iconSize
                    height: Theme.iconSize
                    radius: Theme.radius
                    color: Theme.accent
                    border.color: Theme.border
                }
            }
            ActionButton {
                objectName: "mainNewSearchTabButton"
                // Owner 2026-12-03: "+ Aba" right of the theme button, no longer beside "SSAs".
                Layout.leftMargin: Theme.gap
                Layout.minimumWidth: implicitWidth
                text: "+ Aba"
                secondary: true
                enabled: root.newSearchEnabled
                padding: Theme.spacingMd
                font.pixelSize: Theme.fontSizeLabel
                implicitWidth: implicitContentWidth + leftPadding + rightPadding
                // As tall as the icon buttons beside it.
                implicitHeight: importButton.box
                Accessible.name: "Abrir pesquisa em nova aba"
                ToolTip.visible: hovered
                ToolTip.text: "Nova aba"
                ToolTip.delay: Theme.toolTipDelayMs
                onClicked: root.newSearchRequested()
            }
        }

        Rectangle {
            id: appliedFilterBar
            objectName: "mainAppliedFilterBar"
            Layout.fillWidth: true
            Layout.preferredHeight: root.barHeight + filterSummary.scrollBarReserve
            color: "transparent"
            // No frame while nothing is applied: only the field above takes typing. The accent
            // frame marks applied filters.
            border.width: filterSummary.hasAnyActive ? filterSummary.frameBorderWidth : 0
            border.color: filterSummary.frameBorderColor
            radius: Theme.radius

            RowLayout {
                id: appliedFilterRow
                anchors.fill: parent
                anchors.margins: root.appliedFilterInset
                spacing: Theme.gap

                FilterSummaryBar {
                    id: filterSummary
                    objectName: "mainFilterSummary"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    framed: false
                    density: root.density
                    filterViewModel: root.filterViewModel
                    searchText: root.viewModel.search.text
                    searchTerms: root.viewModel.search.termLabels ?? []
                    onClearSearchRequested: root.viewModel.search.clear()
                    onRemoveSearchTermRequested: index => root.viewModel.search.removeTerm(index)
                    onClearAllRequested: {
                        root.viewModel.search.text = "";
                        root.filterViewModel.resetFilters();
                    }
                }

                SavedFilterControls {
                    id: savedFilterControls
                    enabled: root.savedFiltersEnabled
                    // The height of the tag area, centered in the box also while the scroll bar
                    // takes room under the tags. From the row, not from the summary: the summary
                    // grows with this height, and the box stayed tall once the tags fit again.
                    Layout.preferredHeight: appliedFilterRow.height - filterSummary.scrollBarReserve
                    Layout.alignment: Qt.AlignVCenter
                    Layout.preferredWidth: Theme.filtersButtonWidth
                    Layout.maximumWidth: Theme.filtersButtonWidth
                    viewModel: root.viewModel
                    filterViewModel: root.filterViewModel
                    preferenceFlow: root.preferenceFlow
                    density: root.density
                    inlineSavedFilters: false
                    onExportRequested: root.exportRequested()
                    onExportFiltersRequested: root.exportFiltersRequested()
                    onImportFiltersRequested: root.importFiltersRequested()
                }
            }
        }

        PagerQuickFilters {
            objectName: "mainPagerRow"
            Layout.fillWidth: true
            viewModel: root.viewModel
            filterViewModel: root.filterViewModel
        }
    }
}
