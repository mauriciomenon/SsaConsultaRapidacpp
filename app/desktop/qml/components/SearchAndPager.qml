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
    // Undo, clear and apply are glyph-only: body size made the Enter arrow look short.
    readonly property int glyphButtonTextSize: Theme.densityValue(root.density, Theme.fontSizeTitle, Theme.fontSizeHeader, Theme.fontSizeHeader)
    signal newSearchRequested
    signal importRequested
    signal preferencesRequested
    signal themeDialogRequested
    signal exportRequested
    signal saveFiltersRequested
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
    // while they fit the width, that room goes to the table below.
    Layout.preferredHeight: Theme.densityValue(root.density, 126, 142, 158) - filterSummary.scrollBarHeight + filterSummary.scrollBarReserve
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

            Rectangle {
                id: searchGroup
                objectName: "mainSearchGroup"
                Layout.fillWidth: true
                Layout.minimumWidth: 260
                Layout.preferredHeight: root.compactControlHeight
                color: Theme.panelRaised
                border.color: searchInput.activeFocus ? Theme.accent : Theme.border
                radius: Theme.radius

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 1
                    anchors.rightMargin: 1
                    spacing: 2

                    ActionButton {
                        objectName: "mainUndoButton"
                        text: String.fromCharCode(0x21B6) // anticlockwise top semicircle arrow
                        enabled: root.viewModel.canUndoFilters
                        // The glyph comes from a fallback font whose width varies by platform.
                        implicitWidth: Math.max(32, Math.ceil(implicitContentWidth + leftPadding + rightPadding))
                        Layout.minimumWidth: implicitWidth
                        padding: Theme.spacingSm
                        font.pixelSize: root.glyphButtonTextSize
                        implicitHeight: root.compactControlHeight - 2
                        Accessible.name: "Desfazer"
                        ToolTip.visible: hovered
                        ToolTip.text: "Desfazer"
                        ToolTip.delay: 400
                        onClicked: root.viewModel.undoFilters()
                    }
                    AppTextField {
                        id: searchInput
                        objectName: "mainSearchInput"
                        Layout.fillWidth: true
                        Layout.minimumWidth: 120
                        implicitHeight: root.compactControlHeight - 2
                        text: root.viewModel.search.text
                        placeholderText: "Busca geral"
                        placeholderTextColor: Theme.mutedText
                        font.pixelSize: Theme.fontSizeBody
                        background: Rectangle {
                            color: "transparent"
                            border.width: 0
                        }
                        onTextEdited: root.viewModel.search.edit(text)
                        onAccepted: root.viewModel.search.apply()
                    }
                    ActionButton {
                        objectName: "mainClearButton"
                        text: String.fromCharCode(0x232B) // erase to the left
                        implicitWidth: Math.max(32, Math.ceil(implicitContentWidth + leftPadding + rightPadding))
                        Layout.minimumWidth: implicitWidth
                        padding: Theme.spacingSm
                        font.pixelSize: root.glyphButtonTextSize
                        implicitHeight: root.compactControlHeight - 2
                        Accessible.name: "Limpar"
                        ToolTip.visible: hovered
                        ToolTip.text: "Limpar"
                        ToolTip.delay: 400
                        onClicked: root.viewModel.search.clear()
                    }
                    ActionButton {
                        objectName: "mainApplyButton"
                        text: String.fromCharCode(0x23CE) // return symbol
                        // The glyph comes from a fallback font whose width varies by platform.
                        implicitWidth: Math.max(32, Math.ceil(implicitContentWidth + leftPadding + rightPadding))
                        Layout.minimumWidth: implicitWidth
                        padding: Theme.spacingSm
                        font.pixelSize: root.glyphButtonTextSize
                        implicitHeight: root.compactControlHeight - 2
                        Accessible.name: "Aplicar"
                        ToolTip.visible: hovered
                        ToolTip.text: "Aplicar"
                        ToolTip.delay: 400
                        onClicked: root.viewModel.search.apply()
                    }
                }
            }
            Label {
                objectName: "mainWeekLabel"
                Layout.leftMargin: 38
                Layout.preferredHeight: root.compactControlHeight
                text: root.currentWeekText
                color: Theme.accent
                font.pixelSize: 16
                font.weight: Font.DemiBold
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
            Row {
                // Owner 2026-12-03: the same theme gap on both sides of the SSA count.
                Layout.leftMargin: Theme.gap
                Layout.preferredHeight: root.compactControlHeight
                spacing: 4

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
            ActionButton {
                objectName: "mainImportXlsxButton"
                Layout.leftMargin: Theme.gap
                text: "Importar XLSX"
                enabled: root.importEnabled
                padding: 8
                font.pixelSize: Theme.fontSizeLabel
                implicitWidth: implicitContentWidth + leftPadding + rightPadding
                implicitHeight: root.compactControlHeight
                onClicked: root.importRequested()
            }
            ActionButton {
                objectName: "mainPreferencesButton"
                enabled: root.preferencesEnabled
                Layout.leftMargin: Theme.gap
                text: "Preferencias"
                secondary: true
                padding: 8
                font.pixelSize: Theme.fontSizeLabel
                implicitWidth: implicitContentWidth + leftPadding + rightPadding
                implicitHeight: root.compactControlHeight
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
                implicitHeight: root.compactControlHeight
                Accessible.name: "Abrir pesquisa em nova aba"
                ToolTip.visible: hovered
                ToolTip.text: "Nova aba"
                ToolTip.delay: 400
                onClicked: root.newSearchRequested()
            }
        }

        Rectangle {
            id: appliedFilterBar
            objectName: "mainAppliedFilterBar"
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.densityValue(root.density, 30, 34, 38) + filterSummary.scrollBarReserve
            color: "transparent"
            border.width: filterSummary.frameBorderWidth
            border.color: filterSummary.frameBorderColor
            radius: Theme.radius

            RowLayout {
                id: appliedFilterRow
                anchors.fill: parent
                anchors.margins: 3
                spacing: Theme.gap

                FilterSummaryBar {
                    id: filterSummary
                    objectName: "mainFilterSummary"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    framed: false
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
                    Layout.preferredWidth: 96
                    Layout.maximumWidth: 96
                    viewModel: root.viewModel
                    filterViewModel: root.filterViewModel
                    preferenceFlow: root.preferenceFlow
                    density: root.density
                    inlineSavedFilters: false
                    onExportRequested: root.exportRequested()
                    onSaveFiltersRequested: root.saveFiltersRequested()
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
