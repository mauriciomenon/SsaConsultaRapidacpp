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
    readonly property int tagTextSize: compact ? 11 : 12
    readonly property color filterAccent: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.26)
    readonly property int frameBorderWidth: hasAnyActive && hasExclusionFilter ? Theme.summaryBorderWidthExcluded : Theme.summaryBorderWidth
    readonly property color frameBorderColor: hasAnyActive ? Theme.accent : Theme.borderSoft
    // Room kept below the tags for the horizontal scroll bar, so it never covers their text.
    readonly property real scrollBarReserve: summaryScroller.ScrollBar.horizontal.implicitHeight
    readonly property real tagAreaHeight: height - scrollBarReserve
    // Mirror the previous bar behavior: share surplus width while natural minima fit.
    readonly property var tagMetrics: {
        const naturalWidths = [];
        for (let index = 0; index < summaryTags.children.length; ++index) {
            const child = summaryTags.children[index];
            if (child.visible && child.naturalWidth !== undefined)
                naturalWidths.push(Number(child.naturalWidth));
        }
        const count = naturalWidths.length;
        const spacingWidth = Math.max(0, count - 1) * Theme.summaryTagSpacing;
        const availableWidth = Math.max(0, summaryScroller.availableWidth - spacingWidth);
        let totalNaturalWidth = 0;
        let maximumNaturalWidth = 0;
        for (let index = 0; index < count; ++index) {
            totalNaturalWidth += naturalWidths[index];
            maximumNaturalWidth = Math.max(maximumNaturalWidth, naturalWidths[index]);
        }
        const equalWidth = count > 0 ? availableWidth / count : 0;
        const fits = count > 0 && totalNaturalWidth <= availableWidth;
        return {
            equalWidth: equalWidth,
            fits: fits,
            useEqualWidths: fits && maximumNaturalWidth <= equalWidth,
            surplusPerTag: fits ? (availableWidth - totalNaturalWidth) / count : 0
        };
    }

    function preferredWidthForTag(naturalWidth) {
        if (!tagMetrics.fits)
            return naturalWidth;
        if (tagMetrics.useEqualWidths)
            return tagMetrics.equalWidth;
        return naturalWidth + tagMetrics.surplusPerTag;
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

        ActionButton {
            id: clearSummaryButton
            y: Math.round((root.tagAreaHeight - height) / 2)
            text: "x"
            implicitWidth: Theme.summaryClearButtonWidth
            implicitHeight: root.compact ? Theme.chipHeightCompact : Theme.chipHeight
            enabled: root.hasAnyActive
            ToolTip.visible: hovered
            ToolTip.text: "Limpar filtros"
            Accessible.name: "Limpar todos os filtros"
            ToolTip.delay: 0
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
            visible: root.hasAnyActive
            readonly property int maxAvailableWidth: Math.max(Theme.summaryMinWidth, root.width - clearSummaryButton.width - tagGroup.spacing - Theme.summaryClearButtonOffset)
            width: maxAvailableWidth
            height: parent.height
            bottomPadding: root.scrollBarReserve
            clip: true
            contentHeight: availableHeight
            contentWidth: summaryTags.width
            ScrollBar.vertical.policy: ScrollBar.AlwaysOff
            ScrollBar.horizontal.policy: summaryTags.width > availableWidth ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff

            RowLayout {
                id: summaryTags
                width: Math.max(summaryScroller.availableWidth, implicitWidth)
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
                        tagTextSize: root.tagTextSize
                        preferredTagWidth: root.preferredWidthForTag(naturalWidth)
                        tagAccent: root.filterAccent
                        onRemoveRequested: root.removeSearchTermRequested(index)
                    }
                }

                SummaryTag {
                    visible: root.hasSearch && root.searchTerms.length === 0
                    text: "Busca: '" + root.trimmedSearchText + "'"
                    tooltipText: root.trimmedSearchText
                    compact: root.compact
                    tagTextSize: root.tagTextSize
                    preferredTagWidth: root.preferredWidthForTag(naturalWidth)
                    tagAccent: root.filterAccent
                    onRemoveRequested: root.clearSearchRequested()
                }

                SummaryTag {
                    visible: root.hasActiveExclusion
                    text: "Exc: " + root.filterViewModel.excludedStatusCodesText
                    tooltipText: "Excluindo " + root.filterViewModel.excludedStatusCodesText
                    compact: root.compact
                    tagTextSize: root.tagTextSize
                    preferredTagWidth: root.preferredWidthForTag(naturalWidth)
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
                        tagTextSize: root.tagTextSize
                        preferredTagWidth: root.preferredWidthForTag(naturalWidth)
                        tagAccent: root.filterAccent
                        onRemoveRequested: root.filterViewModel.removeActiveFilter(modelData)
                    }
                }
            }
        }
    }
}
