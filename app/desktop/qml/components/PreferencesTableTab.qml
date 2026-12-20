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
    // With no sort chosen the table shows the SSA number, descending (SqlQueryBuilder.cpp,
    // orderByClause); the two sort boxes show that.
    readonly property string unsortedColumnKey: "numero_ssa"
    readonly property string sortKeyShown: String(root.browse.sortColumnKey).length > 0 ? root.browse.sortColumnKey : root.unsortedColumnKey
    readonly property bool sortAscendingShown: String(root.browse.sortColumnKey).length > 0 && root.browse.sortAscending
    readonly property var sortChoices: root.browse.sortColumnChoices
    readonly property var sortOrderLabels: ["Crescente", "Decrescente"]

    // The width of a sort box: its longest choice and its paddings, so it never cuts a choice and
    // never changes with the one shown (UI rules 4 and 38). The letter is read here so the binding
    // measures again when it arrives or changes (advanceWidth() is a call, as in
    // ThemeColorsEditor.qml).
    function sortBoxWidth(box, labels) {
        if (sortChoiceMetrics.font.family !== Theme.fontFamily || sortChoiceMetrics.font.pixelSize !== Theme.fontSizeBody)
            return box.implicitWidth;
        const widest = labels.reduce((width, label) => Math.max(width, sortChoiceMetrics.advanceWidth(label)), 0);
        return Math.ceil(widest) + box.leftPadding + box.rightPadding + 2;
    }

    color: Theme.surface
    border.color: Theme.border
    radius: Theme.radius

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.cardPadding
        spacing: Theme.cardGap

        // Owner 2026-12-20 (P157 (9)): the sort of the table header, here too; it applies at once
        // and "Descartar" puts it back, as "Linhas por pagina". Claude choices, not asked to the
        // owner: the row above the list, every column offered by its whole name, each box as wide
        // as its longest choice (at "Maior" on an 800 px screen the standard widths passed the tab).
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.gap

            FontMetrics {
                id: sortChoiceMetrics
                font: sortColumnCombo.font
            }
            SettingsLabel {
                text: "Ordenar por"
            }
            AppComboBox {
                id: sortColumnCombo
                objectName: "preferencesSortColumn"
                Layout.preferredWidth: root.sortBoxWidth(sortColumnCombo, sortColumnCombo.model)
                model: root.sortChoices.map(choice => choice.label)
                currentIndex: root.sortChoices.findIndex(choice => choice.key === root.sortKeyShown)
                onActivated: index => root.browse.setSort(root.sortChoices[index].key, root.sortAscendingShown)
            }
            SettingsLabel {
                Layout.leftMargin: 2 * Theme.cardPadding - Theme.gap
                text: "Ordem"
            }
            AppComboBox {
                id: sortOrderCombo
                objectName: "preferencesSortOrder"
                Layout.preferredWidth: root.sortBoxWidth(sortOrderCombo, root.sortOrderLabels)
                model: root.sortOrderLabels
                currentIndex: root.sortAscendingShown ? 0 : 1
                onActivated: index => root.browse.setSort(root.sortKeyShown, index === 0)
            }
            Item {
                Layout.fillWidth: true
            }
        }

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
