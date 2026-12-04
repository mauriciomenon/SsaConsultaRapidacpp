pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

// Derivation filter: all SSAs, only root SSAs, only derived SSAs, SSAs with derived
// SSAs, or SSAs whose derived SSAs are all closed.
// Binds to derivation.derivationMode ("all" / "root" / "derived" / "has" / "closed").
FilterCard {
    id: root
    required property var derivation
    required property real cardWidth
    required property real cardHeight
    signal applyRequested
    // Card id (ColumnCatalog::advancedFilterCardKeys) and title, as the card selector lists it.
    readonly property string key: "derivation"
    readonly property string label: "Derivacao"
    readonly property bool filterActive: root.derivation.derivationMode !== "all"
    readonly property real labelImplicitWidth: cardLabel.implicitWidth

    width: cardWidth
    height: cardHeight
    padding: 3
    color: "transparent"
    border.color: "transparent"

    readonly property var modeLabels: ({
            "all": "Todas",
            "root": "So raiz",
            "derived": "So derivadas",
            "has": "Possui derivadas",
            "closed": "Derivadas encerradas"
        })

    // One line: the label, then the controls (owner mockup, AreasLab section 9).
    RowLayout {
        anchors.fill: parent
        spacing: Theme.spacingSm

        Label {
            id: cardLabel
            objectName: "advancedFilterLabel_" + root.key
            Layout.preferredWidth: root.labelWidth
            text: root.label
            color: Theme.text
            font.pixelSize: Theme.fontSizeBody
            elide: Text.ElideRight
        }

        // The applied mode shows in the box (it had a line of its own) and whole in the tooltip.
        AppComboBox {
            id: modeSelector
            objectName: "derivationModeSelector"
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.filterRowHeight
            leftPadding: 7
            rightPadding: 16
            model: root.derivation.derivationModeOptions
            currentIndex: Math.max(0, root.derivation.derivationModeOptions.indexOf(root.derivation.derivationMode))
            displayText: root.modeLabels[currentText] || currentText
            onActivated: {
                root.derivation.derivationMode = currentText;
                root.applyRequested();
            }
            delegate: ItemDelegate {
                required property string modelData
                width: modeSelector.popup.width
                text: root.modeLabels[modelData] || modelData
            }
            ToolTip.visible: hovered && root.filterActive
            ToolTip.text: modeSelector.displayText
            ToolTip.delay: 0
            Accessible.name: "Filtro de derivacao"
        }

        IconButton {
            objectName: "derivationClearButton"
            visible: root.filterActive
            symbol: "close"
            hint: "Limpar Derivacao"
            small: true
            Accessible.name: "Limpar filtro de derivacao"
            onClicked: {
                root.derivation.derivationMode = "all";
                root.applyRequested();
            }
        }
    }
}
