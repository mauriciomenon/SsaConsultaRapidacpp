// Controls gallery that ThemeGallerySmokeTest renders (owner 2026-12-03): the icon button, the
// browser-style search tabs, the top bar buttons and the filter chips, each under what the
// application shows today, so the owner compares them before any screen changes.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

Window {
    id: root

    property string selectedTheme: "paper"
    readonly property string renderedTheme: Theme.themeName
    readonly property list<string> symbols: ["undo", "backspace", "enter", "plus", "close", "chevron-left", "chevron-right", "chevron-up", "chevron-down", "more", "graph", "copy"]
    readonly property list<string> symbolHints: ["Desfazer", "Limpar", "Aplicar", "Nova aba", "Fechar", "Anterior", "Proxima", "Ocultar", "Mostrar", "Mais", "Grafo", "Copiar"]
    readonly property list<string> chipTexts: ["Setor: IEE3", "Situacao: APL, AAL", "Semana: 202648 a 202649"]

    width: 980
    height: 600
    visible: true
    color: Theme.window
    title: "Controles"

    Binding {
        target: Theme
        property: "themeName"
        value: root.selectedTheme
    }

    // Stand-in for the search tabs view model, with the second tab chosen.
    QtObject {
        id: searchTabs
        readonly property var entries: [
            {
                "title": "Pesquisa atual",
                "tooltip": ""
            },
            {
                "title": "Pesquisa 1",
                "tooltip": ""
            },
            {
                "title": "Pesquisa 2",
                "tooltip": ""
            }
        ]
        readonly property int activeIndex: 1
        readonly property bool frozenActive: true
        function select(index) {
        }
        function close(index) {
        }
    }

    component SectionTitle: Label {
        Layout.fillWidth: true
        Layout.topMargin: Theme.spacingSm
        color: Theme.text
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeTitle
        font.weight: Font.DemiBold
    }

    component RowTag: Label {
        Layout.preferredWidth: 78
        Layout.alignment: Qt.AlignVCenter
        color: Theme.mutedText
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeMicro
    }

    // The face of a browser-style tab, as SamTabBar draws it: the chosen tab joins the page.
    component TabFace: Rectangle {
        required property bool active
        required property bool hot
        color: active ? Theme.window : hot ? Theme.panel : Theme.panelRaised
        border.color: Theme.border
        radius: Theme.radius

        Rectangle {
            visible: parent.active
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.leftMargin: 1
            anchors.rightMargin: 1
            height: Theme.radius + 1
            color: Theme.window
        }
        Rectangle {
            visible: parent.active
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            height: 2
            radius: 1
            color: Theme.accent
        }
    }

    Item {
        id: galleryContent

        objectName: "galleryContent"
        anchors.fill: parent
        anchors.margins: 16

        ColumnLayout {
            anchors.fill: parent
            spacing: Theme.gap

            SectionTitle {
                text: "1. Botoes de icone"
            }
            RowLayout {
                spacing: Theme.gap
                RowTag {
                    text: "Hoje"
                }
                Repeater {
                    model: [0x21B6, 0x232B, 0x23CE]
                    ActionButton {
                        required property int modelData
                        text: String.fromCharCode(modelData)
                        implicitWidth: 32
                        implicitHeight: 26
                        padding: Theme.spacingSm
                        font.pixelSize: Theme.fontSizeHeader
                    }
                }
                ActionButton {
                    text: "+"
                    implicitWidth: 32
                    implicitHeight: 28
                    padding: 8
                    font.pixelSize: Theme.fontSizeLabel
                }
                ActionButton {
                    text: "X"
                    implicitWidth: Theme.controlHeight
                }
                Repeater {
                    model: ["<", ">"]
                    ActionButton {
                        required property string modelData
                        text: modelData
                        implicitWidth: 22
                        implicitHeight: 26
                        padding: 0
                    }
                }
                ActionButton {
                    text: "..."
                    implicitWidth: 22
                    implicitHeight: Theme.filterRowHeight
                    padding: 0
                }
                ActionButton {
                    text: "Grafo"
                    implicitWidth: 42
                    implicitHeight: 19
                    padding: 0
                    font.pixelSize: Theme.fontSizeCaption
                }
                ActionButton {
                    text: "Copiar"
                    implicitWidth: 70
                    implicitHeight: 26
                    padding: 0
                }
            }
            RowLayout {
                spacing: Theme.spacingSm
                RowTag {
                    text: "Proposta"
                }
                Repeater {
                    model: root.symbols
                    IconButton {
                        required property string modelData
                        required property int index
                        objectName: "labIcon_" + modelData
                        symbol: modelData
                        hint: root.symbolHints[index]
                        danger: modelData === "close"
                    }
                }
                IconButton {
                    symbol: "undo"
                    hint: "Desligado"
                    enabled: false
                }
                IconButton {
                    symbol: "enter"
                    hint: "Pressionado"
                    down: true
                }
                Label {
                    Layout.leftMargin: Theme.gap
                    text: "pequeno:"
                    color: Theme.mutedText
                    font.pixelSize: Theme.fontSizeMicro
                }
                Repeater {
                    model: ["close", "chevron-left", "chevron-right", "chevron-down", "graph"]
                    IconButton {
                        required property string modelData
                        objectName: "labSmallIcon_" + modelData
                        symbol: modelData
                        hint: modelData
                        small: true
                    }
                }
            }
            RowLayout {
                spacing: Theme.spacingSm
                RowTag {
                    text: "Densidades"
                }
                Repeater {
                    model: ["compact", "normal", "comfortable"]
                    RowLayout {
                        id: densityGroup
                        required property string modelData
                        Layout.rightMargin: Theme.gap
                        spacing: 2
                        Repeater {
                            model: ["undo", "backspace", "enter"]
                            IconButton {
                                required property string modelData
                                symbol: modelData
                                hint: modelData
                                density: densityGroup.modelData
                            }
                        }
                    }
                }
            }

            SectionTitle {
                text: "2. Campo de busca com os tres botoes"
            }
            RowLayout {
                spacing: Theme.gap
                RowTag {
                    text: "Proposta"
                }
                Rectangle {
                    Layout.preferredWidth: 420
                    Layout.preferredHeight: 28
                    color: Theme.panelRaised
                    border.color: Theme.border
                    radius: Theme.radius

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 1
                        anchors.rightMargin: 1
                        spacing: 0
                        IconButton {
                            symbol: "undo"
                            hint: "Desfazer"
                        }
                        Label {
                            Layout.fillWidth: true
                            Layout.leftMargin: Theme.spacingSm
                            text: "Busca geral"
                            color: Theme.mutedText
                            font.pixelSize: Theme.fontSizeBody
                        }
                        IconButton {
                            symbol: "backspace"
                            hint: "Limpar"
                        }
                        IconButton {
                            symbol: "enter"
                            hint: "Aplicar"
                        }
                    }
                }
            }

            SectionTitle {
                text: "3. Abas de pesquisa"
            }
            RowLayout {
                spacing: Theme.gap
                RowTag {
                    text: "Hoje"
                }
                FrozenSearchTabBar {
                    Layout.fillWidth: true
                    tabs: searchTabs
                }
            }
            RowLayout {
                spacing: Theme.gap
                RowTag {
                    Layout.alignment: Qt.AlignTop
                    Layout.topMargin: Theme.gap
                    text: "Proposta"
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0

                    TabBar {
                        id: proposedTabs
                        Layout.fillWidth: true
                        implicitHeight: Theme.tabHeight
                        spacing: 2
                        currentIndex: searchTabs.activeIndex
                        background: Item {
                            Rectangle {
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                height: 1
                                color: Theme.border
                            }
                        }
                        Repeater {
                            model: searchTabs.entries
                            TabButton {
                                id: proposedTab
                                required property int index
                                required property var modelData
                                width: implicitWidth
                                implicitHeight: Theme.tabHeight
                                focusPolicy: Qt.NoFocus
                                leftPadding: Theme.cardPadding
                                rightPadding: proposedTab.index > 0 ? Theme.spacingSm : Theme.cardPadding
                                contentItem: RowLayout {
                                    spacing: Theme.spacingSm
                                    Label {
                                        text: proposedTab.modelData.title
                                        color: Theme.text
                                        font.family: Theme.fontFamily
                                        font.pixelSize: Theme.fontSizeBody
                                    }
                                    IconButton {
                                        visible: proposedTab.index > 0
                                        symbol: "close"
                                        hint: "Fechar aba"
                                        small: true
                                        danger: true
                                    }
                                }
                                background: TabFace {
                                    active: proposedTab.checked
                                    hot: proposedTab.hovered
                                }
                            }
                        }
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 34
                        color: Theme.window
                        border.color: Theme.border
                        Label {
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.left: parent.left
                            anchors.leftMargin: Theme.cardPadding
                            text: "conteudo da aba escolhida"
                            color: Theme.mutedText
                            font.pixelSize: Theme.fontSizeMicro
                        }
                    }
                }
            }

            SectionTitle {
                text: "4. Barra superior: Preferencias, tema e nova aba"
            }
            RowLayout {
                spacing: Theme.gap
                RowTag {
                    text: "Hoje"
                }
                ActionButton {
                    text: "+"
                    implicitWidth: 32
                    implicitHeight: 28
                    padding: 8
                    font.pixelSize: Theme.fontSizeLabel
                }
                ActionButton {
                    text: "Preferencias"
                    padding: 8
                    font.pixelSize: Theme.fontSizeLabel
                    implicitWidth: implicitContentWidth + leftPadding + rightPadding
                    implicitHeight: 28
                }
                Rectangle {
                    Layout.preferredWidth: 28
                    Layout.preferredHeight: 28
                    radius: 14
                    color: Theme.accent
                    border.color: Theme.border
                }
            }
            RowLayout {
                spacing: Theme.gap
                RowTag {
                    text: "Proposta"
                }
                ActionButton {
                    text: "Preferencias"
                    secondary: true
                    padding: 8
                    implicitWidth: implicitContentWidth + leftPadding + rightPadding
                    implicitHeight: 28
                }
                // The theme button: the icon button box with a color sample in place of a drawing.
                IconButton {
                    hint: "Tema"
                    Rectangle {
                        anchors.centerIn: parent
                        width: 14
                        height: 14
                        radius: 3
                        color: Theme.accent
                        border.color: Theme.border
                    }
                }
                ActionButton {
                    text: "+ Aba"
                    secondary: true
                    padding: 8
                    implicitWidth: implicitContentWidth + leftPadding + rightPadding
                    implicitHeight: 28
                }
            }

            SectionTitle {
                text: "5. Filtros aplicados"
            }
            RowLayout {
                spacing: Theme.spacingSm
                RowTag {
                    text: "Hoje (11 px)"
                }
                Repeater {
                    model: root.chipTexts
                    SummaryTag {
                        required property string modelData
                        text: modelData
                        compact: true
                        tagTextSize: 11
                        // The bar gives each tag room for its whole text.
                        preferredTagWidth: naturalWidth + 2 * Theme.gap
                    }
                }
            }
            RowLayout {
                spacing: Theme.spacingSm
                RowTag {
                    text: "Proposta"
                }
                Repeater {
                    model: root.chipTexts
                    Rectangle {
                        id: proposedChip
                        required property string modelData
                        implicitWidth: chipRow.implicitWidth + Theme.chipLabelMargin + Theme.spacingSm
                        implicitHeight: Theme.chipHeight
                        color: Theme.surface
                        border.color: Theme.accent
                        radius: Theme.radius

                        RowLayout {
                            id: chipRow
                            anchors.fill: parent
                            anchors.leftMargin: Theme.chipLabelMargin
                            anchors.rightMargin: Theme.spacingSm
                            spacing: Theme.spacingSm
                            Label {
                                text: proposedChip.modelData
                                color: Theme.text
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.chipFontSize
                            }
                            IconButton {
                                symbol: "close"
                                hint: "Remover filtro"
                                small: true
                            }
                        }
                    }
                }
            }

            Item {
                Layout.fillHeight: true
            }
        }
    }
}
