// One line of the per-column filters: the column name and one box with the filter field and the
// clear and apply icons.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

RowLayout {
    id: root
    required property var row
    required property string placeholderText
    property bool clearPending: false
    // The panel gives every line the widest name, so the boxes line up.
    property real labelWidth: root.labelImplicitWidth
    readonly property real labelImplicitWidth: rowLabel.implicitWidth
    signal filterSubmitted(string key, string value)
    signal filterCleared(string key)

    function focusInput() {
        rowFilterInput.forceActiveFocus();
        rowFilterInput.selectAll();
    }

    spacing: Theme.gap

    // The line lives on while the values change: any new row ends a pending clear, also one that
    // nothing confirmed (the column had no filter), so the field follows the next value.
    onRowChanged: root.clearPending = false

    Label {
        id: rowLabel
        objectName: "columnFilterLineLabel"
        Layout.preferredWidth: root.labelWidth
        text: root.row.label
        color: Theme.text
        font.pixelSize: Theme.fontSizeBody
        // Owner 2026-12-14: right-align the label inside the shared width so short names sit next
        // to their box (Claude choice, not asked to the owner).
        horizontalAlignment: Text.AlignRight
        elide: Text.ElideRight
    }

    Rectangle {
        objectName: "columnFilterLineBox"
        Layout.fillWidth: true
        Layout.preferredWidth: Theme.filterCardMinWidth
        Layout.preferredHeight: Theme.filterRowHeight
        color: Theme.panelRaised
        border.color: rowFilterInput.text.length > 0 ? Theme.accent : Theme.border
        radius: Theme.radius

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: Theme.gap
            anchors.rightMargin: Theme.spacingSm
            spacing: 0

            AppTextField {
                id: rowFilterInput
                objectName: "columnFilterLineInput"
                Layout.fillWidth: true
                Layout.fillHeight: true
                leftPadding: 0
                rightPadding: Theme.spacingSm
                placeholderText: root.placeholderText
                font.pixelSize: Theme.fontSizeBody
                // The box around it is the frame.
                background: Rectangle {
                    color: "transparent"
                    border.width: 0
                }
                onAccepted: {
                    if (text.trim() !== "")
                        root.filterSubmitted(root.row.key, text);
                }
            }

            IconButton {
                objectName: "columnFilterLineClear"
                symbol: "backspace"
                hint: "Limpar"
                small: true
                // Neither icon takes the focus from the field on a click: losing it would bring the
                // applied value back over the typed text.
                focusPolicy: Qt.TabFocus
                onClicked: {
                    root.clearPending = true;
                    rowFilterInput.text = "";
                    root.filterCleared(root.row.key);
                }
            }

            IconButton {
                objectName: "columnFilterLineApply"
                symbol: "enter"
                hint: "Aplicar"
                small: true
                focusPolicy: Qt.TabFocus
                enabled: rowFilterInput.text.trim() !== ""
                onClicked: root.filterSubmitted(root.row.key, rowFilterInput.text)
            }
        }
    }

    Binding {
        target: rowFilterInput
        property: "text"
        value: root.row.value ?? ""
        when: !root.clearPending && (!rowFilterInput.activeFocus || root.row.value === undefined || root.row.value === null || root.row.value.length === 0)
        restoreMode: Binding.RestoreNone
    }
}
