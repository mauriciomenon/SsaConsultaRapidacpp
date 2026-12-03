// Layout study that ThemeGallerySmokeTest renders (owner 2026-12-03): the split of the main window
// as it is today and five other ways to split it, drawn to scale with the table rows each shows.
// The sizes are of a 1580 by 940 window at normal density.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

Window {
    id: root

    property string selectedTheme: "paper"
    readonly property string renderedTheme: Theme.themeName
    // Main.qml at 1580 by 940: the menu, the search block and the status line around the work
    // area (mainWorkSplitView), as measured on the smoke capture of 2026-12-03.
    readonly property int windowWidth: 1580
    readonly property int windowHeight: 940
    readonly property rect workArea: Qt.rect(8, 170, 1564, 722)
    // SsaTable.headerHeight and rowHeight at normal density.
    readonly property int tableHeaderHeight: 30
    readonly property int tableRowHeight: 30
    readonly property real drawingScale: 0.28
    readonly property var paneNames: ({
            "table": "Tabela",
            "details": "Detalhes",
            "filters": "Filtros",
            "indicators": "Indicadores",
            "drawer": "Filtros (gaveta)",
            "tabs": "Detalhes | Filtros | Indicadores",
            "sam": "Navegador do SAM"
        })
    property string heading: "10. Divisao da tela principal: hoje e cinco opcoes (janela de 1580 por 940, em escala)"
    // Each pane in pixels of the work area. Today's bottom band is 34% of the window height
    // (Theme.bottomPaneHeightRatio) and the saved details width. The first drawing is the one
    // the others are compared with; LayoutMixLab.qml draws other splits with this page.
    property var schemes: [
        {
            "key": "today",
            "title": "Hoje",
            "note": "Tabela em cima; embaixo, detalhes a esquerda e filtros a direita. Os filtros ficam sempre abertos e a quarta fileira deles ja rola.",
            "panes": [
                {
                    "kind": "table",
                    "x": 0,
                    "y": 0,
                    "w": 1564,
                    "h": 392
                },
                {
                    "kind": "details",
                    "x": 0,
                    "y": 402,
                    "w": 558,
                    "h": 320
                },
                {
                    "kind": "filters",
                    "x": 565,
                    "y": 402,
                    "w": 999,
                    "h": 320
                }
            ]
        },
        {
            "key": "a",
            "title": "A. Mesma divisao, faixa de baixo menor",
            "note": "Nada muda de lugar. Filtros com uma linha cada (16 cabem sem rolar) e a faixa de indicadores embaixo deles.",
            "panes": [
                {
                    "kind": "table",
                    "x": 0,
                    "y": 0,
                    "w": 1564,
                    "h": 456
                },
                {
                    "kind": "details",
                    "x": 0,
                    "y": 464,
                    "w": 558,
                    "h": 258
                },
                {
                    "kind": "filters",
                    "x": 565,
                    "y": 464,
                    "w": 999,
                    "h": 180
                },
                {
                    "kind": "indicators",
                    "x": 565,
                    "y": 652,
                    "w": 999,
                    "h": 70
                }
            ]
        },
        {
            "key": "b",
            "title": "B. Detalhes na lateral direita",
            "note": "Detalhes como coluna de leitura na altura toda; filtros numa faixa baixa sob a tabela. A tabela perde 428 px de largura.",
            "panes": [
                {
                    "kind": "table",
                    "x": 0,
                    "y": 0,
                    "w": 1136,
                    "h": 530
                },
                {
                    "kind": "filters",
                    "x": 0,
                    "y": 538,
                    "w": 1136,
                    "h": 184
                },
                {
                    "kind": "details",
                    "x": 1144,
                    "y": 0,
                    "w": 420,
                    "h": 722
                }
            ]
        },
        {
            "key": "c",
            "title": "C. Filtros em gaveta",
            "note": "Os filtros abrem pelo botao Filtros por cima da tabela e saem de cena ao aplicar; os aplicados continuam nos chips. Detalhes embaixo, na largura toda.",
            "panes": [
                {
                    "kind": "table",
                    "x": 0,
                    "y": 0,
                    "w": 1564,
                    "h": 494
                },
                {
                    "kind": "details",
                    "x": 0,
                    "y": 502,
                    "w": 1564,
                    "h": 220
                },
                {
                    "kind": "drawer",
                    "x": 1144,
                    "y": 0,
                    "w": 420,
                    "h": 494
                }
            ]
        },
        {
            "key": "d",
            "title": "D. Tres colunas",
            "note": "Filtros a esquerda (um por linha), tabela no meio, detalhes a direita. O maior numero de linhas e a menor largura de tabela.",
            "panes": [
                {
                    "kind": "filters",
                    "x": 0,
                    "y": 0,
                    "w": 300,
                    "h": 722
                },
                {
                    "kind": "table",
                    "x": 308,
                    "y": 0,
                    "w": 828,
                    "h": 722
                },
                {
                    "kind": "details",
                    "x": 1144,
                    "y": 0,
                    "w": 420,
                    "h": 722
                }
            ]
        },
        {
            "key": "e",
            "title": "E. Faixa de baixo com abas",
            "note": "Detalhes, Filtros e Indicadores dividem a mesma faixa, um de cada vez, na largura toda. Filtrar esconde os detalhes.",
            "panes": [
                {
                    "kind": "table",
                    "x": 0,
                    "y": 0,
                    "w": 1564,
                    "h": 474
                },
                {
                    "kind": "tabs",
                    "x": 0,
                    "y": 482,
                    "w": 1564,
                    "h": 240
                }
            ]
        }
    ]

    function tablePane(scheme) {
        return scheme.panes.find(pane => pane.kind === "table");
    }

    // Whole rows under the header.
    function tableRows(scheme) {
        return Math.floor((root.tablePane(scheme).h - root.tableHeaderHeight) / root.tableRowHeight);
    }

    function paneColor(kind) {
        if (kind === "table")
            return Theme.panel;
        if (kind === "details")
            return Theme.accentSoft;
        if (kind === "indicators")
            return Theme.rowAlt;
        if (kind === "sam")
            return Theme.borderSoft;
        return Theme.panelRaised;
    }

    width: 980
    height: 1110
    visible: true
    color: Theme.window
    title: "Divisao da tela principal"

    Binding {
        target: Theme
        property: "themeName"
        value: root.selectedTheme
    }

    Item {
        id: galleryContent

        objectName: "galleryContent"
        anchors.fill: parent
        anchors.margins: 16

        ColumnLayout {
            anchors.fill: parent
            spacing: Theme.gap

            Label {
                Layout.fillWidth: true
                text: root.heading
                color: Theme.text
                font.pixelSize: Theme.fontSizeTitle
                font.weight: Font.DemiBold
            }

            GridLayout {
                Layout.fillWidth: true
                columns: 2
                columnSpacing: Theme.cardPadding * 2
                rowSpacing: Theme.cardPadding

                Repeater {
                    model: root.schemes

                    ColumnLayout {
                        id: scheme

                        required property var modelData
                        readonly property int tableRows: root.tableRows(modelData)
                        readonly property int tableWidth: root.tablePane(modelData).w
                        readonly property var drawerPane: modelData.panes.find(pane => pane.kind === "drawer")

                        objectName: "layoutScheme_" + modelData.key
                        Layout.alignment: Qt.AlignTop
                        spacing: Theme.spacingSm

                        Label {
                            text: scheme.modelData.title
                            color: Theme.text
                            font.pixelSize: Theme.fontSizeLabel
                            font.weight: Font.DemiBold
                        }

                        // The whole window: menu, search block, work area and status line.
                        Rectangle {
                            Layout.preferredWidth: Math.round(root.windowWidth * root.drawingScale)
                            Layout.preferredHeight: Math.round(root.windowHeight * root.drawingScale)
                            color: Theme.window
                            border.color: Theme.border

                            Rectangle {
                                x: 1
                                y: 1
                                width: parent.width - 2
                                height: Math.round((root.workArea.y - 8) * root.drawingScale)
                                color: Theme.borderSoft

                                Label {
                                    anchors.centerIn: parent
                                    text: "menu, busca, chips e paginacao"
                                    color: Theme.mutedText
                                    font.pixelSize: Theme.fontSizeCaption
                                }
                            }
                            Rectangle {
                                x: 1
                                y: Math.round((root.workArea.y + root.workArea.height + 8) * root.drawingScale)
                                width: parent.width - 2
                                height: parent.height - y - 1
                                color: Theme.borderSoft
                            }

                            Repeater {
                                model: scheme.modelData.panes

                                Rectangle {
                                    id: pane

                                    required property var modelData
                                    readonly property bool drawer: modelData.kind === "drawer"
                                    // The name of a table stays left of the drawer that opens over it.
                                    readonly property real clearWidth: modelData.kind === "table" && scheme.drawerPane ? Math.round((scheme.drawerPane.x - modelData.x) * root.drawingScale) : width

                                    x: Math.round((root.workArea.x + modelData.x) * root.drawingScale)
                                    y: Math.round((root.workArea.y + modelData.y) * root.drawingScale)
                                    width: Math.round(modelData.w * root.drawingScale)
                                    height: Math.round(modelData.h * root.drawingScale)
                                    color: root.paneColor(modelData.kind)
                                    border.color: drawer ? Theme.accent : Theme.border
                                    border.width: drawer ? 2 : 1
                                    opacity: drawer ? 0.9 : 1.0
                                    radius: 2
                                    clip: true

                                    // The table shows its header and one line per row.
                                    Repeater {
                                        model: pane.modelData.kind === "table" ? scheme.tableRows + 1 : 0

                                        Rectangle {
                                            required property int index
                                            x: 1
                                            y: Math.round((root.tableHeaderHeight + index * root.tableRowHeight) * root.drawingScale)
                                            width: pane.width - 2
                                            height: 1
                                            color: Theme.borderSoft
                                        }
                                    }
                                    Rectangle {
                                        anchors.centerIn: paneText
                                        width: paneText.implicitWidth + Theme.gap
                                        height: paneText.implicitHeight + 2
                                        color: pane.color
                                        visible: pane.modelData.kind === "table"
                                    }
                                    Label {
                                        id: paneText

                                        x: Math.round((pane.clearWidth - width) / 2)
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: Math.min(implicitWidth, pane.clearWidth - 4)
                                        horizontalAlignment: Text.AlignHCenter
                                        // A pane can name its own tabs. A low pane has room for one line only.
                                        text: (pane.modelData.label || root.paneNames[pane.modelData.kind]) + (pane.height < 2 * (Theme.fontSizeCaption + 6) ? "  " : "\n") + pane.modelData.w + " x " + pane.modelData.h
                                        color: Theme.readableText(pane.color, Theme.text)
                                        font.pixelSize: Theme.fontSizeCaption
                                        wrapMode: Text.WordWrap
                                    }
                                }
                            }
                        }

                        Label {
                            text: "Tabela: " + scheme.tableRows + " linhas (hoje " + root.tableRows(root.schemes[0]) + "), " + scheme.tableWidth + " px de largura"
                            color: Theme.text
                            font.pixelSize: Theme.fontSizeBody
                        }
                        Label {
                            Layout.preferredWidth: Math.round(root.windowWidth * root.drawingScale)
                            text: scheme.modelData.note
                            color: Theme.mutedText
                            font.pixelSize: Theme.fontSizeMicro
                            wrapMode: Text.WordWrap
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
