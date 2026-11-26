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

    ColumnLayout {
        anchors.fill: parent
        spacing: 3

        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 16
            spacing: 4

            Label {
                Layout.preferredWidth: Math.min(180, Math.max(72, implicitWidth + 8))
                text: root.label
                color: Theme.text
                font.pixelSize: Theme.fontSizeBody
                elide: Text.ElideRight
            }

            Label {
                Layout.fillWidth: true
                visible: root.textFilter.length > 0
                text: root.textFilter
                textFormat: Text.PlainText
                color: Theme.accentStrong
                font.pixelSize: Theme.fontSizeMicro
                horizontalAlignment: Text.AlignLeft
                elide: Text.ElideRight
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.filterRowHeight
            spacing: 4

            AppComboBox {
                id: advancedOperator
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
                displayText: "Valor"
                ToolTip.visible: hovered && root.valuesLoading
                ToolTip.text: "Carregando valores"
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

            ActionButton {
                id: openMultiSelectButton
                text: "..."
                implicitWidth: Theme.filterCommandWidth
                implicitHeight: Theme.filterRowHeight
                padding: 0
                font.pixelSize: Theme.fontSizeMicro
                font.bold: false
                ToolTip.visible: hovered
                ToolTip.text: "Selecionar valores para incluir ou excluir"
                Accessible.name: "Selecionar valores de " + root.label
                ToolTip.delay: 0
                onClicked: valuePopup.openForCurrentFilter()
            }
            ActionButton {
                text: "x"
                implicitWidth: Theme.filterCommandWidth
                implicitHeight: Theme.filterRowHeight
                padding: 0
                font.bold: false
                font.pixelSize: Theme.fontSizeMicro
                ToolTip.visible: hovered
                ToolTip.text: "Limpar filtro"
                Accessible.name: "Limpar filtro " + root.label
                ToolTip.delay: 0
                onClicked: root.textFilterClearRequested()
            }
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
