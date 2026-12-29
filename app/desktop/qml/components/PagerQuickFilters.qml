// Pager row: previous and next page, rows per page, the situation shortcut buttons that include
// or exclude a situation code, and the sector quick filter.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

Item {
    id: root
    required property var viewModel
    required property var filterViewModel

    // Room for the widest value: with a fixed width the larger letters cut the first digit.
    readonly property int pageSizeWidth: Math.max(58, Math.ceil(pageSizeBox.implicitWidth))
    readonly property int sectorFilterWidth: 104
    readonly property int sectorFilterLeftPadding: 6
    readonly property int sectorFilterRightPadding: 18
    readonly property int statusFrameHorizontalPadding: Theme.gap
    readonly property int visibleSpacingCount: quickSectorRetryButton.visible ? 6 : 5
    readonly property real minimumUnscaledWidth: previousButton.implicitWidth + nextButton.implicitWidth + root.pageSizeWidth + statusShortcutFrame.minimumFrameWidth + Math.ceil(sectorLabel.implicitWidth) + root.sectorFilterWidth + (quickSectorRetryButton.visible ? quickSectorRetryButton.implicitWidth : 0) + root.visibleSpacingCount * pagerRow.spacing
    // Owner 2026-12-15 (questionnaire item 4): one fixed zoom step only when the full row would
    // start clipping; wider windows keep scale 1.
    readonly property bool compactZoom: root.width > 0 && root.width < root.minimumUnscaledWidth
    readonly property real rowScale: root.compactZoom ? Theme.pagerRowCompactScale : 1.0

    implicitWidth: pagerRow.implicitWidth
    implicitHeight: Theme.controlHeight

    RowLayout {
        id: pagerRow
        objectName: "pagerQuickFiltersRow"
        x: 0
        y: Math.round((root.height - height * root.rowScale) / 2)
        width: root.width / root.rowScale
        height: root.height
        transformOrigin: Item.TopLeft
        scale: root.rowScale
        spacing: Theme.gap

        IconButton {
            id: previousButton
            objectName: "pagerPreviousButton"
            symbol: "chevron-left"
            hint: "Página anterior"
            enabled: root.viewModel.pageNumber > 1
            onClicked: root.viewModel.previousPage()
        }
        IconButton {
            id: nextButton
            objectName: "pagerNextButton"
            symbol: "chevron-right"
            hint: "Próxima página"
            enabled: root.viewModel.pageNumber < root.viewModel.pageCount
            onClicked: root.viewModel.nextPage()
        }
        PageSizeSpinBox {
            id: pageSizeBox
            objectName: "pagerPageSize"
            browse: root.viewModel
            Layout.preferredWidth: root.pageSizeWidth
        }
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.controlHeight

            Rectangle {
                id: statusShortcutFrame
                objectName: "statusShortcutFrame"
                readonly property int shortcutCount: root.filterViewModel.statusShortcutValues.length
                readonly property real shortcutSpacing: Theme.shortcutSpacing
                readonly property real preferredShortcutWidth: Theme.statusShortcutPreferredWidth
                readonly property real minimumShortcutWidth: Theme.statusShortcutMinWidth
                readonly property real minimumFrameWidth: shortcutCount > 0 ? minimumShortcutWidth * shortcutCount + shortcutSpacing * (shortcutCount - 1) + root.statusFrameHorizontalPadding : 0
                readonly property real fittedShortcutWidth: shortcutCount > 0 ? Math.max(minimumShortcutWidth, Math.min(preferredShortcutWidth, Math.floor((parent.width - root.statusFrameHorizontalPadding - shortcutSpacing * (shortcutCount - 1)) / shortcutCount))) : preferredShortcutWidth
                readonly property real fittedContentWidth: shortcutCount > 0 ? fittedShortcutWidth * shortcutCount + shortcutSpacing * (shortcutCount - 1) + root.statusFrameHorizontalPadding : 0
                anchors.centerIn: parent
                width: Math.min(parent.width, fittedContentWidth)
                height: Theme.controlHeight
                color: "transparent"
                border.color: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.24)
                radius: Theme.radius
                clip: true

                ScrollView {
                    id: statusShortcutScroll
                    objectName: "statusShortcutScroll"
                    anchors.fill: parent
                    anchors.margins: 2
                    clip: true
                    contentHeight: availableHeight
                    ScrollBar.vertical.policy: ScrollBar.AlwaysOff
                    ScrollBar.horizontal.policy: statusShortcutRow.width > width ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff

                    Row {
                        id: statusShortcutRow
                        objectName: "statusShortcutRow"
                        height: parent.availableHeight
                        spacing: statusShortcutFrame.shortcutSpacing

                        Repeater {
                            model: root.filterViewModel.statusShortcutValues

                            Button {
                                id: statusShortcut
                                required property string modelData
                                objectName: "statusShortcut_" + modelData
                                // Depend on a NOTIFY-backed property so this re-evaluates after
                                // toggleStatusShortcut -> synchronizeFilterState -> changed().
                                // Q_INVOKABLE alone does not invalidate the binding.
                                readonly property string statusBindingKey: root.filterViewModel.activeFilterSummary
                                // 0 = None, 1 = Included (=CODE), 2 = Excluded (!CODE).
                                readonly property int shortcutState: {
                                    void statusBindingKey;
                                    return root.filterViewModel.statusShortcutState(modelData);
                                }
                                readonly property bool included: shortcutState === 1
                                readonly property bool excluded: shortcutState === 2
                                readonly property color effectiveBackground: included ? Theme.accent : excluded ? Theme.mutedText : hovered ? Theme.accentSoft : Theme.panelRaised
                                readonly property color preferredForeground: included ? Theme.accentText : excluded ? Theme.panel : Theme.text
                                width: statusShortcutFrame.fittedShortcutWidth
                                height: Theme.statusShortcutHeight
                                text: modelData
                                checkable: false
                                padding: 0
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSizeMicro
                                font.bold: false
                                onClicked: root.filterViewModel.toggleStatusShortcut(modelData)
                                // "STE - Servico Terminado" on the first line, the click action below.
                                readonly property string statusTitle: {
                                    const description = root.filterViewModel.statusDescription(modelData);
                                    return description.length > 0 ? modelData + " - " + description : modelData;
                                }
                                // Keyboard focus shows the same tooltip; screen readers get the meaning.
                                ToolTip.visible: hovered || visualFocus
                                Accessible.name: statusTitle
                                ToolTip.text: statusTitle + "\n" + (included ? qsTr("Incluindo - clicar exclui") : excluded ? qsTr("Excluindo - clicar remove") : qsTr("Clicar para filtrar"))
                                ToolTip.delay: Theme.toolTipDelayMs

                                background: Rectangle {
                                    // Included: accent fill. Excluded: invert text/bg colors for
                                    // clear visual distinction without extra borders/danger.
                                    // None: default panel.
                                    color: statusShortcut.effectiveBackground
                                    border.color: statusShortcut.included ? Theme.accentStrong : Theme.border
                                    radius: Theme.radius
                                }

                                contentItem: Text {
                                    text: statusShortcut.text
                                    // Excluded: text color inverts to the panel (dark on light bg).
                                    color: Theme.readableText(statusShortcut.effectiveBackground, statusShortcut.preferredForeground)
                                    font.family: statusShortcut.font.family
                                    font.pixelSize: statusShortcut.font.pixelSize
                                    font.bold: statusShortcut.font.bold
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                    elide: Text.ElideRight
                                }
                            }
                        }
                    }
                }
            }
        }
        Label {
            id: sectorLabel
            text: "Setor:"
            color: Theme.readableText(Theme.surface, Theme.accent)
            font.pixelSize: Theme.fontSizeBody
            font.bold: false
            horizontalAlignment: Text.AlignRight
            verticalAlignment: Text.AlignVCenter
        }
        AppComboBox {
            id: sectorFilter

            objectName: "quickSectorFilter"
            Layout.preferredWidth: root.sectorFilterWidth
            model: root.filterViewModel.sector.selectorValues
            currentIndex: root.filterViewModel.sector.selectorIndex
            displayText: root.filterViewModel.sector.hasMultipleSectorSelections ? "..." : root.filterViewModel.sector.quickSector.length > 0 ? root.filterViewModel.sector.quickSector : "Todos"
            implicitHeight: Theme.controlHeight - 4
            leftPadding: root.sectorFilterLeftPadding
            rightPadding: root.sectorFilterRightPadding
            font.pixelSize: Theme.fontSizeMicro
            font.bold: false
            // "..." stands for several sectors: the tooltip names them (rule 39).
            ToolTip.visible: hovered && sectorFilter.ToolTip.text.length > 0
            ToolTip.text: root.filterViewModel.sector.optionsError.length > 0 ? root.filterViewModel.sector.optionsError : root.filterViewModel.sector.hasMultipleSectorSelections ? root.filterViewModel.sector.selectedSectors.join(", ") : ""
            ToolTip.delay: Theme.toolTipDelayMs
            onActivated: {
                root.filterViewModel.sector.quickSector = sectorFilter.currentText;
                root.viewModel.apply();
            }
            delegate: ItemDelegate {
                required property string modelData
                width: sectorFilter.width
                text: modelData.length === 0 ? "Todos" : modelData
            }
        }
        // The load error itself shows in the tooltip of the sector combo beside it.
        IconButton {
            id: quickSectorRetryButton
            objectName: "quickSectorRetryButton"
            visible: root.filterViewModel.sector.optionsError.length > 0
            symbol: "reload"
            hint: "Recarregar"
            Accessible.name: "Tentar carregar setores novamente"
            onClicked: root.filterViewModel.retryQuickSectorOptions()
        }
    }
}
