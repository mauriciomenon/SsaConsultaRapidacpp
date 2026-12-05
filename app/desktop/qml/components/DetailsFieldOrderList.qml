pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

// Order of the SSA fields in the details views, standard or compact, as a list to place in a
// page. Every change is applied and saved at once, like the other interface settings.
ColumnLayout {
    id: root

    required property var ui
    property bool compact: false
    // The order under edit; the three calls below pick the same side.
    readonly property var order: root.compact ? root.ui.detailsCompactFieldOrder : root.ui.detailsFieldOrder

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

    Label {
        Layout.fillWidth: true
        text: "Campos em cinza ficam no fim, na ordem do registro."
        color: Theme.mutedText
        wrapMode: Text.Wrap
    }

    Rectangle {
        Layout.fillWidth: true
        Layout.fillHeight: true
        color: Theme.window
        border.color: Theme.border
        radius: Theme.radius
        clip: true

        ListView {
            id: fieldList
            objectName: "detailsFieldOrderList"
            anchors.fill: parent
            anchors.margins: 1
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: root.order
            ScrollBar.vertical: ScrollBar {
                id: fieldListScrollBar
            }

            delegate: Rectangle {
                id: fieldDelegate
                required property int index
                required property string fieldKey
                required property string fieldLabel
                required property bool fieldOrdered

                width: fieldList.width - fieldListScrollBar.width
                height: Theme.controlHeight + Theme.gap
                color: fieldDelegate.index % 2 === 0 ? Theme.panel : Theme.rowAlt
                border.color: Theme.border

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.gap
                    anchors.rightMargin: Theme.gap
                    spacing: Theme.gap

                    Label {
                        Layout.preferredWidth: Theme.detailsLabelWidth
                        text: fieldDelegate.fieldLabel
                        color: fieldDelegate.fieldOrdered ? Theme.text : Theme.mutedText
                        elide: Text.ElideRight
                    }
                    Label {
                        Layout.fillWidth: true
                        text: fieldDelegate.fieldKey
                        color: Theme.mutedText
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

    ActionButton {
        objectName: "detailsFieldOrderResetButton"
        text: "Restaurar padrao"
        onClicked: root.resetOrder()
    }
}
