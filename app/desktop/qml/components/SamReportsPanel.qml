// SAM reports panel (activity B, B-R3a): the SAM reports by family, the five main ones in bold, an
// open button that asks the view model for the report page in a SAM tab, and the time of the last
// download of each report. No import here: only some file names have an import profile.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

ScrollView {
    id: root
    objectName: "samReportsPanel"

    // SamReportsViewModel: families [{name, reports: [{key, family, title, main, ready,
    // importable, note, lastDownload}]}] and openReport(key).
    required property var viewModel

    padding: Theme.gap
    clip: true
    // A long title is cut, never scrolled sideways.
    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

    ColumnLayout {
        width: root.availableWidth
        spacing: Theme.spacingSm

        Label {
            objectName: "samReportsHeader"
            text: "Relatórios do SAM"
            color: Theme.text
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeTitle
            font.bold: true
            // Owner 2026-12-09: one report at a time; a tip, not a sentence on the panel.
            ToolTip.visible: headerHover.hovered
            ToolTip.delay: Theme.toolTipDelayMs
            ToolTip.text: "Um relatório por vez: vários em paralelo podem dar timeout em um deles e perder tudo."

            HoverHandler {
                id: headerHover
            }
        }

        Repeater {
            // Null in a SAM area built without the reports (tests, builds without the SAM site).
            model: root.viewModel === null ? [] : root.viewModel.families

            delegate: ColumnLayout {
                id: group
                required property var modelData
                Layout.fillWidth: true
                Layout.topMargin: Theme.gap
                spacing: Theme.spacingSm

                Label {
                    objectName: "samReportFamily_" + group.modelData.name
                    text: group.modelData.name
                    color: Theme.mutedText
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeLabel
                }

                Repeater {
                    model: group.modelData.reports

                    delegate: RowLayout {
                        id: row
                        required property var modelData
                        objectName: "samReportRow_" + row.modelData.key
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.gap
                        spacing: Theme.gap

                        Label {
                            objectName: "samReportTitle_" + row.modelData.key
                            Layout.fillWidth: true
                            text: row.modelData.title
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            color: Theme.text
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeBody
                            font.bold: row.modelData.main
                            // Owner 2026-12-09: how to run it on the SAM page, as a tip.
                            ToolTip.visible: titleHover.hovered && row.modelData.note.length > 0
                            ToolTip.delay: Theme.toolTipDelayMs
                            ToolTip.text: row.modelData.note

                            HoverHandler {
                                id: titleHover
                            }
                        }
                        Label {
                            objectName: "samReportLastDownload_" + row.modelData.key
                            visible: text.length > 0
                            text: row.modelData.lastDownload
                            textFormat: Text.PlainText
                            color: Theme.mutedText
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeBody
                        }
                        IconButton {
                            objectName: "samReportOpenButton_" + row.modelData.key
                            symbol: "external"
                            hint: row.modelData.ready ? "Abrir" : "Sem endereço"
                            enabled: row.modelData.ready
                            onClicked: root.viewModel.openReport(row.modelData.key)
                        }
                    }
                }
            }
        }
    }
}
