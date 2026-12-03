// Areas gallery that ThemeGallerySmokeTest renders (owner 2026-12-03): the detail tabs, the SAM
// browser bar, the per-column filters and the advanced filters with an indicator strip, each
// under what the application shows today. The indicator numbers are examples, not data.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

Window {
    id: root

    property string selectedTheme: "paper"
    readonly property string renderedTheme: Theme.themeName
    readonly property list<string> detailTabs: ["Campos", "Linha do tempo", "Transicoes"]
    readonly property list<string> columnLabels: ["Numero SSA", "Descricao", "Setor executor", "Solicitante"]
    readonly property list<string> filterLabels: ["Situacao", "Solicitante", "Status prazo", "Anomalia", "Situacao espera", "Macro"]
    readonly property list<string> filterValues: ["APL, AAL", "", "", "", "", ""]
    // Report families of the SAM, with example numbers only.
    readonly property var indicators: [
        {
            "family": "Emissao",
            "value": "12",
            "caption": "pendentes de aprovacao",
            "late": "",
            "trend": [3, 5, 4, 6, 5, 7]
        },
        {
            "family": "Planejamento",
            "value": "48",
            "caption": "pendentes",
            "late": "9 em espera",
            "trend": [7, 6, 6, 5, 6, 5]
        },
        {
            "family": "Programacao",
            "value": "31",
            "caption": "pendentes",
            "late": "7 em desvio",
            "trend": [4, 4, 5, 6, 6, 7]
        },
        {
            "family": "Execucao",
            "value": "120",
            "caption": "pendentes",
            "late": "14 atrasadas",
            "trend": [8, 7, 7, 6, 5, 5]
        }
    ]

    width: 980
    height: 816
    visible: true
    color: Theme.window
    title: "Areas"

    Binding {
        target: Theme
        property: "themeName"
        value: root.selectedTheme
    }

    component SectionTitle: Label {
        Layout.fillWidth: true
        Layout.topMargin: Theme.spacingSm
        color: Theme.text
        font.pixelSize: Theme.fontSizeTitle
        font.weight: Font.DemiBold
    }

    component RowTag: Label {
        Layout.preferredWidth: 78
        Layout.alignment: Qt.AlignTop
        Layout.topMargin: Theme.spacingSm
        color: Theme.mutedText
        font.pixelSize: Theme.fontSizeMicro
    }

    // One advanced filter as it is today: a label line and four boxes under it.
    component FilterCardToday: ColumnLayout {
        required property string label
        spacing: 3

        Label {
            Layout.preferredHeight: 16
            text: parent.label
            color: Theme.text
            font.pixelSize: Theme.fontSizeBody
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 4

            AppComboBox {
                Layout.preferredWidth: Theme.operatorWidth
                Layout.preferredHeight: Theme.filterRowHeight
                leftPadding: 0
                rightPadding: 0
                indicator: null
                model: ["="]
            }
            AppComboBox {
                Layout.fillWidth: true
                Layout.preferredHeight: Theme.filterRowHeight
                model: ["Valor"]
            }
            Repeater {
                model: ["...", "x"]
                ActionButton {
                    required property string modelData
                    text: modelData
                    implicitWidth: Theme.filterCommandWidth
                    implicitHeight: Theme.filterRowHeight
                    padding: 0
                    font.bold: false
                    font.pixelSize: Theme.fontSizeMicro
                }
            }
        }
    }

    // The proposal: one line and one box per filter; the clear button only with a value.
    component FilterLine: RowLayout {
        id: line

        required property string label
        required property string value
        spacing: Theme.gap

        Label {
            Layout.preferredWidth: 96
            text: line.label
            color: Theme.text
            font.pixelSize: Theme.fontSizeBody
            elide: Text.ElideRight
        }
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.filterRowHeight
            color: Theme.panelRaised
            border.color: line.value.length > 0 ? Theme.accent : Theme.border
            radius: Theme.radius

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Theme.gap
                anchors.rightMargin: Theme.spacingSm
                spacing: Theme.spacingSm

                Label {
                    text: "="
                    color: Theme.mutedText
                    font.pixelSize: Theme.fontSizeBody
                }
                Rectangle {
                    Layout.preferredWidth: 1
                    Layout.fillHeight: true
                    Layout.topMargin: 6
                    Layout.bottomMargin: 6
                    color: Theme.border
                }
                Label {
                    Layout.fillWidth: true
                    text: line.value.length > 0 ? line.value : "Valor"
                    color: line.value.length > 0 ? Theme.text : Theme.mutedText
                    font.pixelSize: Theme.fontSizeBody
                    elide: Text.ElideRight
                }
                IconButton {
                    visible: line.value.length > 0
                    symbol: "close"
                    hint: "Limpar"
                    small: true
                }
                IconButton {
                    symbol: "more"
                    hint: "Valores"
                    small: true
                }
            }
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
                text: "6. Abas de detalhes: Campos, Linha do tempo, Transicoes (painel e janela propria)"
            }
            RowLayout {
                spacing: Theme.gap
                RowTag {
                    text: "Hoje"
                }
                TabBar {
                    Layout.preferredWidth: 420
                    Layout.preferredHeight: Theme.controlHeight
                    currentIndex: 0
                    Repeater {
                        model: root.detailTabs
                        FilterTabButton {
                            required property string modelData
                            text: modelData
                        }
                    }
                }
            }
            RowLayout {
                spacing: Theme.gap
                RowTag {
                    text: "Proposta"
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0

                    TabBar {
                        Layout.fillWidth: true
                        implicitHeight: Theme.tabHeight
                        spacing: 2
                        currentIndex: 0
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
                            model: root.detailTabs
                            TabButton {
                                id: detailTab
                                required property string modelData
                                width: implicitWidth
                                implicitHeight: Theme.tabHeight
                                focusPolicy: Qt.NoFocus
                                leftPadding: Theme.cardPadding
                                rightPadding: Theme.cardPadding
                                contentItem: Label {
                                    text: detailTab.modelData
                                    color: Theme.text
                                    font.pixelSize: Theme.fontSizeBody
                                    verticalAlignment: Text.AlignVCenter
                                }
                                background: LabTabFace {
                                    active: detailTab.checked
                                    hot: detailTab.hovered
                                }
                            }
                        }
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        // Owner 2026-12-03: the page of the chosen tab read too small here. On the
                        // real screen it is the list of fields, in the text size of the fields.
                        Layout.preferredHeight: 56
                        color: Theme.window
                        border.color: Theme.border
                        Label {
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.left: parent.left
                            anchors.leftMargin: Theme.cardPadding
                            text: "campos da SSA escolhida"
                            color: Theme.text
                            font.pixelSize: Theme.fontSizeLabel
                        }
                    }
                }
            }

            SectionTitle {
                text: "7. Barra do navegador do SAM (aba interna e janela propria)"
            }
            RowLayout {
                spacing: 2
                RowTag {
                    Layout.rightMargin: Theme.gap - 2
                    text: "Hoje"
                }
                Repeater {
                    model: [0x2190, 0x2192, 0x21bb]
                    ToolButton {
                        required property int modelData
                        text: String.fromCharCode(modelData)
                        flat: true
                    }
                }
                Label {
                    Layout.fillWidth: true
                    Layout.leftMargin: Theme.spacingSm
                    text: "SAM - Consulta de SSA"
                    color: Theme.mutedText
                    font.pixelSize: Theme.fontSizeBody
                }
                Repeater {
                    model: ["-", "100%", "+", "Downloads (2)", "Abrir no navegador"]
                    ToolButton {
                        required property string modelData
                        text: modelData
                        flat: true
                    }
                }
            }
            RowLayout {
                spacing: 2
                RowTag {
                    Layout.rightMargin: Theme.gap - 2
                    text: "Proposta"
                }
                IconButton {
                    symbol: "arrow-left"
                    hint: "Voltar"
                }
                IconButton {
                    symbol: "arrow-right"
                    hint: "Avancar"
                    enabled: false
                }
                IconButton {
                    symbol: "reload"
                    hint: "Recarregar"
                }
                Label {
                    Layout.fillWidth: true
                    Layout.leftMargin: Theme.spacingSm
                    text: "SAM - Consulta de SSA"
                    color: Theme.mutedText
                    font.pixelSize: Theme.fontSizeBody
                }
                IconButton {
                    symbol: "minus"
                    hint: "Diminuir zoom"
                }
                Label {
                    Layout.preferredWidth: 40
                    text: "100%"
                    color: Theme.text
                    font.pixelSize: Theme.fontSizeBody
                    horizontalAlignment: Text.AlignHCenter
                }
                IconButton {
                    symbol: "plus"
                    hint: "Aumentar zoom"
                }
                IconButton {
                    Layout.leftMargin: Theme.gap
                    symbol: "download"
                    hint: "Downloads"
                }
                Label {
                    text: "2"
                    color: Theme.mutedText
                    font.pixelSize: Theme.fontSizeMicro
                }
                IconButton {
                    Layout.leftMargin: Theme.gap
                    symbol: "external"
                    hint: "Abrir no navegador"
                }
            }

            SectionTitle {
                text: "8. Filtros por coluna"
            }
            RowLayout {
                spacing: Theme.gap
                RowTag {
                    text: "Hoje"
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.gap
                    Repeater {
                        model: 2
                        RowLayout {
                            required property int index
                            Layout.fillWidth: true
                            spacing: Theme.gap
                            Label {
                                Layout.preferredWidth: 120
                                text: root.columnLabels[parent.index]
                                color: Theme.text
                                font.pixelSize: Theme.fontSizeLabel
                            }
                            AppTextField {
                                Layout.fillWidth: true
                                placeholderText: "Filtrar " + root.columnLabels[parent.index]
                                font.pixelSize: Theme.fontSizeBody
                            }
                            ActionButton {
                                text: "Aplicar"
                                implicitWidth: 72
                            }
                            ActionButton {
                                text: "Limpar"
                                implicitWidth: 70
                            }
                        }
                    }
                }
            }
            RowLayout {
                spacing: Theme.gap
                RowTag {
                    text: "Proposta"
                }
                GridLayout {
                    Layout.fillWidth: true
                    columns: 2
                    columnSpacing: Theme.cardPadding
                    rowSpacing: Theme.gap
                    Repeater {
                        model: root.columnLabels
                        RowLayout {
                            id: columnLine
                            required property string modelData
                            Layout.fillWidth: true
                            spacing: Theme.gap
                            Label {
                                Layout.preferredWidth: 96
                                text: columnLine.modelData
                                color: Theme.text
                                font.pixelSize: Theme.fontSizeBody
                            }
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: Theme.filterRowHeight
                                color: Theme.panelRaised
                                border.color: Theme.border
                                radius: Theme.radius
                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: Theme.gap
                                    anchors.rightMargin: Theme.spacingSm
                                    spacing: 0
                                    Label {
                                        Layout.fillWidth: true
                                        text: "Filtrar"
                                        color: Theme.mutedText
                                        font.pixelSize: Theme.fontSizeBody
                                    }
                                    IconButton {
                                        symbol: "backspace"
                                        hint: "Limpar"
                                        small: true
                                    }
                                    IconButton {
                                        symbol: "enter"
                                        hint: "Aplicar"
                                        small: true
                                    }
                                }
                            }
                        }
                    }
                }
            }

            SectionTitle {
                text: "9. Filtros avancados: seis filtros hoje e na proposta, com a faixa que sobra"
            }
            RowLayout {
                spacing: Theme.gap
                RowTag {
                    text: "Hoje"
                }
                GridLayout {
                    Layout.fillWidth: true
                    columns: 3
                    columnSpacing: Theme.cardPadding
                    rowSpacing: 18
                    Repeater {
                        model: root.filterLabels
                        FilterCardToday {
                            required property string modelData
                            Layout.fillWidth: true
                            label: modelData
                        }
                    }
                }
            }
            RowLayout {
                spacing: Theme.gap
                RowTag {
                    text: "Proposta"
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.cardPadding

                    GridLayout {
                        Layout.fillWidth: true
                        columns: 3
                        columnSpacing: Theme.cardPadding
                        rowSpacing: Theme.gap
                        Repeater {
                            model: root.filterLabels
                            FilterLine {
                                required property string modelData
                                required property int index
                                Layout.fillWidth: true
                                label: modelData
                                value: root.filterValues[index]
                            }
                        }
                    }
                    Label {
                        text: "Indicadores (numeros de exemplo, a definir com o dono)"
                        color: Theme.mutedText
                        font.pixelSize: Theme.fontSizeMicro
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.gap
                        Repeater {
                            model: root.indicators
                            Rectangle {
                                id: indicator
                                required property var modelData
                                Layout.fillWidth: true
                                Layout.preferredHeight: indicatorColumn.implicitHeight + 2 * Theme.gap
                                color: Theme.panelRaised
                                border.color: Theme.border
                                radius: Theme.radius

                                ColumnLayout {
                                    id: indicatorColumn
                                    anchors.fill: parent
                                    anchors.margins: Theme.gap
                                    spacing: 2

                                    Label {
                                        text: indicator.modelData.family
                                        color: Theme.mutedText
                                        font.pixelSize: Theme.fontSizeMicro
                                    }
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: Theme.gap
                                        Label {
                                            text: indicator.modelData.value
                                            color: Theme.text
                                            font.pixelSize: Theme.fontSizeHeader
                                            font.weight: Font.DemiBold
                                        }
                                        Label {
                                            Layout.fillWidth: true
                                            Layout.alignment: Qt.AlignBaseline
                                            text: indicator.modelData.caption
                                            color: Theme.text
                                            font.pixelSize: Theme.fontSizeMicro
                                            elide: Text.ElideRight
                                        }
                                        // Six weeks, oldest first.
                                        Row {
                                            Layout.alignment: Qt.AlignBottom
                                            spacing: 2
                                            Repeater {
                                                model: indicator.modelData.trend
                                                Rectangle {
                                                    required property int modelData
                                                    anchors.bottom: parent.bottom
                                                    width: 4
                                                    height: modelData * 2
                                                    color: Theme.accent
                                                }
                                            }
                                        }
                                    }
                                    Label {
                                        text: indicator.modelData.late
                                        color: Theme.dangerStrong
                                        font.pixelSize: Theme.fontSizeMicro
                                    }
                                }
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
