// Reprogramming filter card: filters by the number of reprogrammings of an SSA, with a
// comparison operator and a list of the values found in the data.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

// Mirrors the visual layout of AdvancedTextFilterCard but binds to the
// reprogramming contract (derivation.*) instead of the text-filter one.
// Sized to one AdvancedTextFilterGrid cell width by the parent Flow.
FilterCard {
    id: root
    required property var filterViewModel
    required property var derivation
    required property real cardWidth
    required property real cardHeight
    signal applyRequested

    // Constant height received from parent - never derived from childrenRect
    // (binding loop lesson, see [QML-LAYOUT-LOOP]).
    width: cardWidth
    height: cardHeight
    color: "transparent"
    border.color: "transparent"

    readonly property string reprogrammingColumnKey: "num_reprogramacoes"
    readonly property string allWithReprogLabel: "Todas com Reprog."
    // Card id (ColumnCatalog::advancedFilterCardKeys) and title, as the card selector lists it.
    readonly property string key: "reprogramming"
    readonly property string label: "Reprogramações"
    readonly property int reprogrammingValueMinWidth: 60
    readonly property bool filterActive: root.derivation.onlyReprogrammed || root.derivation.reprogrammingValues.length > 0
    readonly property real nameImplicitWidth: valueSelector.nameImplicitWidth
    property var reprogrammingValueOptions: []
    property bool reprogrammingValueOptionsLoading: false
    property string reprogrammingValueOptionsError: ""
    property int reprogrammingMaxValueLength: 0
    readonly property int reprogrammingPopupWidth: Theme.valuePopupWidth(root.reprogrammingColumnKey, root.reprogrammingMaxValueLength, Overlay.overlay !== null ? Overlay.overlay.width : 0)

    function reloadReprogrammingOptionState() {
        reprogrammingValueOptions = root.filterViewModel.columnValueOptionsFor(reprogrammingColumnKey);
        reprogrammingValueOptionsLoading = root.filterViewModel.columnValueOptionsLoadingFor(reprogrammingColumnKey);
        reprogrammingValueOptionsError = root.filterViewModel.columnValueOptionsErrorFor(reprogrammingColumnKey);
        reprogrammingMaxValueLength = root.filterViewModel.columnValueMaxLengthFor(reprogrammingColumnKey);
    }

    // A reset empties the open list; ask again so it does not stay empty until reopened.
    function refreshOpenValueList() {
        if (valuesPopup.visible || valueSelector.popup.visible)
            root.filterViewModel.refreshColumnValueOptionsFor(root.reprogrammingColumnKey);
    }

    function currentValueText() {
        if (root.derivation.onlyReprogrammed)
            return root.allWithReprogLabel;
        if (root.derivation.reprogrammingValues.length > 0)
            return root.derivation.reprogrammingValues.join(", ");
        return "";
    }

    Component.onCompleted: reloadReprogrammingOptionState()

    Connections {
        target: root.filterViewModel
        function onColumnValueOptionsChangedFor(key) {
            if (key === root.reprogrammingColumnKey)
                root.reloadReprogrammingOptionState();
        }
        function onColumnValueOptionsReset() {
            root.reloadReprogrammingOptionState();
            Qt.callLater(root.refreshOpenValueList);
        }
    }

    // One line of controls (owner mockup, AreasLab section 9); the field name sits inside the value
    // box (owner 2026-12-04).
    RowLayout {
        anchors.fill: parent
        spacing: Theme.spacingSm

        // Operator combo: =, <=, >= (32px - same as AdvancedTextFilterCard.advancedOperator).
        AppComboBox {
            id: operatorSelector
            objectName: "reprogrammingOperatorSelector"
            Layout.preferredWidth: Theme.operatorWidth
            Layout.preferredHeight: Theme.filterRowHeight
            leftPadding: 0
            rightPadding: 0
            indicator: null
            popup.width: Theme.operatorPopupWidth
            model: root.derivation.reprogrammingModeOptions
            currentIndex: Math.max(0, root.derivation.reprogrammingModeOptions.indexOf(root.derivation.reprogrammingMode))
            displayText: currentText === "lte" ? "\u2264" : currentText === "gte" ? "\u2265" : "="
            onActivated: {
                root.derivation.reprogrammingMode = currentText;
                root.applyRequested();
            }
            delegate: ItemDelegate {
                required property string modelData
                width: operatorSelector.popup.width
                text: modelData === "lte" ? "\u2264" : modelData === "gte" ? "\u2265" : "="
            }
            ToolTip.visible: hovered
            ToolTip.text: "Operador: = Igual / <= Menor ou igual / >= Maior ou igual"
            ToolTip.delay: Theme.toolTipDelayMs
        }

        // Value combo: Todas com Reprog. | distinct values from DB. The box names the field; the
        // applied values go to the tooltip.
        FilterNameBox {
            id: valueSelector
            objectName: "reprogrammingValueSelector"
            // The abbreviation of "Todas com Reprog." below.
            fieldShortName: "Reprog."
            Layout.minimumWidth: root.reprogrammingValueMinWidth
            Layout.fillWidth: true
            Layout.preferredWidth: Math.max(80, root.width * 0.32)
            Layout.preferredHeight: Theme.filterRowHeight
            fieldName: root.label
            applied: root.filterActive
            appliedText: root.currentValueText()
            loading: root.reprogrammingValueOptionsLoading
            popup.width: root.reprogrammingPopupWidth
            model: [root.allWithReprogLabel].concat(root.reprogrammingValueOptions)
            onPressedChanged: {
                if (pressed)
                    root.filterViewModel.refreshColumnValueOptionsFor(root.reprogrammingColumnKey);
            }
            onActivated: {
                if (currentText === root.allWithReprogLabel) {
                    // The values go first: "only" is refused while there are any.
                    root.derivation.reprogrammingValues = [];
                    root.derivation.onlyReprogrammed = true;
                } else {
                    root.derivation.onlyReprogrammed = false;
                    root.derivation.reprogrammingValues = [currentText];
                }
                root.applyRequested();
            }
        }

        IconButton {
            id: openValuesButton
            symbol: "more"
            hint: "Selecionar valores"
            small: true
            Accessible.name: "Selecionar valores de reprogramação"
            onClicked: {
                valuesPopup.open();
            }
        }
        IconButton {
            objectName: "reprogrammingClearButton"
            visible: root.filterActive
            symbol: "close"
            hint: "Limpar filtro"
            small: true
            Accessible.name: "Limpar filtro de reprogramação"
            onClicked: {
                root.derivation.onlyReprogrammed = false;
                root.derivation.reprogrammingValues = [];
                root.applyRequested();
            }
        }
    }

    ReprogrammingValuePopup {
        id: valuesPopup
        filterViewModel: root.filterViewModel
        derivation: root.derivation
        trigger: openValuesButton
        columnKey: root.reprogrammingColumnKey
        allWithReprogLabel: root.allWithReprogLabel
        optionValues: root.reprogrammingValueOptions
        optionsLoading: root.reprogrammingValueOptionsLoading
        optionsError: root.reprogrammingValueOptionsError
        maxValueLength: root.reprogrammingMaxValueLength
        onOptionsRequested: root.reloadReprogrammingOptionState()
        onApplyRequested: root.applyRequested()
    }
}
