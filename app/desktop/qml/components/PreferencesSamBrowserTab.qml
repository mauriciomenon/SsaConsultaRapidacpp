// Navegador do SAM tab of Preferencias (owner 2026-12-08, item 17): the page of the SAM browser
// (follows the theme, always light or always dark), its zoom and the width of the SAM column of
// the main window. The SAM bar, the zoom keys and a drag of the column change the same options
// (item 19). A draft like the other tabs: "Aplicar" saves it.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

Rectangle {
    id: root
    required property var viewModel

    color: Theme.surface
    border.color: Theme.border
    radius: Theme.radius

    component SettingsLabel: Label {
        color: Theme.text
        font.bold: true
        font.pixelSize: Theme.fontSizeLabel
    }

    component DefaultLabel: Label {
        color: Theme.mutedText
        font.pixelSize: Theme.fontSizeBody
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
                text: "Pagina"
            }
            AppComboBox {
                id: pageModeCombo
                objectName: "preferencesSamPageMode"
                readonly property var modeOptions: ["theme", "light", "dark"]
                // What the list shows for each stored value above, in the same order.
                readonly property var modeLabels: ["Seguir o tema", "Sempre clara", "Sempre escura"]

                // The width of the longest choice, so the box keeps its size on a new choice (as
                // the "Colunas" box of PreferencesDetailsTab.qml).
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
                text: "Zoom (%)"
            }
            RowLayout {
                spacing: Theme.gap

                AppSpinBox {
                    objectName: "preferencesSamZoom"
                    from: root.viewModel.ui.samMinimumZoomPercent
                    to: root.viewModel.ui.samMaximumZoomPercent
                    modelValue: root.viewModel.ui.samZoomPercent
                    stepSize: 10
                    Layout.preferredWidth: Theme.settingsNumberWidth
                    onValueModified: root.viewModel.ui.samZoomPercent = value
                }
                DefaultLabel {
                    text: "Padrao: 100"
                }
            }

            SettingsLabel {
                text: "Largura da coluna (px)"
            }
            RowLayout {
                spacing: Theme.gap

                AppSpinBox {
                    objectName: "preferencesSamColumnWidth"
                    // 0 is half of the window; a width starts at the narrowest column.
                    from: 0
                    to: root.viewModel.ui.samMaximumColumnWidth
                    modelValue: root.viewModel.ui.samColumnWidth
                    stepSize: 20
                    Layout.preferredWidth: Theme.settingsNumberWidth
                    onValueModified: root.viewModel.ui.samColumnWidth = value
                }
                DefaultLabel {
                    text: "Padrao: 0 (metade da janela); menor largura: " + root.viewModel.ui.samMinimumColumnWidth
                }
            }
        }

        // Keeps the options at the top of the card.
        Item {
            Layout.fillHeight: true
        }
    }
}
