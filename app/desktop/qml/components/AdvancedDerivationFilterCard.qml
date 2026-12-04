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
    readonly property real nameImplicitWidth: modeSelector.nameImplicitWidth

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

    // One line of controls (owner mockup, AreasLab section 9); the field name sits inside the mode
    // box and the applied mode goes to its tooltip (owner 2026-12-04).
    RowLayout {
        anchors.fill: parent
        spacing: Theme.spacingSm

        FilterNameBox {
            id: modeSelector
            objectName: "derivationModeSelector"
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.filterRowHeight
            fieldName: root.label
            applied: root.filterActive
            appliedText: root.modeLabels[root.derivation.derivationMode] || root.derivation.derivationMode
            model: root.derivation.derivationModeOptions
            currentIndex: Math.max(0, root.derivation.derivationModeOptions.indexOf(root.derivation.derivationMode))
            onActivated: {
                root.derivation.derivationMode = currentText;
                root.applyRequested();
            }
            delegate: ItemDelegate {
                required property string modelData
                width: modeSelector.popup.width
                text: root.modeLabels[modelData] || modelData
            }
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
