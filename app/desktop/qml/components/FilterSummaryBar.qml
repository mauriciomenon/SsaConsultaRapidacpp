// Summary bar of the active filters: a removable tag per search term and filter, and a button
// that clears them all.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

Rectangle {
    id: root
    required property var filterViewModel
    required property string searchText
    property bool framed: true
    // Density of the bar: the clear button has the box of the icon buttons beside the search.
    property string density: "normal"
    // Labels of the search terms ("contem X", "exclui X"); text without any term keeps one tag.
    property var searchTerms: []
    signal clearSearchRequested
    signal removeSearchTermRequested(int index)
    signal clearAllRequested

    readonly property string trimmedSearchText: searchText.trim()
    readonly property bool hasSearch: trimmedSearchText.length > 0
    readonly property int searchTagCount: searchTerms.length > 0 ? searchTerms.length : hasSearch ? 1 : 0
    readonly property bool hasFilterEntries: filterViewModel.activeFilterEntries.length > 0
    readonly property bool hasActiveExclusion: filterViewModel.excludeScaSesSte
    // Mirrors Python filtersSummaryFrame active_state: any search, chip, or SCA/SES/STE exclusion.
    readonly property bool hasAnyActive: hasSearch || hasFilterEntries || hasActiveExclusion
    readonly property bool hasExclusionFilter: filterViewModel.hasExclusionFilter
    readonly property int activeTagCount: filterViewModel.activeFilterEntries.length + searchTagCount + (hasActiveExclusion ? 1 : 0)
    readonly property bool compact: activeTagCount >= 2
    readonly property color filterAccent: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.26)
    readonly property int frameBorderWidth: hasAnyActive && hasExclusionFilter ? Theme.summaryBorderWidthExcluded : Theme.summaryBorderWidth
    readonly property color frameBorderColor: hasAnyActive ? Theme.accent : Theme.borderSoft
    // Owner 2026-12-03: the scroll bar and its room below the tags exist only while the tags do
    // not fit the width; the room keeps the bar from covering their text.
    readonly property bool tagsOverflow: hasAnyActive && !tagsFit
    readonly property real scrollBarHeight: summaryScroller.ScrollBar.horizontal.implicitHeight
    readonly property real scrollBarReserve: tagsOverflow ? scrollBarHeight : 0
    readonly property real tagAreaHeight: height - scrollBarReserve
    // Owner 2026-12-04: each tag is as wide as its text, its remove mark right after the text
    // (the tags no longer stretch to fill the bar).
    readonly property bool tagsFit: {
        let count = 0;
        let totalWidth = 0;
        for (let index = 0; index < summaryTags.children.length; ++index) {
            const child = summaryTags.children[index];
            if (child.visible && child.naturalWidth !== undefined) {
                totalWidth += Number(child.naturalWidth);
                ++count;
            }
        }
        return count > 0 && totalWidth + (count - 1) * Theme.summaryTagSpacing <= summaryScroller.availableWidth;
    }

    // Python _apply_frame_style: idle = input/panel border, active = accent.
    // Exclusion (!) uses double border width; drawn inside bounds (no layout shift).
    color: "transparent"
    border.width: framed ? frameBorderWidth : 0
    border.color: frameBorderColor
    radius: Theme.radius
    clip: false

    Row {
        id: tagGroup
        anchors.left: parent.left
        anchors.leftMargin: Theme.summaryLeftMargin
        anchors.verticalCenter: parent.verticalCenter
        height: parent.height
        spacing: Theme.summaryTagSpacing

        // Owner 2026-12-04: the box and the drawing of the undo button above it.
        IconButton {
            id: clearSummaryButton
            objectName: "clearSummaryButton"
            y: Math.round((root.tagAreaHeight - height) / 2)
            symbol: "close"
            hint: "Limpar filtros"
            density: root.density
            enabled: root.hasAnyActive
            Accessible.name: "Limpar todos os filtros"
            onClicked: root.clearAllRequested()
        }

        Label {
            visible: !root.hasAnyActive
            height: root.tagAreaHeight
            text: qsTr("Nenhum filtro ativo")
            color: Theme.mutedText
            font.pixelSize: Theme.fontSizeLabel
            elide: Text.ElideRight
            verticalAlignment: Text.AlignVCenter
        }

        ScrollView {
            id: summaryScroller
            objectName: "summaryTagScroller"
            visible: root.hasAnyActive
            readonly property int maxAvailableWidth: Math.max(Theme.summaryMinWidth, root.width - clearSummaryButton.width - tagGroup.spacing - Theme.summaryClearButtonOffset)
            width: maxAvailableWidth
            height: parent.height
            bottomPadding: root.scrollBarReserve
            clip: true
            contentHeight: availableHeight
            contentWidth: summaryTags.width
            ScrollBar.vertical.policy: ScrollBar.AlwaysOff
            ScrollBar.horizontal.policy: root.tagsOverflow ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff

            RowLayout {
                id: summaryTags
                // As wide as the tags: a wider layout would spread them apart.
                width: implicitWidth
                height: summaryScroller.availableHeight
                spacing: Theme.summaryTagSpacing

                Repeater {
                    model: root.searchTerms

                    delegate: SummaryTag {
                        required property string modelData
                        required property int index
                        objectName: "searchTermTag"
                        text: "Busca: " + modelData
                        tooltipText: "Busca: " + modelData
                        compact: root.compact
                        tagAccent: root.filterAccent
                        onRemoveRequested: root.removeSearchTermRequested(index)
                    }
                }

                SummaryTag {
                    visible: root.hasSearch && root.searchTerms.length === 0
                    text: "Busca: '" + root.trimmedSearchText + "'"
                    tooltipText: root.trimmedSearchText
                    compact: root.compact
                    tagAccent: root.filterAccent
                    onRemoveRequested: root.clearSearchRequested()
                }

                SummaryTag {
                    visible: root.hasActiveExclusion
                    text: "Exc: " + root.filterViewModel.excludedStatusCodesText
                    tooltipText: "Excluindo " + root.filterViewModel.excludedStatusCodesText
                    compact: root.compact
                    tagAccent: root.filterAccent
                    onRemoveRequested: {
                        root.filterViewModel.excludeScaSesSte = false;
                    }
                }

                Repeater {
                    model: root.filterViewModel.activeFilterEntries

                    delegate: SummaryTag {
                        required property var modelData
                        text: modelData.text
                        tooltipText: modelData.text
                        compact: root.compact
                        tagAccent: root.filterAccent
                        onRemoveRequested: root.filterViewModel.removeActiveFilter(modelData)
                    }
                }
            }
        }
    }
}
