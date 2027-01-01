// Row of the SSAs related to the selected one (origin, current, derived, related); activating
// one asks to load it in the details. The graph, the relation pager and the show/hide button sit
// inside the box, at its top right corner (owner 2026-12-03, A04).
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

Rectangle {
    id: root
    objectName: "detailsRelationNavigator"
    required property var viewModel
    property string density: "normal"
    // The user that keeps the collapse state shows the show/hide button and answers it.
    property bool collapsible: false
    property bool collapsed: false
    // Owner 2026-12-16 (P179 (8)): panels that support switching normal/compact details show a
    // discreet toggle button right of the graph button.
    property bool compactToggleable: false
    property bool compactFields: false
    // The density gives the size and the letter size option moves it, as in DetailsPanel.qml.
    readonly property int densityTextSize: Theme.densityValue(root.density, 12, 13, 15)
    readonly property int valueTextSize: Math.max(Theme.minimumFontSize, Math.round(root.densityTextSize * Theme.fontScale))
    // A node grows by what its three lines grow with the letter, so the air around them stays.
    readonly property int relationNodeHeight: Theme.densityValue(root.density, 36, 40, 44) + Math.max(0, Math.round(letterLines.linesHeight - normalLines.linesHeight))
    readonly property int relationNodeMinWidth: Theme.densityValue(root.density, 78, 86, 94)
    // Extra vertical room around relationsLayout inside the navigator box.
    readonly property int navigatorVerticalPadding: 6
    // Width a node card adds to relationNodeMinWidth; the card takes the larger of the two sums.
    readonly property int relationNodeMinWidthPadding: 18
    // Width a node card adds to the width of its SSA number text (the accent bar sits inside it).
    readonly property int relationNodeTextHorizontalPadding: 28
    readonly property int relationsMargin: 5
    readonly property int relationsSpacing: 3
    readonly property int relationNodeSpacing: 5
    readonly property int relationAccentBarMargin: 5
    // A node with "Origem" or "Relac." and a status has three lines. Their fonts leave 7 px of air
    // between two lines; less of it keeps the first and the last line off the border of the node.
    readonly property int relationThreeLineSpacing: -4
    signal graphWindowRequested
    signal loadRelationRequested(int relationIndex)
    signal collapseToggled
    signal compactFieldsToggled

    // The height the three lines of a node take (badge, number, situation), measured unseen.
    component NodeLinesMeasure: Item {
        id: measure
        required property int badgeSize
        required property int valueSize
        readonly property real linesHeight: badgeLine.implicitHeight + numberLine.implicitHeight + statusLine.implicitHeight
        visible: false

        Text {
            id: badgeLine
            text: "0"
            font.pixelSize: measure.badgeSize
        }
        Text {
            id: numberLine
            text: "0"
            font.pixelSize: measure.valueSize + 1
        }
        Text {
            id: statusLine
            text: "0"
            font.pixelSize: Math.max(Theme.minimumFontSize, measure.valueSize - 3)
        }
    }

    NodeLinesMeasure {
        id: normalLines
        badgeSize: Theme.minimumFontSize
        valueSize: root.densityTextSize
    }

    NodeLinesMeasure {
        id: letterLines
        badgeSize: Theme.fontSizeCaption
        valueSize: root.valueTextSize
    }

    function relationBadge(role) {
        if (role === "parent")
            return "Origem";
        if (role === "current" || role === "child")
            return "";
        if (role === "related")
            return "Relac.";
        return "SSA";
    }

    function relationConnector(index, role) {
        if (index <= 0)
            return "";
        const previous = root.viewModel.relations[index - 1];
        const previousRole = previous !== undefined ? previous.role : "";
        if (previousRole === "current" && role === "child")
            return "|-";
        if (previousRole === "child" && role === "child")
            return "";
        if (role === "related")
            return "- -";
        return "->";
    }

    function relationBorderColor(role, selected) {
        if (selected)
            return Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.32);
        if (role === "parent")
            return Theme.accentStrong;
        if (role === "child")
            return Theme.accent;
        if (role === "related")
            return Theme.mutedText;
        return Theme.border;
    }

    function relationAccentColor(role, selected) {
        if (selected || role === "parent")
            return Theme.accentStrong;
        if (role === "child")
            return Theme.accent;
        if (role === "related")
            return Theme.mutedText;
        return Theme.border;
    }

    function relationFillColor(role, selected) {
        if (selected)
            return Theme.accentSoft;
        if (role === "parent")
            return Theme.surface;
        if (role === "child")
            return Theme.accentSoft;
        if (role === "related")
            return Theme.window;
        return Theme.panelRaised;
    }

    Layout.fillWidth: true
    // Collapsed, the box keeps the row of controls and its margins.
    Layout.preferredHeight: Math.max(relationsLayout.implicitHeight + root.navigatorVerticalPadding, relationControls.height + 2 * Theme.spacingSm)
    visible: root.viewModel.relationCount > 0 || root.viewModel.relationLoading || root.viewModel.relationError.length > 0
    color: Theme.surface
    border.color: Theme.border
    radius: Theme.radius
    clip: true

    // The status and the nodes take the width left of the controls.
    ColumnLayout {
        id: relationsLayout
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.right: relationControls.left
        anchors.margins: root.relationsMargin
        anchors.rightMargin: Theme.gap
        spacing: root.relationsSpacing

        Label {
            objectName: "relationStatus"
            Layout.fillWidth: true
            visible: root.viewModel.relationLoading || root.viewModel.relationError.length > 0
            text: root.viewModel.relationError.length > 0 ? root.viewModel.relationError : "Carregando relações"
            textFormat: Text.PlainText
            color: root.viewModel.relationError.length > 0 ? Theme.danger : Theme.mutedText
            font.pixelSize: Theme.fontSizeMicro
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: root.relationNodeHeight + 12
            visible: root.viewModel.relationCount > 0 && !root.collapsed
            spacing: Theme.gap

            Flickable {
                id: relationsFlick
                Layout.fillWidth: true
                Layout.preferredHeight: root.relationNodeHeight + 12
                clip: true
                contentWidth: relationsRow.width
                contentHeight: relationsRow.height
                boundsBehavior: Flickable.StopAtBounds
                flickableDirection: Flickable.HorizontalFlick

                Row {
                    id: relationsRow
                    y: Math.round((relationsFlick.height - height) / 2)
                    spacing: root.relationNodeSpacing

                    // P144: no nodes while the box is collapsed or the details are hidden; the
                    // relations change on every selected row.
                    Repeater {
                        objectName: "relationNodeRepeater"
                        model: root.visible && !root.collapsed ? root.viewModel.relations : []

                        delegate: Row {
                            id: relationRow
                            required property int index
                            required property var modelData
                            spacing: Theme.gap
                            width: relationConnectorLabel.width + relationBox.width + spacing
                            height: relationBox.implicitHeight

                            Label {
                                id: relationConnectorLabel
                                visible: relationRow.index > 0
                                text: root.relationConnector(relationRow.index, relationRow.modelData.role)
                                color: relationRow.modelData.role === "related" ? Theme.mutedText : Theme.accentStrong
                                font.bold: false
                                anchors.verticalCenter: parent.verticalCenter
                                width: text.length > 0 ? implicitWidth : 2
                            }

                            Rectangle {
                                id: relationBox
                                objectName: "relationNode-" + relationRow.index
                                function activateRelation() {
                                    root.loadRelationRequested(relationRow.index);
                                }

                                width: Math.max(root.relationNodeMinWidth + root.relationNodeMinWidthPadding, relationText.implicitWidth + root.relationNodeTextHorizontalPadding)
                                implicitHeight: root.relationNodeHeight
                                radius: Theme.radius
                                color: root.relationFillColor(relationRow.modelData.role, relationRow.index === root.viewModel.currentRelationIndex)
                                border.color: root.relationBorderColor(relationRow.modelData.role, relationRow.index === root.viewModel.currentRelationIndex)
                                border.width: 1
                                activeFocusOnTab: true
                                Accessible.role: Accessible.Button
                                Accessible.name: "Abrir relação " + relationRow.modelData.ssa
                                Accessible.onPressAction: relationBox.activateRelation()
                                Keys.onReturnPressed: relationBox.activateRelation()
                                Keys.onEnterPressed: relationBox.activateRelation()
                                Keys.onSpacePressed: relationBox.activateRelation()

                                Rectangle {
                                    width: 2
                                    height: parent.height - 12
                                    anchors.left: parent.left
                                    anchors.leftMargin: root.relationAccentBarMargin
                                    anchors.verticalCenter: parent.verticalCenter
                                    radius: 1
                                    color: root.relationAccentColor(relationRow.modelData.role, relationRow.index === root.viewModel.currentRelationIndex)
                                }

                                Column {
                                    anchors.centerIn: parent
                                    spacing: relationBadgeText.visible && relationStatusText.visible ? root.relationThreeLineSpacing : 0

                                    Text {
                                        id: relationBadgeText
                                        objectName: "relationNodeBadge-" + relationRow.index
                                        text: root.relationBadge(relationRow.modelData.role)
                                        visible: text.length > 0
                                        color: Theme.readableText(relationBox.color, relationRow.index === root.viewModel.currentRelationIndex ? Theme.accentStrong : root.relationBorderColor(relationRow.modelData.role, false))
                                        // Follows the letter size option with the two lines below; the node grows
                                        // with the three (relationNodeHeight).
                                        font.pixelSize: Theme.fontSizeCaption
                                        font.bold: false
                                        horizontalAlignment: Text.AlignHCenter
                                        width: relationBox.width - 12
                                        elide: Text.ElideRight
                                    }

                                    Text {
                                        id: relationText
                                        objectName: "relationNodeNumber-" + relationRow.index
                                        text: relationRow.modelData.ssa
                                        textFormat: Text.PlainText
                                        color: Theme.readableText(relationBox.color, Theme.text)
                                        font.bold: false
                                        font.pixelSize: root.valueTextSize + 1
                                        horizontalAlignment: Text.AlignHCenter
                                        width: relationBox.width - 12
                                    }

                                    Text {
                                        id: relationStatusText
                                        objectName: "relationNodeStatus-" + relationRow.index
                                        text: {
                                            const status = relationRow.modelData.status !== undefined ? relationRow.modelData.status : "";
                                            return status.length > 0 ? status : "";
                                        }
                                        visible: text.length > 0
                                        color: Theme.readableText(relationBox.color, Theme.mutedText)
                                        font.pixelSize: Math.max(Theme.minimumFontSize, root.valueTextSize - 3)
                                        font.bold: false
                                        textFormat: Text.PlainText
                                        horizontalAlignment: Text.AlignHCenter
                                        width: relationBox.width - 12
                                        elide: Text.ElideRight
                                    }
                                }

                                MouseArea {
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        relationBox.forceActiveFocus();
                                        relationBox.activateRelation();
                                    }
                                    ToolTip.visible: containsMouse
                                    ToolTip.delay: Theme.toolTipDelayMs
                                    ToolTip.text: {
                                        const s = relationRow.modelData.ssa !== undefined ? relationRow.modelData.ssa : "";
                                        const st = relationRow.modelData.status !== undefined ? relationRow.modelData.status : "";
                                        const k = relationRow.modelData.kind !== undefined ? relationRow.modelData.kind : "";
                                        return s + (st.length > 0 ? " [" + st + "]" : "") + (k.length > 0 ? " - " + k : "");
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // Graph, compact switch and show/hide, with the relation pager in a second line below them (owner
    // 2026-12-26). The collapsed box is one line high, so there the pager goes back to the first line.
    GridLayout {
        id: relationControls
        objectName: "detailsRelationControls"
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.margins: Theme.spacingSm
        columnSpacing: Theme.spacingSm
        rowSpacing: Theme.spacingSm

        IconButton {
            objectName: "detailsGraphButton"
            Layout.row: 0
            Layout.column: 0
            visible: root.viewModel.relationCount > 0
            symbol: "graph"
            hint: "Grafo"
            small: true
            enabled: root.viewModel.selectedSsaNumber.length > 0
            onClicked: root.graphWindowRequested()
        }

        IconButton {
            objectName: "detailsCompactToggle"
            Layout.row: 0
            Layout.column: 1
            visible: root.compactToggleable
            symbol: root.compactFields ? "list" : "table"
            hint: root.compactFields ? "Detalhes normais" : "Detalhes compactos"
            small: true
            onClicked: root.compactFieldsToggled()
        }

        Row {
            objectName: "detailsRelationPager"
            Layout.row: root.collapsed ? 0 : 1
            Layout.column: root.collapsed ? 2 : 0
            Layout.columnSpan: root.collapsed ? 1 : 3
            Layout.alignment: Qt.AlignRight
            visible: root.viewModel.relationCount > 0
            spacing: Theme.spacingSm

            IconButton {
                symbol: "chevron-left"
                hint: "Anterior"
                small: true
                enabled: root.viewModel.canSelectPreviousRelation
                onClicked: root.viewModel.selectPreviousRelation()
            }

            Label {
                anchors.verticalCenter: parent.verticalCenter
                text: (root.viewModel.currentRelationIndex + 1) + "/" + root.viewModel.relationCount
                color: Theme.mutedText
                font.pixelSize: Theme.fontSizeCaption
            }

            IconButton {
                symbol: "chevron-right"
                hint: "Próxima"
                small: true
                enabled: root.viewModel.canSelectNextRelation
                onClicked: root.viewModel.selectNextRelation()
            }
        }

        IconButton {
            objectName: "detailsRelationsToggle"
            Layout.row: 0
            Layout.column: root.collapsed ? 3 : 2
            Layout.alignment: Qt.AlignRight
            visible: root.collapsible
            symbol: root.collapsed ? "chevron-down" : "chevron-up"
            hint: root.collapsed ? "Mostrar" : "Ocultar"
            small: true
            onClicked: root.collapseToggled()
        }
    }
}
