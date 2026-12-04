pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

// Emission week filter. Writes only to the dedicated issueWeekStart/End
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
    property string rangeStartDraft: root.week.issueWeekStartFilter
    property string rangeEndDraft: root.week.issueWeekEndFilter
    // Card id (ColumnCatalog::advancedFilterCardKeys) and title, as the card selector lists it.
    readonly property string key: "week_emission"
    readonly property string label: "Emissao (AnoSemana)"
    readonly property bool filterActive: root.week.issueWeekStartFilter.length > 0 || root.week.issueWeekEndFilter.length > 0
    readonly property real labelImplicitWidth: cardLabel.implicitWidth

    width: cardWidth
    height: cardHeight
    padding: 3
    color: "transparent"
    border.color: "transparent"

    // A tab switch hands over another week object: drop the old tab's typed drafts.
    onWeekChanged: {
        root.rangeStartDraft = root.week.issueWeekStartFilter;
        root.rangeEndDraft = root.week.issueWeekEndFilter;
    }

    function fieldBorder(valid, control) {
        if (!valid)
            return Theme.danger;
        return control.activeFocus ? Theme.accent : Theme.border;
    }

    function submit() {
        // Capture both drafts first: each setter emits changed() synchronously and
        // the Connections handler below rewrites the unfocused drafts.
        const start = root.rangeStartDraft;
        const end = root.rangeEndDraft;
        if (!root.week.isYearWeekValid(start) || !root.week.isYearWeekValid(end))
            return;
        root.week.issueWeekEndFilter = start.length > 0 && end.length === 0 ? String(root.week.currentYearWeek()) : end;
        root.week.issueWeekStartFilter = start;
        root.applyRequested();
    }

    Connections {
        target: root.week

        function onChanged() {
            if (!rangeStartField.activeFocus)
                root.rangeStartDraft = root.week.issueWeekStartFilter;
            if (!rangeEndField.activeFocus)
                root.rangeEndDraft = root.week.issueWeekEndFilter;
        }
    }

    // One line: the label, the two fields, the clear button and, last, the applied range, which
    // had a line of its own (owner mockup, AreasLab section 9).
    RowLayout {
        anchors.fill: parent
        spacing: Theme.spacingSm

        Label {
            id: cardLabel
            objectName: "advancedFilterLabel_" + root.key
            Layout.preferredWidth: root.labelWidth
            text: root.label
            color: Theme.text
            font.pixelSize: Theme.fontSizeBody
            elide: Text.ElideRight
        }

        AppTextField {
            id: rangeStartField
            objectName: "issueWeekStartField"
            Layout.minimumWidth: 70
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.filterRowHeight
            placeholderText: "De"
            text: root.rangeStartDraft
            inputMethodHints: Qt.ImhDigitsOnly
            onTextEdited: root.rangeStartDraft = text
            onAccepted: root.submit()
            background: Rectangle {
                color: Theme.panelRaised
                border.color: root.fieldBorder(rangeStartField.text.length === 0 || root.week.isYearWeekValid(rangeStartField.text), rangeStartField)
                border.width: 1
                radius: Theme.radius
            }
        }

        AppTextField {
            id: rangeEndField
            objectName: "issueWeekEndField"
            Layout.minimumWidth: 70
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.filterRowHeight
            placeholderText: "Ate"
            text: root.rangeEndDraft
            inputMethodHints: Qt.ImhDigitsOnly
            onTextEdited: root.rangeEndDraft = text
            onAccepted: root.submit()
            background: Rectangle {
                color: Theme.panelRaised
                border.color: root.fieldBorder(rangeEndField.text.length === 0 || root.week.isYearWeekValid(rangeEndField.text), rangeEndField)
                border.width: 1
                radius: Theme.radius
            }
        }

        IconButton {
            objectName: "issueWeekClearButton"
            visible: root.filterActive
            symbol: "close"
            hint: "Limpar Emissao"
            small: true
            Accessible.name: "Limpar filtro de semana de emissao"
            onClicked: {
                root.rangeStartDraft = "";
                root.rangeEndDraft = "";
                root.week.issueWeekStartFilter = "";
                root.week.issueWeekEndFilter = "";
                root.applyRequested();
            }
        }

        Label {
            Layout.fillWidth: true
            visible: root.week.issueWeekStartFilter.length > 0
            text: root.week.issueWeekStartFilter + (root.week.issueWeekEndFilter.length > 0 ? ".." + root.week.issueWeekEndFilter : "+")
            color: Theme.accentStrong
            font.pixelSize: Theme.fontSizeMicro
            horizontalAlignment: Text.AlignRight
            elide: Text.ElideRight
        }
    }
}
