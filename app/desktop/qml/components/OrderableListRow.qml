// Shared reorderable list row: visibility check box, drag handle, caller-provided middle content
// and up/down arrow buttons. Used by ColumnConfigList (Preferencias > Tabela) and
// AdvancedCardChoiceList in orderable mode (Preferencias > Filtros avancados).
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

Rectangle {
    id: root

    property bool checked: false
    property bool checkEnabled: true
    property string checkBoxObjectName: ""
    property string checkToolTipText: ""
    property string checkAccessibleName: ""
    property string dragHandleObjectName: ""
    property string dragHandleAccessibleName: "Arrastar para reordenar"
    property int dragAxis: Drag.YAxis
    property string upButtonObjectName: ""
    property string downButtonObjectName: ""
    property bool upEnabled: false
    property bool downEnabled: false
    property string upAccessibleName: "Mover para cima"
    property string downAccessibleName: "Mover para baixo"
    property int horizontalMargin: 0
    property alias middleContent: middleSlot.data
    readonly property alias dragHandleItem: dragHandle
    readonly property bool dragging: dragMouseArea.pressed
    property real dragStartX: 0
    property real dragStartY: 0
    readonly property int dragHandleWidth: 30
    readonly property int dragZIndex: 2
    readonly property real draggingOpacity: 0.82
    readonly property real disabledCheckOpacity: 0.5

    signal checkToggled(bool shown)
    signal dragStarted
    signal dragReleased(real mouseX, real mouseY)
    signal moveUpRequested
    signal moveDownRequested

    function restoreDragOrigin() {
        root.x = root.dragStartX;
        root.y = root.dragStartY;
    }

    function toggle() {
        visibleBox.toggle();
    }

    function toggled() {
        visibleBox.toggled();
    }

    implicitWidth: rowLayout.implicitWidth + 2 * root.horizontalMargin
    implicitHeight: Theme.listRowHeight
    height: Theme.listRowHeight
    z: root.dragging ? root.dragZIndex : 0
    opacity: root.dragging ? root.draggingOpacity : 1.0
    color: "transparent"

    RowLayout {
        id: rowLayout
        anchors.fill: parent
        anchors.leftMargin: root.horizontalMargin
        anchors.rightMargin: root.horizontalMargin
        spacing: Theme.gap

        AppCheckBox {
            id: visibleBox
            objectName: root.checkBoxObjectName
            Layout.preferredWidth: visibleBox.indicator.width
            // A locked box looks locked, as a disabled icon button does.
            opacity: enabled ? 1.0 : root.disabledCheckOpacity
            checked: root.checked
            enabled: root.checkEnabled
            ToolTip.visible: hovered && root.checkToolTipText.length > 0
            ToolTip.text: root.checkToolTipText
            ToolTip.delay: Theme.toolTipDelayMs
            Accessible.name: root.checkAccessibleName
            onToggled: {
                const nextChecked = visibleBox.checked;
                visibleBox.checked = Qt.binding(() => root.checked);
                root.checkToggled(nextChecked);
            }
        }

        Rectangle {
            id: dragHandle
            objectName: root.dragHandleObjectName
            Layout.preferredWidth: root.dragHandleWidth
            Layout.fillHeight: true
            color: dragMouseArea.containsMouse ? Theme.accentSoft : "transparent"
            radius: Theme.radius
            Accessible.name: root.dragHandleAccessibleName

            Text {
                anchors.centerIn: parent
                text: "..."
                color: Theme.mutedText
                font.bold: true
                font.pixelSize: Theme.fontSizeBody
                Accessible.ignored: true
            }

            MouseArea {
                id: dragMouseArea
                anchors.fill: parent
                cursorShape: Qt.OpenHandCursor
                hoverEnabled: true
                drag.target: root
                drag.axis: root.dragAxis
                onPressed: {
                    root.dragStartX = root.x;
                    root.dragStartY = root.y;
                    root.dragStarted();
                }
                // Drag.active going false sends only a leave event, never a
                // drop: the release point picks the target row instead.
                onReleased: function (mouse) {
                    root.dragReleased(mouse.x, mouse.y);
                }
                onCanceled: root.restoreDragOrigin()
                ToolTip.visible: containsMouse
                ToolTip.text: "Arraste para reordenar"
                ToolTip.delay: Theme.toolTipDelayMs
            }
        }

        Item {
            id: middleSlot
            Layout.fillWidth: true
            Layout.fillHeight: true
            implicitWidth: children.length > 0 ? children[0].implicitWidth : 0
            implicitHeight: children.length > 0 ? children[0].implicitHeight : 0
        }

        IconButton {
            objectName: root.upButtonObjectName
            symbol: "chevron-up"
            hint: "Subir"
            small: true
            enabled: root.upEnabled
            Accessible.name: root.upAccessibleName
            onClicked: root.moveUpRequested()
        }

        IconButton {
            objectName: root.downButtonObjectName
            symbol: "chevron-down"
            hint: "Descer"
            small: true
            enabled: root.downEnabled
            Accessible.name: root.downAccessibleName
            onClicked: root.moveDownRequested()
        }
    }
}
