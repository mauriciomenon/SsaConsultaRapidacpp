// Indicators per stage of the SSA (owner 2026-12-03, drawing in tests/smoke/AreasLab.qml): one
// card per SAM report family with the count of the current search, the late line of its rule and
// a six-week trend, oldest first. Texts and numbers come ready from StageIndicatorsViewModel.
// Owner 2026-12-04: one row under the table, or a grid of at most `maxColumns` cards per row
// under the details. The rows share the cards evenly (4 cards in 3 columns make 2 rows of 2), so
// no row is left mostly empty; the cards of a grid have one width.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

GridLayout {
    id: root
    // StageIndicatorsViewModel.indicators: family, value, caption, late, lateCount, state and
    // trend per card.
    required property var indicators
    // All cards in one row unless a place asks for fewer per row.
    property int maxColumns: indicators.length
    readonly property int cardCount: indicators.length

    // A layout fills the height by default: under the filters in Main.qml the strip took the
    // whole band and left no room for them (capture of split "a", 2026-12-04).
    Layout.fillHeight: false
    columns: root.cardCount > 0 ? Math.ceil(root.cardCount / Math.ceil(root.cardCount / Math.max(1, root.maxColumns))) : 1
    columnSpacing: Theme.gap
    rowSpacing: Theme.gap
    uniformCellWidths: true

    Repeater {
        model: root.indicators

        Rectangle {
            id: card
            required property var modelData
            readonly property bool known: modelData.value !== "sem dado"
            readonly property real trendMax: Math.max(0, ...modelData.trend)
            // Owner 2026-12-04: the color tells the state of the data, the level of the late line
            // the view model gives (item 8: green, yellow up to 5%, orange up to 15%, red above);
            // a card whose late line has no number has no state.
            readonly property bool counted: typeof modelData.lateCount === "number"
            readonly property color stateColor: Theme.dataStateColor(modelData.state)

            objectName: "stageIndicatorCard"
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredHeight: cardColumn.implicitHeight + 2 * Theme.gap
            color: Theme.panelRaised
            border.color: Theme.border
            radius: Theme.radius

            // The state stripe along the left border, inside it.
            Rectangle {
                objectName: "stageIndicatorStripe"
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.margins: card.border.width
                width: Theme.spacingSm
                radius: Theme.radius
                color: card.stateColor
            }

            ColumnLayout {
                id: cardColumn
                anchors.fill: parent
                anchors.margins: Theme.gap
                anchors.leftMargin: Theme.gap + Theme.spacingSm
                spacing: Theme.spacingSm / 2

                Label {
                    objectName: "stageIndicatorFamily"
                    Layout.fillWidth: true
                    text: card.modelData.family
                    color: Theme.mutedText
                    font.pixelSize: Theme.fontSizeLabel
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.gap
                    Label {
                        id: valueLabel
                        objectName: "stageIndicatorValue"
                        text: card.modelData.value
                        color: card.known ? Theme.text : Theme.mutedText
                        font.pixelSize: Theme.fontSizeHeader
                        font.weight: Font.DemiBold
                    }
                    Label {
                        objectName: "stageIndicatorCaption"
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignBaseline
                        text: card.modelData.caption
                        color: Theme.text
                        font.pixelSize: Theme.fontSizeMicro
                        elide: Text.ElideRight
                    }
                    // Six weeks, oldest first; the tallest bar is as high as the number.
                    Item {
                        id: trendArea
                        objectName: "stageIndicatorTrend"
                        visible: card.modelData.trend.length > 0
                        Layout.alignment: Qt.AlignBottom
                        Layout.preferredWidth: bars.implicitWidth
                        Layout.preferredHeight: valueLabel.implicitHeight

                        Row {
                            id: bars
                            anchors.bottom: parent.bottom
                            height: trendArea.height
                            spacing: Theme.spacingSm / 2

                            Repeater {
                                model: card.modelData.trend

                                Rectangle {
                                    required property real modelData
                                    objectName: "stageIndicatorBar"
                                    anchors.bottom: parent.bottom
                                    width: Theme.spacingSm
                                    height: card.trendMax > 0 ? trendArea.height * modelData / card.trendMax : 0
                                    // A trend is not a state.
                                    color: Theme.stateNone
                                }
                            }
                        }
                    }
                }
                Label {
                    objectName: "stageIndicatorLate"
                    Layout.fillWidth: true
                    text: card.modelData.late
                    // Red only for SSAs late or in deviation; "0 em desvio" and "sem dado" muted.
                    color: card.counted && card.modelData.lateCount > 0 ? Theme.dangerStrong : Theme.mutedText
                    font.pixelSize: Theme.fontSizeMicro
                    elide: Text.ElideRight
                }
            }
        }
    }
}
