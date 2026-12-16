pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

// Execution week filter. Writes only to the dedicated executionWeekStart/End
// contract fields (NOT to the shared weekColumnKey/yearFilter/weekFilter)
// so it never collides with the Planned card. Inputs are YYYYWW (AAAAASS).
// Rule: if "De" is set and "Ate" is empty, the apply pre-fills Ate with the
// current ISO week before submitting; the visible field stays empty.
FilterCard {
    id: root
    required property var week
    required property real cardWidth
    required property real cardHeight
    signal applyRequested
    property string rangeStartDraft: root.week.executionWeekStartFilter
    property string rangeEndDraft: root.week.executionWeekEndFilter
    // Card id (ColumnCatalog::advancedFilterCardKeys) and title, as the card selector lists it.
    readonly property string key: "week_execution"
    readonly property string label: "Execução (AnoSemana)"
    // The name in front of the fields: a placeholder would vanish with the typed weeks.
    readonly property string labelShort: "Execução"
    readonly property bool filterActive: root.week.executionWeekStartFilter.length > 0 || root.week.executionWeekEndFilter.length > 0
    readonly property real nameImplicitWidth: cardLabel.implicitWidth
    // The whole name and, while a range is applied, that range (it had a label of its own).
    readonly property string fieldTip: root.filterActive ? root.label + "\n" + root.week.executionWeekStartFilter + (root.week.executionWeekEndFilter.length > 0 ? ".." + root.week.executionWeekEndFilter : "+") : root.label

    width: cardWidth
    height: cardHeight
    color: "transparent"
    border.color: "transparent"

    // A tab switch hands over another week object: drop the old tab's typed drafts.
    onWeekChanged: {
        root.rangeStartDraft = root.week.executionWeekStartFilter;
        root.rangeEndDraft = root.week.executionWeekEndFilter;
    }

    // A field whose bound is applied takes the look of an included state shortcut
    // (PagerQuickFilters.qml): accent fill, strong accent border and readable text.
    function fieldBorder(valid, control) {
        if (!valid)
            return Theme.danger;
        if (control.applied)
            return Theme.accentStrong;
        return control.activeFocus ? Theme.accent : Theme.border;
    }

    function submit() {
        // Capture both drafts first: each setter emits changed() synchronously and
        // the Connections handler below rewrites the unfocused drafts.
        const start = root.rangeStartDraft;
        const end = root.rangeEndDraft;
        if (!root.week.isYearWeekValid(start) || !root.week.isYearWeekValid(end))
            return;
        root.week.executionWeekEndFilter = start.length > 0 && end.length === 0 ? String(root.week.currentYearWeek()) : end;
        root.week.executionWeekStartFilter = start;
        root.applyRequested();
    }

    Connections {
        target: root.week

        function onChanged() {
            if (!rangeStartField.activeFocus)
                root.rangeStartDraft = root.week.executionWeekStartFilter;
            if (!rangeEndField.activeFocus)
                root.rangeEndDraft = root.week.executionWeekEndFilter;
        }
    }

    // One line: the short name, the two fields and the clear button (owner mockup, AreasLab
    // section 9); the applied range goes to the tooltip of the fields (owner 2026-12-04).
    RowLayout {
        anchors.fill: parent
        spacing: Theme.spacingSm

        Label {
            id: cardLabel
            objectName: "advancedFilterLabel_" + root.key
            text: root.labelShort
            color: Theme.text
            font.pixelSize: Theme.fontSizeBody
        }

        AppTextField {
            id: rangeStartField
            readonly property bool applied: root.week.executionWeekStartFilter.length > 0
            objectName: "executionWeekStartField"
            Layout.minimumWidth: 70
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.filterRowHeight
            placeholderText: "De"
            text: root.rangeStartDraft
            color: rangeStartField.applied ? Theme.readableText(Theme.accent, Theme.accentText) : Theme.text
            inputMethodHints: Qt.ImhDigitsOnly
            ToolTip.visible: rangeStartField.hovered
            ToolTip.text: root.fieldTip
            ToolTip.delay: 0
            onTextEdited: root.rangeStartDraft = text
            onAccepted: root.submit()
            background: Rectangle {
                color: rangeStartField.applied ? Theme.accent : Theme.panelRaised
                border.color: root.fieldBorder(rangeStartField.text.length === 0 || root.week.isYearWeekValid(rangeStartField.text), rangeStartField)
                border.width: 1
                radius: Theme.radius
            }
        }

        AppTextField {
            id: rangeEndField
            readonly property bool applied: root.week.executionWeekEndFilter.length > 0
            objectName: "executionWeekEndField"
            Layout.minimumWidth: 70
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.filterRowHeight
            placeholderText: "Até"
            text: root.rangeEndDraft
            color: rangeEndField.applied ? Theme.readableText(Theme.accent, Theme.accentText) : Theme.text
            inputMethodHints: Qt.ImhDigitsOnly
            ToolTip.visible: rangeEndField.hovered
            ToolTip.text: root.fieldTip
            ToolTip.delay: 0
            onTextEdited: root.rangeEndDraft = text
            onAccepted: root.submit()
            background: Rectangle {
                color: rangeEndField.applied ? Theme.accent : Theme.panelRaised
                border.color: root.fieldBorder(rangeEndField.text.length === 0 || root.week.isYearWeekValid(rangeEndField.text), rangeEndField)
                border.width: 1
                radius: Theme.radius
            }
        }

        // Owner 2026-12-16: reserve the "..." column of AdvancedTextFilterCard so the end field
        // aligns with text cards, while the clear button stays in the last column when active.
        Item {
            Layout.preferredWidth: Theme.iconBoxSmall
            Layout.preferredHeight: Theme.iconBoxSmall
            Accessible.ignored: true
        }

        IconButton {
            objectName: "executionWeekClearButton"
            visible: root.filterActive
            symbol: "close"
            hint: "Limpar Execução"
            small: true
            Accessible.name: "Limpar filtro de semana de execução"
            onClicked: {
                root.rangeStartDraft = "";
                root.rangeEndDraft = "";
                root.week.executionWeekStartFilter = "";
                root.week.executionWeekEndFilter = "";
                root.applyRequested();
            }
        }
    }
}
