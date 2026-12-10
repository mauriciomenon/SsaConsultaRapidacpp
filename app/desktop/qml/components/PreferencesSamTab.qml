// SAM tab of Preferencias (owner 2026-12-09: "Navegador do SAM" above "Atualizacao do SAM", the tab
// named "SAM"). The browser part (owner 2026-12-08, item 17): the page of the SAM browser (follows
// the theme, always light or always dark), its zoom and the width of the SAM column of the main
// window; the SAM bar, the zoom keys and a drag of the column change the same options (item 19).
// A draft like the other tabs: "Aplicar" saves it. The refresh part is the SAM dialog's own
// options (SamRefreshSettings.qml), written when edited, and "Atualizar agora".
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

Rectangle {
    id: root
    required property var viewModel
    readonly property var workflows: root.viewModel.actions.workflows

    color: Theme.surface
    border.color: Theme.border
    radius: Theme.radius

    // Owner 2026-12-09: keep the same font family and body size as the option labels.
    component DefaultLabel: SettingsLabel {
        color: Theme.mutedText
    }

    // Scrolls when the window is too short for both parts; "Atualizar agora" stays in the corner.
    Flickable {
        id: samScroll
        anchors.fill: parent
        anchors.margins: Theme.cardPadding
        anchors.bottomMargin: Theme.cardPadding + refreshNow.height + Theme.cardGap
        contentHeight: samColumn.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}

        ColumnLayout {
            id: samColumn
            width: samScroll.width
            spacing: Theme.cardGap

            // Claude choice 2026-12-09, not asked to the owner: the soft line between the parts.
            SettingsPartTitle {
                objectName: "preferencesSamBrowserTitle"
                text: "Navegador do SAM"
            }

            GridLayout {
                columns: 2
                columnSpacing: Theme.gap
                rowSpacing: Theme.gap

                // The names of both parts in one column width, so their boxes line up.
                SettingsLabel {
                    id: pageModeName
                    Layout.minimumWidth: refreshSettings.labelColumnWidth
                    text: "Página"
                }
                AppComboBox {
                    id: pageModeCombo
                    objectName: "preferencesSamPageMode"
                    readonly property var modeOptions: ["theme", "light", "dark"]
                    // What the list shows for each stored value above, in the same order.
                    readonly property var modeLabels: ["Seguir o tema", "Sempre clara", "Sempre escura"]

                    // The width of the longest choice, so the box keeps its size on a new choice
                    // (as the "Colunas" box of PreferencesDetailsTab.qml).
                    Layout.preferredWidth: {
                        void pageModeMetrics.font; // advanceWidth() alone is no binding dependency
                        const widest = Math.max(...modeLabels.map(text => pageModeMetrics.advanceWidth(text)));
                        return Math.ceil(widest) + 2 + 2 * (pageModeCombo.leftPadding + pageModeCombo.rightPadding);
                    }
                    model: modeLabels
                    currentIndex: modeOptions.indexOf(root.viewModel.ui.samPageMode)
                    onActivated: function (index) {
                        root.viewModel.ui.samPageMode = modeOptions[index];
                    }

                    FontMetrics {
                        id: pageModeMetrics
                        font: pageModeCombo.font
                    }
                }

                SettingsLabel {
                    id: zoomName
                    Layout.minimumWidth: refreshSettings.labelColumnWidth
                    text: "Zoom (%)"
                }
                RowLayout {
                    spacing: Theme.gap

                    AppSpinBox {
                        objectName: "preferencesSamZoom"
                        from: root.viewModel.ui.samMinimumZoomPercent
                        to: root.viewModel.ui.samMaximumZoomPercent
                        modelValue: root.viewModel.ui.samZoomPercent
                        // Owner 2026-12-09: steps of 5%, 90% by default.
                        stepSize: 5
                        Layout.preferredWidth: Theme.settingsNumberWidth
                        onValueModified: root.viewModel.ui.samZoomPercent = value
                    }
                    DefaultLabel {
                        text: "Padrão: 90"
                    }
                }

                SettingsLabel {
                    id: columnWidthName
                    Layout.minimumWidth: refreshSettings.labelColumnWidth
                    text: "Largura da coluna (px)"
                }
                RowLayout {
                    spacing: Theme.gap

                    // Owner 2026-12-09: the explanation in a tip, not as text beside the box.
                    AppSpinBox {
                        objectName: "preferencesSamColumnWidth"
                        // 0 is half of the window; a width starts at the narrowest column.
                        from: 0
                        to: root.viewModel.ui.samMaximumColumnWidth
                        modelValue: root.viewModel.ui.samColumnWidth
                        stepSize: 20
                        Layout.preferredWidth: Theme.settingsNumberWidth
                        ToolTip.visible: hovered
                        ToolTip.text: "0: metade da janela. Menor largura: " + root.viewModel.ui.samMinimumColumnWidth + " px."
                        ToolTip.delay: 500
                        onValueModified: root.viewModel.ui.samColumnWidth = value
                    }
                    DefaultLabel {
                        text: "Padrão: 0"
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: Theme.borderSoft
            }

            SettingsPartTitle {
                objectName: "preferencesSamRefreshTitle"
                text: "Atualização do SAM"
            }

            SamRefreshSettings {
                id: refreshSettings
                objectName: "preferencesSamRefreshSettings"
                Layout.fillWidth: true
                labelWidth: Math.max(pageModeName.implicitWidth, zoomName.implicitWidth, columnWidthName.implicitWidth)
                workflowViewModel: root.workflows
            }
        }
    }

    ActionButton {
        id: refreshNow
        objectName: "preferencesSamRefreshNowButton"
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: Theme.cardPadding
        // Owner 2026-12-09: no loose pixel width; use the button's own implicitWidth.
        text: "Atualizar agora"
        enabled: root.workflows.samRefreshEnabled && !root.workflows.running
        onClicked: root.workflows.refreshSamNow()
    }
}
