// Tabela tab of Preferencias: the rows per page of the search tab on screen, and the visible
// columns with their widths, kept as a draft until "Aplicar" of the window ("Aplicar": owner
// 2026-12-07, questionnaire 4; the draft and one window footer instead of "Aplicar colunas" and
// "Reverter colunas" are a Claude choice 2026-12-07, not asked to the owner).
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

// In a card with the same padding as the other tabs: without it the rows touched the edge of the
// window frame and the content jumped sideways between tabs.
Rectangle {
    id: root
    objectName: "preferencesTableTab"
    required property var viewModel
    // The search tab on screen: its rows per page, the same value the pager shows.
    required property var browse
    // Its columns, as in the "Alterar colunas visiveis" window (review 2026-12-04: on a search
    // tab the list changed the hidden live search).
    required property var columns
    required property var columnFlow
    // The window gives the list its own filter when it opens and drops a pending one when it closes.
    property alias columnList: preferencesColumnList
    // Owner 2026-12-09: the buttons of the row share one width, the widest implicitWidth of the
    // group, with no loose pixel widths.
    readonly property int actionButtonWidth: Math.ceil(Math.max(selectAllButton.implicitWidth, restoreDefaultButton.implicitWidth))

    color: Theme.surface
    border.color: Theme.border
    radius: Theme.radius

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.cardPadding
        spacing: Theme.cardGap

        // Owner 2026-12-09: "Colunas visiveis e largura da tabela", the line above the list, is
        // the tip of the box and of the width of each row now (ColumnConfigList.qml).
        // Owner 2026-12-16 (P181 (2)): filter field on the left and "Linhas por pagina" with the
        // reduced spin box on the right of the same row.
        ColumnConfigList {
            id: preferencesColumnList

            Layout.fillWidth: true
            Layout.fillHeight: true
            // The card already gives the margin.
            contentMargin: 0
            viewModel: root.columns
            filterTrailing: Component {
                RowLayout {
                    spacing: Theme.gap

                    SettingsLabel {
                        objectName: "preferencesPageSizeLabel"
                        text: "Linhas por página"
                    }
                    PageSizeSpinBox {
                        objectName: "preferencesPageSize"
                        browse: root.browse
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.gap

            ActionButton {
                id: selectAllButton
                Layout.preferredWidth: root.actionButtonWidth
                Layout.minimumWidth: root.actionButtonWidth
                text: "Selecionar tudo"
                onClicked: root.columns.selectAll()
            }
            ActionButton {
                id: restoreDefaultButton
                objectName: "preferencesColumnsRestoreDefault"
                Layout.preferredWidth: root.actionButtonWidth
                Layout.minimumWidth: root.actionButtonWidth
                text: "Restaurar padrão"
                onClicked: columnsRestoreConfirm.open()
            }
        }
    }

    RestoreListConfirm {
        id: columnsRestoreConfirm
        objectName: "preferencesColumnsRestoreConfirm"
        onAccepted: root.columnFlow.resetColumnSettings()
    }
}
