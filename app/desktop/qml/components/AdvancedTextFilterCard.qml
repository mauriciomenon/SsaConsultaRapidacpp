// Filter card of one text column: comparison operator, value combo, a popup to include or
// exclude several values and a clear button.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

FilterCard {
    id: root
    required property string key
    required property string label
    required property var operatorModes
    required property var allValues
    required property var visibleValues
    required property bool valuesLoading
    required property int maxValueLength
    required property string textFilter
    // The filter values as the query reads them (model roles parsed in C++).
    required property var includeValues
    required property var excludeValues
    required property int operatorIndex
    required property string operatorLabel
    property string valuesError: ""
    required property real cardWidth
    required property real cardHeight
    signal optionsRequested
    signal operatorModeRequested(string mode)
    signal selectedValueRequested(string value)
    signal mixedValuesReplacementRequested(var includeValues, var excludeValues)
    signal textFilterClearRequested
    // True while the value combo or the multi-select popup shows the value list.
    readonly property bool valueListOpen: valuePopup.visible || advancedValueSelector.popup.visible
    readonly property bool filterActive: root.textFilter.length > 0
    readonly property real labelImplicitWidth: cardLabel.implicitWidth

    function currentOperatorText() {
        if (root.operatorIndex >= 0 && root.operatorIndex < root.operatorModes.length) {
            const label = root.operatorModes[root.operatorIndex].label;
            if (label !== undefined && String(label).length > 0)
                return String(label);
        }
        return root.operatorLabel.length > 0 ? root.operatorLabel : "=";
    }

    function prepareSmokeValues(values) {
        root.allValues = values;
        root.maxValueLength = String(values[values.length - 1]).length;
        return valuePopup;
    }

    width: cardWidth
    height: cardHeight
    padding: 3
    color: "transparent"
    border.color: "transparent"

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

        AppComboBox {
            id: advancedOperator
            objectName: "advancedOperator_" + root.key
            Layout.preferredWidth: Theme.operatorWidth
            Layout.preferredHeight: Theme.filterRowHeight
            leftPadding: 0
            rightPadding: 0
            indicator: null
            popup.width: Theme.operatorPopupWidth
            textRole: "label"
            valueRole: "mode"
            model: root.operatorModes
            currentIndex: root.operatorIndex
            displayText: root.currentOperatorText()
            onActivated: root.operatorModeRequested(currentValue)
        }

        AppComboBox {
            id: advancedValueSelector
            objectName: "advancedValueSelector_" + root.key
            Layout.minimumWidth: Theme.valueMinWidth
            Layout.fillWidth: true
            Layout.preferredWidth: Math.max(Theme.valuePreferredWidth, root.cardWidth * Theme.valuePreferredRatio)
            Layout.preferredHeight: Theme.filterRowHeight
            leftPadding: 7
            rightPadding: 16
            popup.width: valuePopup.width
            enabled: root.operatorIndex >= 0
            model: root.visibleValues
            // The applied filter shows in the box (it had a line of its own), whole in the tooltip.
            displayText: root.filterActive ? root.textFilter : "Valor"
            ToolTip.visible: hovered && (root.valuesLoading || root.filterActive)
            ToolTip.text: root.valuesLoading ? "Carregando valores" : root.textFilter
            ToolTip.delay: 0
            onPressedChanged: {
                if (pressed)
                    root.optionsRequested();
            }
            onActivated: function (index) {
                if (root.valuesLoading)
                    return;
                if (index < 0 || index >= root.visibleValues.length)
                    return;
                root.selectedValueRequested(root.visibleValues[index]);
            }
        }

        IconButton {
            id: openMultiSelectButton
            objectName: "advancedValuesButton_" + root.key
            symbol: "more"
            hint: "Selecionar valores"
            small: true
            Accessible.name: "Selecionar valores de " + root.label
            onClicked: valuePopup.openForCurrentFilter()
        }
        IconButton {
            objectName: "advancedClearButton_" + root.key
            visible: root.filterActive
            symbol: "close"
            hint: "Limpar filtro"
            small: true
            Accessible.name: "Limpar filtro " + root.label
            onClicked: root.textFilterClearRequested()
        }
    }

    AdvancedTextValuePopup {
        id: valuePopup
        objectName: "advancedTextValuePopup_" + root.key
        trigger: openMultiSelectButton
        columnKey: root.key
        columnLabel: root.label
        allValues: root.allValues
        valuesLoading: root.valuesLoading
        maxValueLength: root.maxValueLength
        filterIncludeValues: root.includeValues
        filterExcludeValues: root.excludeValues
        valuesError: root.valuesError
        onOptionsRequested: root.optionsRequested()
        onOptionsRetryRequested: root.optionsRequested()
        onMixedValuesReplacementRequested: function (includeValues, excludeValues) {
            root.mixedValuesReplacementRequested(includeValues, excludeValues);
        }
    }
}
