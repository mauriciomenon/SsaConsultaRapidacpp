// Indicators per stage of the SSA (owner 2026-12-03, drawing in tests/smoke/AreasLab.qml): one
// card per SAM report family with the count of the current search, the late line of its rule and
// a six-week trend, oldest first. Texts and numbers come ready from StageIndicatorsViewModel.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

RowLayout {
    id: root
    // StageIndicatorsViewModel.indicators: family, value, caption, late and trend per card.
    required property var indicators

    // A layout fills the height by default: under the filters in Main.qml the strip took the
    // whole band and left no room for them (capture of split "a", 2026-12-04).
    Layout.fillHeight: false
    spacing: Theme.gap

    Repeater {
        model: root.indicators

        Rectangle {
            id: card
            required property var modelData
            readonly property bool known: modelData.value !== "sem dado"
            readonly property real trendMax: Math.max(0, ...modelData.trend)

            objectName: "stageIndicatorCard"
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredHeight: cardColumn.implicitHeight + 2 * Theme.gap
            color: Theme.panelRaised
            border.color: Theme.border
            radius: Theme.radius

            ColumnLayout {
                id: cardColumn
                anchors.fill: parent
                anchors.margins: Theme.gap
                spacing: Theme.spacingSm / 2

                Label {
                    objectName: "stageIndicatorFamily"
                    text: card.modelData.family
                    color: Theme.mutedText
                    font.pixelSize: Theme.fontSizeMicro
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
                                    color: Theme.accent
                                }
                            }
                        }
                    }
                }
                Label {
                    objectName: "stageIndicatorLate"
                    text: card.modelData.late
                    color: Theme.dangerStrong
                    font.pixelSize: Theme.fontSizeMicro
                }
            }
        }
    }
}
