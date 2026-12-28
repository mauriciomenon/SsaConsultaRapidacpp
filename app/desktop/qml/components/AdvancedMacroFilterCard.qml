// Macro filter card: the user picks a predefined macro; its report shows as rows in the card and
// can open as a chart window.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import SsaConsultaRapida

// The same line as the other filter cards, so "Macro" lands on their baseline. The report
// table, when visible, is an extra child of the ColumnLayout under the line.
FilterCard {
    id: root
    required property var macro
    required property real cardWidth
    required property real cardHeight
    signal applyRequested
    readonly property bool graphOnly: root.macro.reportGraphOnly
    readonly property int reportRowCount: root.macro.reportRows.length
    // Card id (ColumnCatalog::advancedFilterCardKeys) and title, as the card selector lists it.
    readonly property string key: "macro"
    readonly property string label: "Macro"
    readonly property bool filterActive: root.macro.selectedMacro.length > 0
    readonly property real nameImplicitWidth: macroSelector.nameImplicitWidth
    // Fixed column widths and row height shared by the macro report header and list rows.
    readonly property int reportGroupColumnWidth: 92
    readonly property int reportWeekColumnWidth: 58
    readonly property int reportCountColumnWidth: 42
    readonly property int reportRowHeight: 18
    readonly property int reportBlockSpacing: 3
    readonly property int reportColumnSpacing: 6

    width: cardWidth
    height: cardHeight
    color: "transparent"
    border.color: "transparent"

    function macroIndex() {
        for (let index = 0; index < root.macro.options.length; ++index) {
            if (root.macro.options[index].value === root.macro.selectedMacro)
                return index;
        }
        return 0;
    }

    function selectedLabel() {
        for (let index = 0; index < root.macro.options.length; ++index) {
            if (root.macro.options[index].value === root.macro.selectedMacro)
                return root.macro.options[index].label;
        }
        return root.macro.selectedMacro;
    }

    function openGraph() {
        if (root.reportRowCount > 0)
            executadasReportWindow.show();
    }

    onGraphOnlyChanged: {
        if (graphOnly)
            root.openGraph();
    }
    onReportRowCountChanged: {
        if (graphOnly)
            root.openGraph();
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: root.reportBlockSpacing

        // One line: the macro, the report summary and the clear button (owner mockup, AreasLab
        // section 9); "Grafico" moved down to the header of the report rows. The box names the
        // field; the chosen macro goes to the tooltip (owner 2026-12-04).
        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.filterRowHeight
            spacing: Theme.spacingSm

            FilterNameBox {
                id: macroSelector
                Layout.minimumWidth: Theme.valueMinWidth
                Layout.fillWidth: true
                Layout.preferredHeight: Theme.filterRowHeight
                fieldName: root.label
                applied: root.filterActive
                appliedText: root.selectedLabel()
                textRole: "label"
                valueRole: "value"
                model: root.macro.options
                currentIndex: root.macroIndex()
                objectName: "macroSelector"
                onActivated: {
                    root.macro.selectedMacro = currentValue;
                    // Only a macro that wrote a filter stays selected (a report macro clears the
                    // selection): the search runs with it at once, as with the other cards.
                    if (root.macro.selectedMacro.length > 0)
                        root.applyRequested();
                }
            }

            Label {
                id: reportSummary
                objectName: "macroReportSummary"
                Layout.preferredWidth: Math.min(96, Math.max(60, root.cardWidth * 0.16))
                visible: root.macro.reportTitle.length > 0 || root.macro.reportLoading || root.macro.reportError.length > 0
                text: root.macro.reportLoading ? "Carregando" : root.macro.reportText
                textFormat: Text.PlainText
                color: root.macro.reportError.length > 0 ? Theme.danger : Theme.accentStrong
                font.pixelSize: Theme.fontSizeMicro
                horizontalAlignment: Text.AlignRight
                elide: Text.ElideRight
                // The graph-only macro shows its failure only here, about 9 characters wide.
                ToolTip.visible: reportSummaryHover.hovered && reportSummary.truncated
                ToolTip.text: reportSummary.text
                ToolTip.delay: Theme.toolTipDelayMs

                HoverHandler {
                    id: reportSummaryHover
                }
            }

            // Owner 2026-12-16: reserve the "..." column of AdvancedTextFilterCard on the first
            // row so the box ends at the same x, while the clear button stays in the last column.
            Item {
                Layout.preferredWidth: Theme.iconBoxSmall
                Layout.preferredHeight: Theme.iconBoxSmall
                Accessible.ignored: true
            }

            IconButton {
                visible: root.filterActive
                symbol: "close"
                hint: "Limpar macro"
                small: true
                onClicked: {
                    root.macro.selectedMacro = "";
                    root.applyRequested();
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 2
            visible: !root.graphOnly && (root.macro.reportRows.length > 0 || root.macro.reportLoading || root.macro.reportError.length > 0)

            RowLayout {
                Layout.fillWidth: true
                spacing: root.reportColumnSpacing

                Label {
                    Layout.preferredWidth: root.reportGroupColumnWidth
                    text: "Setor/Div"
                    textFormat: Text.PlainText
                    color: Theme.text
                    font.pixelSize: Theme.fontSizeMicro
                    elide: Text.ElideRight
                }
                Label {
                    Layout.preferredWidth: root.reportWeekColumnWidth
                    text: "Semana"
                    textFormat: Text.PlainText
                    color: Theme.text
                    font.pixelSize: Theme.fontSizeMicro
                }
                Label {
                    Layout.fillWidth: true
                    text: "Pessoa"
                    textFormat: Text.PlainText
                    color: Theme.text
                    font.pixelSize: Theme.fontSizeMicro
                    elide: Text.ElideRight
                }
                // Before "SSAs", so that heading stays over the counts.
                // Owner 2026-12-09: an icon where an icon fits, as the chart buttons of Analises.
                IconButton {
                    objectName: "macroGraphButton"
                    visible: root.reportRowCount > 0 && !root.graphOnly
                    symbol: "graph"
                    hint: "Gráfico"
                    small: true
                    onClicked: root.openGraph()
                }
                Label {
                    Layout.preferredWidth: root.reportCountColumnWidth
                    text: "SSAs"
                    textFormat: Text.PlainText
                    color: Theme.text
                    font.pixelSize: Theme.fontSizeMicro
                }
            }

            Label {
                Layout.fillWidth: true
                visible: root.macro.reportLoading || root.macro.reportError.length > 0
                text: root.macro.reportLoading ? "Carregando relatório" : root.macro.reportError
                textFormat: Text.PlainText
                color: root.macro.reportError.length > 0 ? Theme.danger : Theme.mutedText
                font.pixelSize: Theme.fontSizeMicro
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
            }

            ListView {
                id: macroReportList
                objectName: "macroReportList"
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 2
                reuseItems: true
                model: root.macro.reportRows
                ScrollBar.vertical: ScrollBar {}

                delegate: RowLayout {
                    id: reportRow
                    objectName: "macroReportRow"
                    required property var modelData
                    width: ListView.view.width
                    height: root.reportRowHeight
                    spacing: root.reportColumnSpacing

                    Label {
                        Layout.preferredWidth: root.reportGroupColumnWidth
                        text: reportRow.modelData.group
                        textFormat: Text.PlainText
                        color: Theme.text
                        font.pixelSize: Theme.fontSizeMicro
                        elide: Text.ElideRight
                    }
                    Label {
                        Layout.preferredWidth: root.reportWeekColumnWidth
                        text: reportRow.modelData.week
                        textFormat: Text.PlainText
                        color: Theme.text
                        font.pixelSize: Theme.fontSizeMicro
                    }
                    Label {
                        id: personLabel
                        Layout.fillWidth: true
                        text: reportRow.modelData.person
                        textFormat: Text.PlainText
                        color: Theme.text
                        font.pixelSize: Theme.fontSizeMicro
                        elide: Text.ElideRight
                        ToolTip.visible: personLabel.truncated && personHover.hovered
                        ToolTip.text: personLabel.text
                        ToolTip.delay: Theme.toolTipDelayMs

                        HoverHandler {
                            id: personHover
                        }
                    }
                    Label {
                        Layout.preferredWidth: root.reportCountColumnWidth
                        horizontalAlignment: Text.AlignRight
                        text: reportRow.modelData.count
                        textFormat: Text.PlainText
                        color: Theme.accentStrong
                        font.pixelSize: Theme.fontSizeMicro
                    }
                }
            }
        }
    }

    Window {
        id: executadasReportWindow
        objectName: "executadasReportWindow"
        transientParent: root.Window.window
        width: Math.min(1100, Screen.desktopAvailableWidth)
        height: Math.min(720, Screen.desktopAvailableHeight)
        minimumWidth: Math.min(760, Screen.desktopAvailableWidth)
        minimumHeight: Math.min(520, Screen.desktopAvailableHeight)
        title: root.macro.reportTitle
        color: Theme.window

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: Theme.gap
            spacing: Theme.gap

            AnalyticsChartCard {
                objectName: "executadasReportChart"
                Layout.fillWidth: true
                Layout.fillHeight: true
                title: root.macro.reportTitle
                chartType: "stackedBar"
                chartModel: root.macro.reportChart
                tableVisible: true
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.gap

                // Lot F: the trio says it is the period of this report; "Fechar" sits apart.
                Label {
                    text: "Período:"
                    color: Theme.mutedText
                    font.pixelSize: Theme.fontSizeBody
                }

                // Quick periods: rerun the report only; the grid filters stay as they are.
                Repeater {
                    model: [
                        {
                            label: "Semana",
                            period: "semana"
                        },
                        {
                            label: "Mês",
                            period: "mes"
                        },
                        {
                            label: "Ano",
                            period: "ano"
                        }
                    ]

                    ActionButton {
                        required property var modelData
                        objectName: "macroReportPeriod_" + modelData.period
                        text: modelData.label
                        enabled: !root.macro.reportLoading
                        onClicked: root.macro.showReportPeriod(modelData.period)
                    }
                }

                Item {
                    Layout.fillWidth: true
                }

                ActionButton {
                    text: "Fechar"
                    onClicked: executadasReportWindow.close()
                }
            }
        }
    }
}
