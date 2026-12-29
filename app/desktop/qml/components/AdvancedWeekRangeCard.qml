pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

// A week range filter card: the emission and execution week cards (AdvancedWeekEmissionCard.qml,
// AdvancedWeekExecutionCard.qml) were two copies of this file with other names (2026-12-16, jscpd).
// Writes only to the dedicated <weekPrefix>StartFilter/<weekPrefix>EndFilter contract fields (NOT
// to the shared weekColumnKey/yearFilter/weekFilter) so it never collides with the Planned card.
// Inputs are YYYYWW (AAAAASS). Rule: if "De" is set and "Ate" is empty, the apply pre-fills Ate
// with the current ISO week before submitting; the field shows it, unless it has the focus.
FilterCard {
    id: root
    required property var week
    required property real cardWidth
    required property real cardHeight
    // "issueWeek" or "executionWeek": names the two fields of the week model and the objectName of
    // the start field, the end field and the clear button.
    required property string weekPrefix
    // Card id (ColumnCatalog::advancedFilterCardKeys) and title, as the card selector lists it.
    required property string key
    required property string label
    // The name in front of the fields: a placeholder would vanish with the typed weeks.
    required property string labelShort
    signal applyRequested
    readonly property string startFilter: root.week[root.weekPrefix + "StartFilter"]
    readonly property string endFilter: root.week[root.weekPrefix + "EndFilter"]
    property string rangeStartDraft: root.startFilter
    property string rangeEndDraft: root.endFilter
    readonly property bool filterActive: root.startFilter.length > 0 || root.endFilter.length > 0
    readonly property real nameImplicitWidth: cardLabel.implicitWidth
    // The fields never get narrower than Theme.weekFieldWidth, so with the "..." column reserved
    // (owner 2026-12-16) this card needs more than the text cards' floor. AdvancedTextFilterGrid
    // sizes its columns by it.
    readonly property real minimumCardWidth: cardLabel.implicitWidth + Theme.weekCardControlsMinWidth
    // The whole name and, while a range is applied, that range (it had a label of its own).
    readonly property string fieldTip: root.filterActive ? root.label + "\n" + root.startFilter + (root.endFilter.length > 0 ? ".." + root.endFilter : "+") : root.label

    width: cardWidth
    height: cardHeight
    color: "transparent"
    border.color: "transparent"

    // A tab switch hands over another week object: drop the old tab's typed drafts. Read from the
    // model, not from startFilter/endFilter: their bindings may not have caught up with the new
    // week object when this handler runs.
    onWeekChanged: {
        root.rangeStartDraft = root.week[root.weekPrefix + "StartFilter"];
        root.rangeEndDraft = root.week[root.weekPrefix + "EndFilter"];
    }

    // Owner 2026-12-17 (P193): only the highlight border marks an applied week bound; fill and
    // text stay as a free field, and the 2 px width separates applied from the 1 px focus border.
    function fieldBorder(valid, control) {
        if (!valid)
            return Theme.danger;
        if (control.applied)
            return Theme.accentStrong;
        return control.activeFocus ? Theme.accent : Theme.border;
    }

    function fieldBorderWidth(valid, control) {
        if (!valid)
            return Theme.borderWidth;
        return control.applied ? Theme.appliedBorderWidth : Theme.borderWidth;
    }

    function submit() {
        // Capture both drafts first: each setter emits changed() synchronously and
        // the Connections handler below rewrites the unfocused drafts.
        const start = root.rangeStartDraft;
        const end = root.rangeEndDraft;
        if (!root.week.isYearWeekValid(start) || !root.week.isYearWeekValid(end))
            return;
        root.week[root.weekPrefix + "EndFilter"] = start.length > 0 && end.length === 0 ? String(root.week.currentYearWeek()) : end;
        root.week[root.weekPrefix + "StartFilter"] = start;
        root.applyRequested();
    }

    Connections {
        target: root.week

        function onChanged() {
            if (!rangeStartField.activeFocus)
                root.rangeStartDraft = root.week[root.weekPrefix + "StartFilter"];
            if (!rangeEndField.activeFocus)
                root.rangeEndDraft = root.week[root.weekPrefix + "EndFilter"];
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
            readonly property bool applied: root.startFilter.length > 0
            objectName: root.weekPrefix + "StartField"
            Layout.minimumWidth: Theme.weekFieldWidth
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.filterRowHeight
            placeholderText: "De"
            text: root.rangeStartDraft
            inputMethodHints: Qt.ImhDigitsOnly
            ToolTip.visible: rangeStartField.hovered
            ToolTip.text: root.fieldTip
            ToolTip.delay: Theme.toolTipDelayMs
            onTextEdited: root.rangeStartDraft = text
            onAccepted: root.submit()
            background: Rectangle {
                color: rangeStartField.enabled ? Theme.panelRaised : Theme.rowAlt
                border.color: root.fieldBorder(rangeStartField.text.length === 0 || root.week.isYearWeekValid(rangeStartField.text), rangeStartField)
                border.width: root.fieldBorderWidth(rangeStartField.text.length === 0 || root.week.isYearWeekValid(rangeStartField.text), rangeStartField)
                radius: Theme.radius
            }
        }

        AppTextField {
            id: rangeEndField
            readonly property bool applied: root.endFilter.length > 0
            objectName: root.weekPrefix + "EndField"
            Layout.minimumWidth: Theme.weekFieldWidth
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.filterRowHeight
            placeholderText: "Até"
            text: root.rangeEndDraft
            inputMethodHints: Qt.ImhDigitsOnly
            ToolTip.visible: rangeEndField.hovered
            ToolTip.text: root.fieldTip
            ToolTip.delay: Theme.toolTipDelayMs
            onTextEdited: root.rangeEndDraft = text
            onAccepted: root.submit()
            background: Rectangle {
                color: rangeEndField.enabled ? Theme.panelRaised : Theme.rowAlt
                border.color: root.fieldBorder(rangeEndField.text.length === 0 || root.week.isYearWeekValid(rangeEndField.text), rangeEndField)
                border.width: root.fieldBorderWidth(rangeEndField.text.length === 0 || root.week.isYearWeekValid(rangeEndField.text), rangeEndField)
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
            objectName: root.weekPrefix + "ClearButton"
            visible: root.filterActive
            symbol: "close"
            hint: "Limpar " + root.labelShort
            small: true
            Accessible.name: "Limpar filtro de semana de " + root.labelShort.toLowerCase()
            onClicked: {
                root.rangeStartDraft = "";
                root.rangeEndDraft = "";
                // Start first, then end, as the two cards did before they shared this file.
                root.week[root.weekPrefix + "StartFilter"] = "";
                root.week[root.weekPrefix + "EndFilter"] = "";
                root.applyRequested();
            }
        }
    }
}
