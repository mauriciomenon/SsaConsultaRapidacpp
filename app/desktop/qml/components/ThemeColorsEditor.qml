// The list of themes beside the colors of the theme on screen. Shared by the theme window and
// the Aparencia tab of Preferencias; a pick only reports the theme, the caller applies it.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

RowLayout {
    id: root
    // The theme the list marks.
    required property string selectedTheme
    // Owner 2026-12-07 (questionnaire 4): Preferencias picks the theme in its "Tema" box only.
    property bool listVisible: true
    signal themePicked(string theme)

    spacing: Theme.cardGap

    Rectangle {
        visible: root.listVisible
        Layout.preferredWidth: 180
        Layout.fillHeight: true
        color: Theme.surface
        border.color: Theme.border
        radius: Theme.radius

        ListView {
            id: themeList
            anchors.fill: parent
            anchors.margins: 6
            clip: true
            model: Theme.themeOptions
            currentIndex: Theme.themeOptions.indexOf(root.selectedTheme)
            delegate: ItemDelegate {
                id: themeDelegate
                required property string modelData
                required property int index
                width: themeList.width
                text: themeDelegate.modelData
                highlighted: ListView.isCurrentItem
                onClicked: root.themePicked(themeDelegate.modelData)
                contentItem: Label {
                    text: themeDelegate.text
                    color: themeDelegate.highlighted ? Theme.readableText(Theme.accentSoft, Theme.accentText) : Theme.readableText(Theme.surface, Theme.text)
                    font.bold: themeDelegate.highlighted
                }
                background: Rectangle {
                    color: themeDelegate.highlighted ? Theme.accentSoft : "transparent"
                    radius: Theme.radiusSoft
                }
            }
        }
    }

    Rectangle {
        Layout.fillWidth: true
        Layout.fillHeight: true
        color: Theme.surface
        border.color: Theme.border
        radius: Theme.radius

        GridLayout {
            anchors.fill: parent
            anchors.margins: 12
            columns: 2
            columnSpacing: Theme.gap
            rowSpacing: 6

            ListModel {
                id: swatchModel
                ListElement {
                    label: "Janela"
                    colorKey: "window"
                }
                ListElement {
                    label: "Surface"
                    colorKey: "surface"
                }
                ListElement {
                    label: "Panel"
                    colorKey: "panel"
                }
                ListElement {
                    label: "Panel Raised"
                    colorKey: "panelRaised"
                }
                ListElement {
                    label: "Header"
                    colorKey: "header"
                }
                ListElement {
                    label: "Table Header"
                    colorKey: "tableHeader"
                }
                ListElement {
                    label: "Border"
                    colorKey: "border"
                }
                ListElement {
                    label: "Border Soft"
                    colorKey: "borderSoft"
                }
                ListElement {
                    label: "Text"
                    colorKey: "text"
                }
                ListElement {
                    label: "Muted Text"
                    colorKey: "mutedText"
                }
                ListElement {
                    label: "Accent"
                    colorKey: "accent"
                }
                ListElement {
                    label: "Accent Text"
                    colorKey: "accentText"
                }
                ListElement {
                    label: "Accent Soft"
                    colorKey: "accentSoft"
                }
                ListElement {
                    label: "Accent Strong"
                    colorKey: "accentStrong"
                }
                ListElement {
                    label: "Danger"
                    colorKey: "danger"
                }
                ListElement {
                    label: "Row Selected"
                    colorKey: "rowSelected"
                }
            }

            Repeater {
                model: swatchModel

                delegate: Rectangle {
                    required property string label
                    required property string colorKey
                    readonly property color swatchColor: Theme[colorKey]
                    Layout.fillWidth: true
                    Layout.preferredHeight: 26
                    color: "transparent"

                    Rectangle {
                        id: swatch
                        anchors.left: parent.left
                        anchors.verticalCenter: parent.verticalCenter
                        width: 22
                        height: 22
                        radius: 3
                        color: parent.swatchColor
                        border.color: Theme.border
                        border.width: 1
                    }

                    Label {
                        anchors.left: swatch.right
                        anchors.leftMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        text: parent.label
                        color: Theme.text
                        font.pixelSize: Theme.fontSizeBody
                    }
                }
            }
        }
    }
}
