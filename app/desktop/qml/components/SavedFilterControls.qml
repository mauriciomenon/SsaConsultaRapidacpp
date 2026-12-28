// Saved filters: the Filtros menu (save, apply, remove, export, import, clear), the strip of
// saved filter tags and the dialog that names a new one.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

Item {
    id: root
    required property var viewModel
    required property var filterViewModel
    required property var preferenceFlow
    property string density: "normal"
    property real savedFiltersMaximumWidth: 0
    property bool inlineSavedFilters: true
    signal exportRequested
    signal exportFiltersRequested
    signal importFiltersRequested

    implicitWidth: controls.implicitWidth
    implicitHeight: controls.implicitHeight

    readonly property int savedFilterCount: preferenceFlow === null ? 0 : preferenceFlow.savedFilters.length
    readonly property int savedFilterTagSpacing: 5
    readonly property int tagContentSpacing: 3
    readonly property int tagLabelMargin: 6
    readonly property int overflowButtonSize: 22
    readonly property int saveFilterDialogWidth: 360
    // Cache visible count once per strip or filter change instead of scanning in every tag delegate.
    readonly property int visibleSavedFilters: visibleSavedFilterCount()

    function savedFilterChipWidth(filterName) {
        return Math.min(120, Math.max(64, Math.ceil(filterName.length * Theme.fontSizeMicro * 0.62) + 42));
    }

    function visibleSavedFilterCount() {
        const availableWidth = savedFilterStrip.width;
        const overflowWidth = root.overflowButtonSize;
        let usedWidth = 0;
        let visibleCount = 0;
        for (let index = 0; index < savedFilterCount; ++index) {
            const filter = preferenceFlow.savedFilters[index];
            const filterName = filter.name !== undefined ? String(filter.name) : "";
            const spacing = visibleCount > 0 ? root.savedFilterTagSpacing : 0;
            const reserveOverflow = index < savedFilterCount - 1 ? overflowWidth + root.savedFilterTagSpacing : 0;
            const nextWidth = usedWidth + spacing + savedFilterChipWidth(filterName) + reserveOverflow;
            if (nextWidth > availableWidth)
                break;
            usedWidth += spacing + savedFilterChipWidth(filterName);
            visibleCount += 1;
        }
        return visibleCount;
    }

    function openSaveFilterDialog() {
        if (root.preferenceFlow === null)
            return;
        if (!root.preferenceFlow.hasActiveFilter()) {
            root.preferenceFlow.notifyNoActiveFilter();
            return;
        }
        savedFilterName.text = root.preferenceFlow.suggestedFilterName();
        saveFilterDialog.open();
        savedFilterName.forceActiveFocus();
        savedFilterName.selectAll();
    }

    RowLayout {
        id: controls
        anchors.fill: parent
        spacing: Theme.gap

        ActionButton {
            id: filterMenuButton
            objectName: "mainFiltersButton"
            text: "Filtros"
            implicitWidth: Theme.filtersButtonWidth
            Layout.fillHeight: true
            Layout.preferredHeight: Theme.densityValue(root.density, 26, Theme.controlHeight, 34)
            ToolTip.visible: hovered
            ToolTip.text: "Filtros"
            ToolTip.delay: Theme.toolTipDelayMs
            Accessible.name: "Filtros"
            // Open in Overlay.overlay and clamp to window bounds below the button.
            onClicked: Theme.openPopupAt(filterMenu, Overlay.overlay, filterMenuButton, 0, filterMenuButton.height)

            AppMenu {
                id: filterMenu
                objectName: "mainFiltersMenu"

                MenuItem {
                    text: "Salvar Filtro"
                    onTriggered: root.openSaveFilterDialog()
                }
                MenuSeparator {
                    visible: root.savedFilterCount > 0
                }
                // P144: the items exist only while the menu is open. A closed menu rebuilt two
                // items per saved filter (up to 200 filters) on every save, removal and startup.
                Repeater {
                    model: filterMenu.visible && root.savedFilterCount > 0 ? root.preferenceFlow.savedFilters : []

                    delegate: MenuItem {
                        required property var modelData
                        readonly property string filterName: modelData.name !== undefined ? modelData.name : ""
                        text: "Aplicar: " + filterName
                        onTriggered: root.preferenceFlow.applySavedFilter(filterName)
                    }
                }
                MenuSeparator {
                    visible: root.savedFilterCount > 0
                }
                Repeater {
                    model: filterMenu.visible && root.savedFilterCount > 0 ? root.preferenceFlow.savedFilters : []

                    delegate: MenuItem {
                        required property var modelData
                        readonly property string filterName: modelData.name !== undefined ? modelData.name : ""
                        text: "Remover: " + filterName
                        onTriggered: root.preferenceFlow.removeSavedFilter(filterName)
                    }
                }
                MenuSeparator {}
                MenuItem {
                    text: "Exportar Lista"
                    onTriggered: root.exportRequested()
                }
                MenuSeparator {}
                MenuItem {
                    text: "Exportar Filtros"
                    onTriggered: root.exportFiltersRequested()
                }
                MenuItem {
                    text: "Importar Filtros"
                    onTriggered: root.importFiltersRequested()
                }
                MenuSeparator {}
                MenuItem {
                    text: "Limpar Filtros"
                    onTriggered: root.filterViewModel.resetFilters()
                }
            }
        }

        Item {
            id: savedFilterStrip
            objectName: "savedFilterStrip"
            visible: root.inlineSavedFilters && root.savedFilterCount > 0
            Layout.preferredWidth: root.inlineSavedFilters ? Math.max(0, root.savedFiltersMaximumWidth) : 0
            Layout.maximumWidth: root.inlineSavedFilters ? Math.max(0, root.savedFiltersMaximumWidth) : 0
            Layout.preferredHeight: Theme.densityValue(root.density, 26, Theme.controlHeight, 34)
            clip: true

            Row {
                id: savedFilterTags
                height: parent.height
                spacing: root.savedFilterTagSpacing

                // P144: no tags while the strip is hidden (the main window keeps it hidden).
                Repeater {
                    model: savedFilterStrip.visible ? root.preferenceFlow.savedFilters : []

                    Control {
                        id: savedFilterTag
                        required property int index
                        objectName: "savedFilterTag-" + index
                        required property var modelData
                        readonly property string filterName: modelData.name !== undefined ? modelData.name : ""
                        readonly property color effectiveBackground: savedFilterMouse.containsMouse ? Theme.accentSoft : Theme.panelRaised
                        visible: index < root.visibleSavedFilters
                        implicitWidth: root.savedFilterChipWidth(filterName)
                        implicitHeight: Theme.chipHeight
                        padding: 0
                        hoverEnabled: true
                        activeFocusOnTab: true
                        Accessible.role: Accessible.Button
                        Accessible.name: "Aplicar filtro salvo " + savedFilterTag.filterName
                        Accessible.onPressAction: savedFilterTag.applyFilter()
                        Keys.onReturnPressed: savedFilterTag.applyFilter()
                        Keys.onEnterPressed: savedFilterTag.applyFilter()
                        Keys.onSpacePressed: savedFilterTag.applyFilter()

                        function applyFilter() {
                            root.preferenceFlow.applySavedFilter(savedFilterTag.filterName);
                        }

                        ToolTip.visible: hovered && filterName.length > 0
                        ToolTip.text: filterName
                        ToolTip.delay: Theme.toolTipDelayMs

                        background: Rectangle {
                            color: savedFilterTag.effectiveBackground
                            border.color: Theme.border
                            radius: Theme.radius
                        }

                        contentItem: RowLayout {
                            spacing: root.tagContentSpacing

                            Label {
                                id: tagLabel
                                Layout.fillWidth: true
                                Layout.leftMargin: root.tagLabelMargin
                                text: savedFilterTag.filterName
                                textFormat: Text.PlainText
                                color: Theme.readableText(savedFilterTag.effectiveBackground, Theme.text)
                                font.pixelSize: Theme.fontSizeMicro
                                font.bold: false
                                elide: Text.ElideRight
                                verticalAlignment: Text.AlignVCenter
                            }

                            IconButton {
                                id: removeSavedFilter
                                objectName: "savedFilterRemove-" + savedFilterTag.index
                                symbol: "close"
                                hint: "Remover filtro"
                                Accessible.name: "Remover filtro salvo " + savedFilterTag.filterName
                                small: true
                                density: root.density
                                Layout.rightMargin: Theme.spacingSm
                                onClicked: root.preferenceFlow.removeSavedFilter(savedFilterTag.filterName)
                            }
                        }

                        MouseArea {
                            id: savedFilterMouse
                            anchors.fill: parent
                            anchors.rightMargin: removeSavedFilter.width + removeSavedFilter.Layout.rightMargin
                            hoverEnabled: true
                            onClicked: {
                                savedFilterTag.forceActiveFocus();
                                savedFilterTag.applyFilter();
                            }
                        }
                    }
                }

                ToolButton {
                    id: savedFilterOverflowButton
                    objectName: "savedFilterOverflowButton"
                    visible: root.visibleSavedFilters < root.savedFilterCount
                    width: root.overflowButtonSize
                    height: root.overflowButtonSize
                    text: "..."
                    padding: 0
                    palette.buttonText: Theme.text
                    font.pixelSize: Theme.fontSizeMicro
                    font.bold: false
                    ToolTip.visible: hovered
                    ToolTip.text: "Mais filtros salvos"
                    ToolTip.delay: Theme.toolTipDelayMs
                    Accessible.name: "Mais filtros salvos"
                    // Open in Overlay.overlay to escape savedFilterStrip clip and clamp to window bounds.
                    onClicked: Theme.openPopupAt(savedFilterOverflowMenu, Overlay.overlay, savedFilterOverflowButton, 0, savedFilterOverflowButton.height)

                    background: Rectangle {
                        color: savedFilterOverflowButton.hovered ? Theme.accentSoft : Theme.panelRaised
                        border.color: Theme.border
                        radius: Theme.radius
                    }

                    AppMenu {
                        id: savedFilterOverflowMenu
                        objectName: "savedFilterOverflowMenu"

                        Repeater {
                            model: savedFilterOverflowMenu.visible ? root.preferenceFlow.savedFilters : []

                            delegate: MenuItem {
                                required property var modelData
                                readonly property string filterName: modelData.name !== undefined ? modelData.name : ""
                                text: filterName
                                onTriggered: root.preferenceFlow.applySavedFilter(filterName)
                            }
                        }

                        MenuSeparator {}

                        Repeater {
                            model: savedFilterOverflowMenu.visible ? root.preferenceFlow.savedFilters : []

                            delegate: MenuItem {
                                required property var modelData
                                readonly property string filterName: modelData.name !== undefined ? modelData.name : ""
                                text: "Remover: " + filterName
                                onTriggered: root.preferenceFlow.removeSavedFilter(filterName)
                            }
                        }
                    }
                }
            }
        }
    }

    Dialog {
        id: saveFilterDialog
        objectName: "saveFilterDialog"
        parent: Overlay.overlay
        modal: true
        focus: true
        anchors.centerIn: Overlay.overlay
        width: root.saveFilterDialogWidth
        padding: Theme.cardPadding

        // The theme, as in the other questions: with the colors of the system the name of the field
        // was light text on a white box.
        background: Rectangle {
            color: Theme.panelRaised
            border.color: Theme.border
            radius: Theme.radius
        }

        contentItem: ColumnLayout {
            spacing: Theme.gap

            Label {
                Layout.fillWidth: true
                text: "Salvar filtro"
                color: Theme.text
                font.pixelSize: Theme.fontSizeTitle
                font.bold: true
            }

            Label {
                Layout.fillWidth: true
                text: "Nome do filtro"
                color: Theme.text
                font.pixelSize: Theme.fontSizeBody
            }

            AppTextField {
                id: savedFilterName
                Layout.fillWidth: true
                placeholderText: "Nome"
                onAccepted: saveFilterDialog.accept()
            }

            RowLayout {
                Layout.alignment: Qt.AlignRight
                Layout.topMargin: Theme.gap
                spacing: Theme.gap

                ActionButton {
                    objectName: "saveFilterCancel"
                    text: "Cancelar"
                    secondary: true
                    onClicked: saveFilterDialog.reject()
                }
                ActionButton {
                    objectName: "saveFilterAccept"
                    text: "Salvar"
                    onClicked: saveFilterDialog.accept()
                }
            }
        }

        onAccepted: root.preferenceFlow.saveCurrentFilter(savedFilterName.text)
    }
}
