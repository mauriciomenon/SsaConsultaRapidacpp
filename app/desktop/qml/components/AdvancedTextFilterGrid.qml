pragma ComponentBehavior: Bound

import QtQuick
import SsaConsultaRapida

// Only the row containing an inline macro report grows; other rows stay compact.
Item {
    id: root
    required property var filterViewModel
    required property var textFilters
    required property var advanced
    signal applyRequested

    implicitHeight: gridFlow.childrenRect.height
    height: implicitHeight
    // Single source of truth: Theme.resolveGridLayout picks columns, gap and
    // cardWidth together so cards fill the row with no trailing empty space.
    readonly property var gridLayout: Theme.resolveGridLayout(root.width)
    // Text and reprogramming cards share the same compact height so their
    // titles land on the same baseline. Macro grows whenever its report
    // section is shown: rows, or the loading and error lines before any row.
    readonly property int textCellHeight: 56
    readonly property var macro: root.advanced.macro
    readonly property bool macroReportShown: !root.macro.reportGraphOnly && (root.macro.reportRows.length > 0 || root.macro.reportLoading || root.macro.reportError.length > 0)
    readonly property int macroCellHeight: root.macroReportShown ? 132 : textCellHeight - 4

    function heightForCell(cellIndex) {
        const columns = root.gridLayout.columns;
        return Math.floor(cellIndex / columns) === Math.floor(textRepeater.count / columns) ? root.macroCellHeight : root.textCellHeight - 4;
    }

    function prepareSmokeValues(columnKey, values) {
        for (var index = 0; index < gridFlow.children.length; ++index) {
            const child = gridFlow.children[index];
            if (child.key === columnKey)
                return child.prepareSmokeValues(values);
        }
        return null;
    }

    function smokeGeometry() {
        return {
            height: root.height,
            contentHeight: gridFlow.childrenRect.height
        };
    }

    Flow {
        id: gridFlow
        anchors.fill: parent
        spacing: root.gridLayout.spacing

        // Text filter cards (14 cells: Setor emissor, ..., Situacao parcial).
        Repeater {
            id: textRepeater
            model: root.textFilters

            AdvancedTextFilterCard {
                id: textDelegate
                required property int index
                property var loadedValueOptions: []
                property bool valueOptionsLoading: false
                property int loadedMaxValueLength: 0
                property string valueOptionsError: ""

                function reloadOptionState() {
                    loadedValueOptions = root.filterViewModel.columnValueOptionsFor(textDelegate.key);
                    valueOptionsLoading = root.filterViewModel.columnValueOptionsLoadingFor(textDelegate.key);
                    loadedMaxValueLength = root.filterViewModel.columnValueMaxLengthFor(textDelegate.key);
                    valueOptionsError = root.filterViewModel.columnValueOptionsErrorFor(textDelegate.key);
                }

                // A reset empties the open list; ask again so it does not stay empty until reopened.
                function refreshOpenValueList() {
                    if (textDelegate.valueListOpen)
                        root.filterViewModel.refreshColumnValueOptionsFor(textDelegate.key);
                }

                cardWidth: root.gridLayout.cardWidth
                cardHeight: root.heightForCell(index)
                contentHeight: root.textCellHeight - 4 - 2 * padding
                operatorModes: root.textFilters.operatorModes
                allValues: loadedValueOptions
                visibleValues: loadedValueOptions
                valuesLoading: valueOptionsLoading
                maxValueLength: loadedMaxValueLength
                valuesError: valueOptionsError

                Component.onCompleted: reloadOptionState()

                Connections {
                    target: root.filterViewModel
                    function onColumnValueOptionsChangedFor(key) {
                        if (key === textDelegate.key)
                            textDelegate.reloadOptionState();
                    }
                    function onColumnValueOptionsReset() {
                        textDelegate.reloadOptionState();
                        Qt.callLater(textDelegate.refreshOpenValueList);
                    }
                }

                onOptionsRequested: {
                    if (loadedValueOptions.length === 0 && !valueOptionsLoading)
                        root.filterViewModel.refreshColumnValueOptionsFor(textDelegate.key);
                }
                onOperatorModeRequested: function (mode) {
                    root.textFilters.setOperatorMode(textDelegate.key, mode);
                }
                onSelectedValueRequested: function (value) {
                    root.textFilters.updateFilterWithSelectedValue(textDelegate.key, value);
                }
                onMixedValuesReplacementRequested: function (includeValues, excludeValues) {
                    root.textFilters.replaceWithOperatorValueLists(textDelegate.key, includeValues, excludeValues);
                }
                onTextFilterClearRequested: root.textFilters.clearTextFilterAndApply(textDelegate.key)
            }
        }

        // Macro card (single cell, after Situacao parcial).
        Repeater {
            model: 1

            AdvancedMacroFilterCard {
                required property int index
                cardWidth: root.gridLayout.cardWidth
                cardHeight: root.macroCellHeight
                macro: root.advanced.macro
                onApplyRequested: root.applyRequested()
            }
        }

        // Reprogramming card (single cell, after Macro).
        Repeater {
            model: 1

            AdvancedReprogrammingFilterCard {
                required property int index
                cardWidth: root.gridLayout.cardWidth
                cardHeight: root.heightForCell(textRepeater.count + 1)
                contentHeight: root.textCellHeight - 4 - 2 * padding
                filterViewModel: root.filterViewModel
                derivation: root.advanced.derivation
                onApplyRequested: root.applyRequested()
            }
        }

        // Emission week card (single cell). YYYYWW range on semana_cadastro.
        Repeater {
            model: 1

            AdvancedWeekEmissionCard {
                required property int index
                cardWidth: root.gridLayout.cardWidth
                cardHeight: root.heightForCell(textRepeater.count + 2)
                contentHeight: root.textCellHeight - 4 - 2 * padding
                week: root.advanced.week
                onApplyRequested: root.applyRequested()
            }
        }

        // Execution week card (single cell). YYYYWW range on semana_executada.
        Repeater {
            model: 1

            AdvancedWeekExecutionCard {
                required property int index
                cardWidth: root.gridLayout.cardWidth
                cardHeight: root.heightForCell(textRepeater.count + 3)
                contentHeight: root.textCellHeight - 4 - 2 * padding
                week: root.advanced.week
                onApplyRequested: root.applyRequested()
            }
        }

        // Derivation card (single cell, last). all / root / derived / has / closed.
        Repeater {
            model: 1

            AdvancedDerivationFilterCard {
                required property int index
                cardWidth: root.gridLayout.cardWidth
                cardHeight: root.heightForCell(textRepeater.count + 4)
                contentHeight: root.textCellHeight - 4 - 2 * padding
                derivation: root.advanced.derivation
                onApplyRequested: root.applyRequested()
            }
        }
    }
}
