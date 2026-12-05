// Tabela tab of Preferencias: the rows per page of the search tab on screen, and the visible
// columns with their widths, kept as a draft until "Aplicar colunas".
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

// In a card with the same padding as the other tabs: without it the rows touched the edge of the
// window frame and the content jumped sideways between tabs.
Rectangle {
    id: root
    required property var viewModel
    // The search tab on screen: its rows per page, the same value the pager shows.
    required property var browse
    // Its columns, as in the "Alterar colunas visiveis" window (review 2026-12-04: on a search
    // tab the list changed the hidden live search).
    required property var columns
    required property var columnFlow
    // The window gives the list its own filter when it opens and drops a pending one when it closes.
    property alias columnList: preferencesColumnList

    color: Theme.surface
    border.color: Theme.border
    radius: Theme.radius

    component SettingsLabel: Label {
        color: Theme.text
        font.bold: true
        font.pixelSize: Theme.fontSizeLabel
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.cardPadding
        spacing: Theme.cardGap

        GridLayout {
            columns: 2
            columnSpacing: Theme.gap
            rowSpacing: Theme.gap

            SettingsLabel {
                text: "Linhas por pagina"
            }
            PageSizeSpinBox {
                objectName: "preferencesPageSize"
                browse: root.browse
                Layout.preferredWidth: 120
            }
        }

        Label {
            Layout.fillWidth: true
            text: "Colunas visiveis e largura da tabela"
            color: Theme.mutedText
            font.pixelSize: Theme.fontSizeBody
            elide: Text.ElideRight
        }

        ColumnConfigList {
            id: preferencesColumnList

            Layout.fillWidth: true
            Layout.fillHeight: true
            // The card already gives the margin.
            contentMargin: 0
            viewModel: root.columns
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.gap

            ActionButton {
                text: "Selecionar tudo"
                implicitWidth: 132
                onClicked: root.columns.selectAll()
            }
            ActionButton {
                text: "Restaurar padrao"
                implicitWidth: 140
                onClicked: root.columnFlow.resetColumnSettings()
            }

            Item {
                Layout.fillWidth: true
            }

            ActionButton {
                text: "Aplicar colunas"
                implicitWidth: 140
                onClicked: root.columnFlow.applyColumnSettings()
            }
            ActionButton {
                text: "Reverter colunas"
                implicitWidth: 148
                onClicked: root.columnFlow.discardColumnSettings()
            }
        }

        PreferencesSectionDefaults {
            Layout.fillWidth: true
            preferenceFlow: root.viewModel.preferenceFlow
            section: "table"
        }
    }
}
