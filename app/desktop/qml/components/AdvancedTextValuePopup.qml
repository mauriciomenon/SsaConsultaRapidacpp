// Value popup of a text filter card: searchable list of the column values where each one can be
// marked to include or to exclude, with apply and clear.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

Popup {
    id: root
    required property Item trigger
    required property string columnKey
    required property string columnLabel
    required property var allValues
    required property bool valuesLoading
    required property int maxValueLength
    // Values of the current filter as the query reads them, parsed in C++.
    required property var filterIncludeValues
    required property var filterExcludeValues
    property string valuesError: ""

    signal optionsRequested
    signal optionsRetryRequested
    signal mixedValuesReplacementRequested(var includeValues, var excludeValues)

    readonly property int roomInWindow: Overlay.overlay !== null ? Overlay.overlay.width : 0
    // The values set the width; the name of the field beside its two buttons is never cut (rule 38).
    readonly property int titleWidth: Math.ceil(titleRow.implicitWidth + root.leftPadding + root.rightPadding)
    readonly property int resolvedWidth: Math.max(Theme.valuePopupWidth(root.columnKey, root.maxValueLength, root.roomInWindow), root.roomInWindow > 0 ? Math.min(root.titleWidth, root.roomInWindow - Theme.popupMargin * 2) : root.titleWidth)
    // Height kept for everything outside the option list when the popup height is computed: a fixed
    // estimate, not measured.
    readonly property int popupChromeHeight: 100
    property string filterText: ""
    property var includeValues: []
    property var excludeValues: []
    readonly property var filteredValues: root.filterValues()
    property alias optionList: optionList

    parent: Overlay.overlay
    x: 0
    y: 0
    width: root.resolvedWidth
    height: 0
    modal: false
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    padding: Theme.popupPadding

    function containsValue(values, value) {
        return values.indexOf(value) >= 0;
    }

    function addUnique(values, value) {
        if (!root.containsValue(values, value))
            values.push(value);
    }

    function removeValue(values, value) {
        var index = values.indexOf(value);
        if (index >= 0)
            values.splice(index, 1);
    }

    function resetSelections() {
        root.includeValues = root.filterIncludeValues.slice();
        root.excludeValues = root.filterExcludeValues.slice();
    }

    function filterValues() {
        const needle = root.filterText.trim().toLocaleLowerCase();
        if (needle.length === 0)
            return root.allValues;
        var result = [];
        for (let index = 0; index < root.allValues.length; ++index) {
            const value = String(root.allValues[index]);
            if (value.toLocaleLowerCase().indexOf(needle) >= 0)
                result.push(value);
        }
        return result;
    }

    function resolvePopupGeometry(preferredHeight) {
        const overlayRoot = Overlay.overlay;
        if (overlayRoot === null)
            return ({
                    x: 0,
                    y: root.trigger.height + Theme.shortcutGap,
                    h: preferredHeight
                });
        const origin = root.trigger.mapToItem(overlayRoot, 0, 0);
        const win = root.trigger.Window.window;
        const boundsWidth = win !== null ? win.width : overlayRoot.width;
        const boundsHeight = win !== null ? win.height : overlayRoot.height;
        const originRightX = origin.x + root.trigger.width;
        const originBottomY = origin.y + root.trigger.height;
        const popupX = Theme.clampedPopupX(boundsWidth, originRightX, root.width);
        const belowHeight = Theme.clampedPopupHeightBelow(boundsHeight, originBottomY + Theme.shortcutGap, preferredHeight);
        if (belowHeight > 0) {
            return ({
                    x: popupX,
                    y: originBottomY + Theme.shortcutGap,
                    h: belowHeight
                });
        }
        return ({
                x: popupX,
                y: Theme.clampedPopupY(boundsHeight, origin.y, root.trigger.height, preferredHeight),
                h: Theme.clampedPopupHeight(boundsHeight, preferredHeight)
            });
    }

    function updatePopupPosition() {
        const requiredHeight = root.popupChromeHeight + Math.max(1, root.filteredValues.length) * Theme.popupOptionRowHeight;
        const preferredHeight = Math.min(requiredHeight, Theme.popupMaxHeight);
        const geometry = root.resolvePopupGeometry(preferredHeight);
        root.x = geometry.x;
        root.y = geometry.y;
        root.height = geometry.h;
    }

    function openForCurrentFilter() {
        root.filterText = "";
        root.resetSelections();
        root.open();
    }

    function activeDelegateCount() {
        var count = 0;
        for (let index = 0; index < optionList.count; ++index) {
            if (optionList.itemAtIndex(index) !== null)
                ++count;
        }
        return count;
    }

    onFilteredValuesChanged: {
        if (root.visible)
            root.updatePopupPosition();
    }
    onAboutToShow: {
        if (root.allValues.length === 0 && !root.valuesLoading && root.valuesError.length === 0)
            root.optionsRequested();
        root.updatePopupPosition();
    }
    onOpened: root.updatePopupPosition()
    onWidthChanged: {
        if (root.visible)
            root.updatePopupPosition();
    }

    PopupWindowFollower {
        popup: root
    }

    background: Rectangle {
        color: Theme.panelRaised
        border.color: Theme.border
        radius: Theme.radius
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.gap

        RowLayout {
            id: titleRow
            Layout.fillWidth: true
            spacing: Theme.gap

            Label {
                Layout.fillWidth: true
                text: root.columnLabel
                color: Theme.text
                font.pixelSize: Theme.fontSizeBody
                font.bold: true
                elide: Text.ElideRight
            }

            ActionButton {
                text: "Limpar"
                Accessible.name: "Limpar seleção de valores"
                implicitWidth: Theme.popupActionButtonWidth
                onClicked: {
                    root.includeValues = [];
                    root.excludeValues = [];
                }
            }

            ActionButton {
                text: "Aplicar"
                implicitWidth: Theme.popupActionButtonWidth
                enabled: !root.valuesLoading && root.valuesError.length === 0
                Accessible.name: "Aplicar seleção de valores"
                onClicked: {
                    root.mixedValuesReplacementRequested(root.includeValues, root.excludeValues);
                    root.close();
                }
            }
        }

        AppTextField {
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.filterRowHeight
            text: root.filterText
            placeholderText: "Buscar valor"
            font.pixelSize: Theme.fontSizeMicro
            onTextEdited: root.filterText = text
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.gap

            Label {
                Layout.fillWidth: true
                text: "Valor"
                color: Theme.mutedText
                font.pixelSize: Theme.fontSizeMicro
            }
            Label {
                Layout.preferredWidth: Theme.choiceColumnWidth
                text: "Incluir"
                color: Theme.mutedText
                font.pixelSize: Theme.fontSizeMicro
                horizontalAlignment: Text.AlignHCenter
            }
            Label {
                Layout.preferredWidth: Theme.choiceColumnWidth
                text: "Excluir"
                color: Theme.mutedText
                font.pixelSize: Theme.fontSizeMicro
                horizontalAlignment: Text.AlignHCenter
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            ValueOptionsStatus {
                anchors.centerIn: parent
                visible: root.valuesLoading || root.valuesError.length > 0 || root.allValues.length === 0
                loading: root.valuesLoading
                error: root.valuesError
                emptyText: "Sem valores carregados"
                retryObjectName: "advancedTextValueRetryButton_" + root.columnKey
                onRetryRequested: root.optionsRetryRequested()
            }

            ListView {
                id: optionList
                objectName: "advancedTextValueOptionList_" + root.columnKey
                anchors.fill: parent
                visible: !root.valuesLoading && root.valuesError.length === 0 && root.allValues.length > 0
                clip: true
                spacing: 2
                reuseItems: true
                model: root.visible ? root.filteredValues : null
                ScrollBar.vertical: ScrollBar {}

                delegate: RowLayout {
                    id: optionRow
                    required property string modelData
                    width: ListView.view.width
                    height: Theme.popupOptionRowHeight
                    spacing: Theme.gap

                    Label {
                        id: optionLabel
                        Layout.fillWidth: true
                        Layout.preferredHeight: Theme.popupOptionRowHeight
                        text: optionRow.modelData
                        textFormat: Text.PlainText
                        color: Theme.text
                        font.pixelSize: Theme.fontSizeMicro
                        elide: Text.ElideRight
                        ToolTip.visible: optionLabel.truncated && optionHover.hovered
                        ToolTip.text: optionLabel.text
                        ToolTip.delay: Theme.toolTipDelayMs

                        HoverHandler {
                            id: optionHover
                        }
                    }

                    Item {
                        Layout.preferredWidth: Theme.choiceColumnWidth
                        Layout.preferredHeight: Theme.popupOptionRowHeight

                        AppCheckBox {
                            anchors.centerIn: parent
                            width: Theme.checkBoxSize
                            height: Theme.checkBoxSize
                            spacing: 0
                            text: ""
                            Accessible.name: "Incluir " + optionRow.modelData
                            checked: root.containsValue(root.includeValues, optionRow.modelData)
                            onClicked: {
                                var includes = root.includeValues.slice();
                                var excludes = root.excludeValues.slice();
                                if (checked) {
                                    root.addUnique(includes, optionRow.modelData);
                                    root.removeValue(excludes, optionRow.modelData);
                                } else {
                                    root.removeValue(includes, optionRow.modelData);
                                }
                                root.includeValues = includes;
                                root.excludeValues = excludes;
                            }
                        }
                    }

                    Item {
                        Layout.preferredWidth: Theme.choiceColumnWidth
                        Layout.preferredHeight: Theme.popupOptionRowHeight

                        AppCheckBox {
                            anchors.centerIn: parent
                            width: Theme.checkBoxSize
                            height: Theme.checkBoxSize
                            spacing: 0
                            text: ""
                            Accessible.name: "Excluir " + optionRow.modelData
                            checked: root.containsValue(root.excludeValues, optionRow.modelData)
                            onClicked: {
                                var includes = root.includeValues.slice();
                                var excludes = root.excludeValues.slice();
                                if (checked) {
                                    root.addUnique(excludes, optionRow.modelData);
                                    root.removeValue(includes, optionRow.modelData);
                                } else {
                                    root.removeValue(excludes, optionRow.modelData);
                                }
                                root.includeValues = includes;
                                root.excludeValues = excludes;
                            }
                        }
                    }
                }
            }
        }
    }
}
