pragma ComponentBehavior: Bound

import QtQml
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

// Order of the SSA fields in the details views, standard or compact, as a list to place in a
// page. Every change is a draft until "Aplicar", like the other interface settings.
// Owner 2026-12-08 (questionnaire 15): a check box per field shows or hides it. Assumed reading:
// without moving it in the order; "Todos" shows every field again.
ColumnLayout {
    id: root

    required property var ui
    property bool compact: false
    // The order under edit; the calls below pick the same side.
    readonly property var order: root.compact ? root.ui.detailsCompactFieldOrder : root.ui.detailsFieldOrder
    // Keys of the fields unchecked in this list.
    readonly property var hiddenKeys: root.compact ? root.ui.detailsCompactHiddenFields : root.ui.detailsHiddenFields
    readonly property real maxLabelWidthShare: 0.5
    property real widestLabelWidth: 0
    readonly property int labelColumnMaxWidth: fieldList.width > 0 ? Math.max(Theme.detailsLabelWidth, Math.floor(fieldList.width * root.maxLabelWidthShare)) : Theme.detailsLabelWidth
    readonly property int labelColumnWidth: Math.max(Theme.detailsLabelWidth, Math.min(root.labelColumnMaxWidth, Math.ceil(root.widestLabelWidth)))

    component FieldLabelProbe: QtObject {
        required property string fieldLabel
        property bool ready: false
        signal textUpdated
        Component.onCompleted: ready = true
        onFieldLabelChanged: {
            if (ready)
                textUpdated();
        }
    }

    function recomputeWidestLabelWidth() {
        let widest = 0;
        for (let index = 0; index < labelWidthProbe.count; ++index) {
            const probe = labelWidthProbe.objectAt(index) as FieldLabelProbe;
            if (probe !== null)
                widest = Math.max(widest, Theme.measurePlainTextWidth(labelMeasure, probe.fieldLabel));
        }
        root.widestLabelWidth = widest;
    }

    onOrderChanged: root.recomputeWidestLabelWidth()
    Component.onCompleted: root.recomputeWidestLabelWidth()

    function setFieldShown(key, shown) {
        if (root.compact)
            root.ui.setDetailsCompactFieldShown(key, shown);
        else
            root.ui.setDetailsFieldShown(key, shown);
    }

    function showAllFields() {
        if (root.compact)
            root.ui.showAllDetailsCompactFields();
        else
            root.ui.showAllDetailsFields();
    }

    function includeField(index) {
        if (root.compact)
            root.ui.includeDetailsCompactField(index);
        else
            root.ui.includeDetailsField(index);
    }

    function moveField(from, to) {
        if (root.compact)
            root.ui.moveDetailsCompactField(from, to);
        else
            root.ui.moveDetailsField(from, to);
    }

    function resetOrder() {
        if (root.compact)
            root.ui.resetDetailsCompactFieldOrder();
        else
            root.ui.resetDetailsFieldOrder();
    }

    spacing: Theme.cardGap

    // Owner 2026-12-09: "Campos em cinza ficam no fim, na ordem do registro.", the line that stood
    // here, is the tip of the gray names now ("texto que deveriam estar em tooltip").

    // In line with the boxes of the rows. Checked and locked while every field is shown;
    // checking it shows them all.
    AppCheckBox {
        objectName: "detailsFieldShowAll"
        Layout.leftMargin: Theme.gap + 1
        // The style padding put the text 6 px right of the field names (pixel check 2026-12-09, D1).
        leftPadding: 0
        text: "Todos"
        font.pixelSize: Theme.fontSizeBody
        checked: root.hiddenKeys.length === 0
        enabled: root.hiddenKeys.length > 0
        onToggled: {
            root.showAllFields();
            checked = Qt.binding(() => root.hiddenKeys.length === 0);
        }
    }

    // The room of the list; its frame takes the whole rows that fit and leaves the rest (less than
    // a row) under it, so the last row on screen is never cut (F2-16).
    Item {
        Layout.fillWidth: true
        Layout.fillHeight: true

        Label {
            id: labelMeasure
            visible: false
            textFormat: Text.PlainText
            font.pixelSize: Theme.fontSizeBody
            onFontChanged: root.recomputeWidestLabelWidth()
        }

        Instantiator {
            id: labelWidthProbe
            model: root.order
            delegate: FieldLabelProbe {
                onTextUpdated: root.recomputeWidestLabelWidth()
            }
            onObjectAdded: function (index, object) {
                const probe = object as FieldLabelProbe;
                if (probe !== null)
                    root.widestLabelWidth = Math.max(root.widestLabelWidth, Theme.measurePlainTextWidth(labelMeasure, probe.fieldLabel));
            }
            onObjectRemoved: root.recomputeWidestLabelWidth()
        }

        Connections {
            target: Theme

            function onFontSizeChanged() {
                root.recomputeWidestLabelWidth();
            }
        }

        Rectangle {
            objectName: "detailsFieldOrderFrame"
            width: parent.width
            height: Theme.wholeRowsHeight(parent.height, Theme.listRowHeight)
            color: Theme.window
            border.color: Theme.border
            radius: Theme.radius
            clip: true

            ListView {
                id: fieldList
                objectName: "detailsFieldOrderList"
                anchors.fill: parent
                anchors.margins: Theme.listFrameInset
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: root.order
                ScrollBar.vertical: ScrollBar {
                    id: fieldListScrollBar
                }

                // N07: the row takes the whole width; the bar, shown only while it is active,
                // passes over the right margin of the row, which grows by its width, so the
                // buttons stay where they were and the bar never covers one.
                delegate: Rectangle {
                    id: fieldDelegate
                    required property int index
                    required property string fieldKey
                    required property string fieldLabel
                    required property string fieldWholeLabel
                    required property bool fieldOrdered

                    width: fieldList.width
                    height: Theme.listRowHeight
                    color: fieldDelegate.index % 2 === 0 ? Theme.panel : Theme.rowAlt

                    // F2-15 / P190 (5): one soft line at the bottom of each row except the last,
                    // avoiding a contentY binding on every delegate while scrolling.
                    Rectangle {
                        objectName: "fieldOrderRowLine"
                        anchors.bottom: parent.bottom
                        width: parent.width
                        height: 1
                        color: Theme.borderSoft
                        visible: fieldDelegate.index < fieldList.count - 1
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Theme.gap
                        anchors.rightMargin: Theme.gap + fieldListScrollBar.width
                        spacing: Theme.gap

                        // Gray rows have it too: a field outside the order still shows at the end.
                        AppCheckBox {
                            id: fieldShownBox
                            objectName: "detailsFieldShownBox"
                            Layout.preferredWidth: fieldShownBox.indicator.width
                            Accessible.name: "Mostrar o campo " + fieldDelegate.fieldLabel
                            checked: root.hiddenKeys.indexOf(fieldDelegate.fieldKey) < 0
                            onToggled: {
                                root.setFieldShown(fieldDelegate.fieldKey, checked);
                                checked = Qt.binding(() => root.hiddenKeys.indexOf(fieldDelegate.fieldKey) < 0);
                            }
                        }
                        Label {
                            objectName: "detailsFieldName"
                            Layout.preferredWidth: root.labelColumnWidth
                            Layout.minimumWidth: root.labelColumnWidth
                            Layout.maximumWidth: root.labelColumnWidth
                            text: fieldDelegate.fieldLabel
                            color: fieldDelegate.fieldOrdered ? Theme.text : Theme.mutedText
                            font.pixelSize: Theme.fontSizeBody
                            elide: Text.ElideRight
                            ToolTip.visible: !fieldDelegate.fieldOrdered && fieldNameHover.hovered
                            ToolTip.text: "Campo em cinza: fica no fim, na ordem do registro."
                            ToolTip.delay: Theme.toolTipDelayMs

                            HoverHandler {
                                id: fieldNameHover
                            }
                        }
                        Label {
                            objectName: "detailsFieldWholeLabel"
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            // Owner 2026-12-16 (P179 (7)): show the long human label, never the DB column key.
                            // Only where it differs: most fields showed the same name twice.
                            text: fieldDelegate.fieldWholeLabel === fieldDelegate.fieldLabel ? "" : fieldDelegate.fieldWholeLabel
                            color: Theme.mutedText
                            font.pixelSize: Theme.fontSizeBody
                            elide: Text.ElideRight
                        }
                        IconButton {
                            objectName: "detailsFieldIncludeButton"
                            symbol: "plus"
                            hint: "Incluir"
                            small: true
                            visible: !fieldDelegate.fieldOrdered
                            onClicked: root.includeField(fieldDelegate.index)
                        }
                        IconButton {
                            objectName: "detailsFieldUpButton"
                            symbol: "chevron-up"
                            hint: "Subir"
                            small: true
                            visible: fieldDelegate.fieldOrdered
                            enabled: fieldDelegate.index > 0
                            onClicked: root.moveField(fieldDelegate.index, fieldDelegate.index - 1)
                        }
                        IconButton {
                            objectName: "detailsFieldDownButton"
                            symbol: "chevron-down"
                            hint: "Descer"
                            small: true
                            visible: fieldDelegate.fieldOrdered
                            enabled: fieldDelegate.index < root.order.orderedCount - 1
                            onClicked: root.moveField(fieldDelegate.index, fieldDelegate.index + 1)
                        }
                    }
                }
            }
        }
    }

    // Owner 2026-12-08 (questionnaire 21): the reset asks first.
    ActionButton {
        objectName: "detailsFieldOrderResetButton"
        text: "Restaurar padrão"
        onClicked: resetConfirm.open()
    }

    RestoreListConfirm {
        id: resetConfirm
        objectName: "detailsFieldOrderResetConfirm"
        onAccepted: root.resetOrder()
    }
}
