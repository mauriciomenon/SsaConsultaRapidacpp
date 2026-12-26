// Confirmation dialog for replacing SAM relation report derivations (owner 2026-12-17/18, P191):
// shows counts (removed/added/kept), removed breakdown by relation type, a scrolling sample of
// removed parent/child pairs and retired report count before replacing.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

Dialog {
    id: root
    property int kept: 0
    property int added: 0
    property int removed: 0
    property var removedSample: []
    property int reportsRetired: 0
    property var removedByType: []
    property Item hostOverlay: null
    property Item triggerItem: null
    property bool resolvingGeometry: false

    readonly property int baseDialogWidth: 480
    readonly property int minDialogDimension: 200
    readonly property int maxVisiblePairRows: 6
    readonly property real pairRowHeightFactor: 1.7
    readonly property int separatorThickness: 1
    readonly property int equalColumnWeight: 1
    readonly property int preferredDialogWidth: Math.round(root.baseDialogWidth * Math.max(1, Theme.fontScale))
    readonly property int pairRowHeight: Math.max(Theme.popupOptionRowHeight, Math.ceil(Theme.fontSizeBody * root.pairRowHeightFactor))
    readonly property int desiredListHeight: Math.min(root.maxVisiblePairRows, Math.max(1, root.removedSample ? root.removedSample.length : 0)) * root.pairRowHeight
    property int pairListHeight: 0
    readonly property int extraRemovedCount: Math.max(0, root.removed - (root.removedSample ? root.removedSample.length : 0))

    modal: true
    focus: true
    padding: Theme.cardPadding

    function formatPtBrInt(value) {
        const integer = Math.trunc(Number(value));
        const sign = integer < 0 ? "-" : "";
        return sign + String(Math.abs(integer)).replace(/\B(?=(\d{3})+(?!\d))/g, ".");
    }

    // Resolves width, scrolling list height, total height and clamped X/Y together in overlay coordinates.
    function resolvePopupGeometry() {
        if (root.resolvingGeometry)
            return;
        const host = root.hostOverlay !== null ? root.hostOverlay : root.triggerItem;
        if (host === null)
            return;
        root.resolvingGeometry = true;
        try {
            if (root.parent !== host)
                root.parent = host;
            const maxWidth = Math.max(root.minDialogDimension, host.width - 2 * Theme.popupMargin);
            const resolvedWidth = Math.min(root.preferredDialogWidth, maxWidth);
            root.width = resolvedWidth;

            const maxHeight = Math.max(root.minDialogDimension, host.height - 2 * Theme.popupMargin);
            // The layout answers with the list height it last laid out, so the rest of the dialog is
            // measured against that one. Measured against the wanted height, a list that had to
            // shrink made the two heights chase each other and the program hung (2026-12-26).
            const listShown = root.removed > 0 && root.removedSample && root.removedSample.length > 0;
            const restHeight = Math.ceil(contentColumn.implicitHeight + root.topPadding + root.bottomPadding) - (listShown ? root.pairListHeight : 0);
            root.pairListHeight = Math.max(root.pairRowHeight, Math.min(root.desiredListHeight, maxHeight - restHeight));

            const resolvedHeight = Math.min(maxHeight, restHeight + (listShown ? root.pairListHeight : 0));
            root.height = resolvedHeight;

            const position = root.triggerItem !== null ? root.triggerItem.mapToItem(host, 0, root.triggerItem.height) : Qt.point(Theme.popupMargin, Theme.popupMargin);
            root.x = Theme.clampedPopupX(host.width, position.x + resolvedWidth, resolvedWidth);
            root.y = Theme.clampedPopupY(host.height, position.y, 0, resolvedHeight);
        } finally {
            root.resolvingGeometry = false;
        }
    }

    function openPreview(overlay, trigger, keptCount, addedCount, removedCount, sample, retiredCount, byType) {
        root.hostOverlay = overlay;
        root.triggerItem = trigger;
        root.kept = keptCount;
        root.added = addedCount;
        root.removed = removedCount;
        root.removedSample = sample ? sample : [];
        root.reportsRetired = retiredCount;
        root.removedByType = byType ? byType : [];
        pairsFlickable.contentY = 0;
        root.resolvePopupGeometry();
        root.open();
    }

    onOpened: root.resolvePopupGeometry()

    Connections {
        target: root.hostOverlay
        function onWidthChanged() {
            if (root.opened)
                root.resolvePopupGeometry();
        }
        function onHeightChanged() {
            if (root.opened)
                root.resolvePopupGeometry();
        }
    }

    // Closing the host window answers "Cancelar" so pending files are forgotten.
    Connections {
        target: root.parent ? root.parent.Window.window : null
        function onVisibleChanged() {
            if (root.opened)
                root.reject();
        }
    }

    background: Rectangle {
        color: Theme.panelRaised
        border.color: Theme.border
        border.width: Theme.borderWidth
        radius: Theme.radius
    }

    contentItem: ColumnLayout {
        id: contentColumn
        spacing: Theme.cardGap

        onImplicitHeightChanged: {
            if (root.opened)
                root.resolvePopupGeometry();
        }

        Label {
            objectName: "replaceDerivationsTitle"
            Layout.fillWidth: true
            text: "Substituir relações?"
            textFormat: Text.PlainText
            color: Theme.text
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeLabel
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingSm

            SettingsLabel {
                objectName: "replaceDerivationsRemovedLine"
                Layout.fillWidth: true
                text: "Saem " + root.formatPtBrInt(root.removed)
                textFormat: Text.PlainText
            }
            SettingsLabel {
                objectName: "replaceDerivationsAddedLine"
                Layout.fillWidth: true
                text: "Entram " + root.formatPtBrInt(root.added)
                textFormat: Text.PlainText
            }
            SettingsLabel {
                objectName: "replaceDerivationsKeptLine"
                Layout.fillWidth: true
                text: "Ficam " + root.formatPtBrInt(root.kept)
                textFormat: Text.PlainText
            }
        }

        ColumnLayout {
            objectName: "replaceDerivationsByTypeSection"
            Layout.fillWidth: true
            visible: root.removed > 0 && root.removedByType && root.removedByType.length > 0
            spacing: Theme.spacingSm

            SettingsLabel {
                objectName: "replaceDerivationsByTypeHeading"
                Layout.fillWidth: true
                text: "Saem por tipo"
                textFormat: Text.PlainText
                color: Theme.mutedText
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: byTypeColumn.implicitHeight + 2 * Theme.gap
                color: Theme.surface
                border.color: Theme.borderSoft
                border.width: Theme.borderWidth
                radius: Theme.radius

                ColumnLayout {
                    id: byTypeColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: Theme.gap
                    spacing: Theme.spacingSm

                    Repeater {
                        id: byTypeRepeater
                        objectName: "replaceDerivationsByTypeRepeater"
                        model: root.removedByType

                        RowLayout {
                            id: typeRow
                            required property var modelData
                            required property int index
                            objectName: "replaceDerivationsTypeRow"
                            Layout.fillWidth: true
                            spacing: Theme.gap

                            SettingsLabel {
                                objectName: "replaceDerivationsTypeName"
                                Layout.fillWidth: true
                                text: String(typeRow.modelData.type ?? "")
                                textFormat: Text.PlainText
                                elide: Text.ElideRight
                            }
                            SettingsLabel {
                                objectName: "replaceDerivationsTypeCount"
                                horizontalAlignment: Text.AlignRight
                                text: root.formatPtBrInt(typeRow.modelData.count ?? 0)
                                textFormat: Text.PlainText
                            }
                        }
                    }
                }
            }
        }

        ColumnLayout {
            objectName: "replaceDerivationsPairsSection"
            Layout.fillWidth: true
            visible: root.removed > 0
            spacing: Theme.spacingSm

            Rectangle {
                objectName: "replaceDerivationsPairsFrame"
                Layout.fillWidth: true
                Layout.preferredHeight: pairsHeader.headerHeight + root.separatorThickness + root.pairListHeight + 2 * Theme.listFrameInset
                visible: root.removedSample && root.removedSample.length > 0
                color: Theme.surface
                border.color: Theme.border
                border.width: Theme.borderWidth
                radius: Theme.radius

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: Theme.listFrameInset
                    spacing: 0

                    Rectangle {
                        id: pairsHeader
                        readonly property int headerHeight: pairsHeaderRow.implicitHeight + 2 * Theme.spacingSm

                        Layout.fillWidth: true
                        Layout.preferredHeight: pairsHeader.headerHeight
                        color: Theme.tableHeader

                        RowLayout {
                            id: pairsHeaderRow
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.leftMargin: Theme.gap
                            anchors.rightMargin: Theme.gap + pairsScrollBar.width
                            spacing: Theme.gap

                            SettingsLabel {
                                objectName: "replaceDerivationsParentHeader"
                                Layout.fillWidth: true
                                Layout.preferredWidth: root.equalColumnWeight
                                text: "SSA mãe"
                                textFormat: Text.PlainText
                                color: Theme.mutedText
                            }
                            SettingsLabel {
                                objectName: "replaceDerivationsChildHeader"
                                Layout.fillWidth: true
                                Layout.preferredWidth: root.equalColumnWeight
                                text: "SSA filha"
                                textFormat: Text.PlainText
                                color: Theme.mutedText
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: root.separatorThickness
                        color: Theme.borderSoft
                    }

                    Flickable {
                        id: pairsFlickable
                        objectName: "replaceDerivationsPairsFlickable"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredHeight: root.pairListHeight
                        Layout.minimumHeight: root.pairRowHeight
                        clip: true
                        contentWidth: width
                        contentHeight: pairsColumn.implicitHeight
                        boundsBehavior: Flickable.StopAtBounds

                        ScrollBar.vertical: AppScrollBar {
                            id: pairsScrollBar
                            policy: pairsFlickable.contentHeight > pairsFlickable.height ? ScrollBar.AlwaysOn : ScrollBar.AsNeeded
                            visible: policy === ScrollBar.AlwaysOn
                        }

                        Column {
                            id: pairsColumn
                            width: pairsFlickable.width

                            Repeater {
                                id: pairsRepeater
                                objectName: "replaceDerivationsPairsRepeater"
                                model: root.removedSample

                                Rectangle {
                                    id: pairRow
                                    required property var modelData
                                    required property int index
                                    objectName: "replaceDerivationsPairRow"
                                    width: pairsColumn.width
                                    height: root.pairRowHeight
                                    color: pairRow.index % 2 === 1 ? Theme.rowAlt : "transparent"

                                    RowLayout {
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.verticalCenter: parent.verticalCenter
                                        anchors.leftMargin: Theme.gap
                                        anchors.rightMargin: Theme.gap + pairsScrollBar.width
                                        spacing: Theme.gap

                                        SettingsLabel {
                                            objectName: "replaceDerivationsPairParent"
                                            Layout.fillWidth: true
                                            Layout.preferredWidth: root.equalColumnWeight
                                            text: String(pairRow.modelData.parent ?? "")
                                            textFormat: Text.PlainText
                                            elide: Text.ElideRight
                                        }
                                        SettingsLabel {
                                            objectName: "replaceDerivationsPairChild"
                                            Layout.fillWidth: true
                                            Layout.preferredWidth: root.equalColumnWeight
                                            text: String(pairRow.modelData.child ?? "")
                                            textFormat: Text.PlainText
                                            elide: Text.ElideRight
                                        }
                                    }

                                    Rectangle {
                                        visible: pairRow.index < pairsRepeater.count - 1
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.bottom: parent.bottom
                                        height: root.separatorThickness
                                        color: Theme.borderSoft
                                    }
                                }
                            }
                        }
                    }
                }
            }

            SettingsLabel {
                objectName: "replaceDerivationsMorePairs"
                Layout.fillWidth: true
                visible: root.extraRemovedCount > 0
                text: "e mais " + root.formatPtBrInt(root.extraRemovedCount)
                textFormat: Text.PlainText
                color: Theme.mutedText
            }
        }

        SettingsLabel {
            objectName: "replaceDerivationsReportsRetired"
            Layout.fillWidth: true
            visible: root.reportsRetired > 0
            text: root.reportsRetired === 1 ? "1 relatório antigo vai para docs_entrada\\derivadas\\substituidos" : root.formatPtBrInt(root.reportsRetired) + " relatórios antigos vão para docs_entrada\\derivadas\\substituidos"
            textFormat: Text.PlainText
            wrapMode: Text.WordWrap
            color: Theme.mutedText
        }

        RowLayout {
            id: confirmButtons
            readonly property int buttonWidth: Math.ceil(Math.max(cancelButton.implicitWidth, acceptButton.implicitWidth))

            Layout.alignment: Qt.AlignRight
            spacing: Theme.gap

            ActionButton {
                id: cancelButton
                objectName: "preferencesReplaceDerivationsCancel"
                Layout.preferredWidth: confirmButtons.buttonWidth
                Layout.minimumWidth: confirmButtons.buttonWidth
                text: "Cancelar"
                secondary: true
                onClicked: root.reject()
            }

            ActionButton {
                id: acceptButton
                objectName: "preferencesReplaceDerivationsAccept"
                Layout.preferredWidth: confirmButtons.buttonWidth
                Layout.minimumWidth: confirmButtons.buttonWidth
                text: "Substituir"
                danger: true
                onClicked: root.accept()
            }
        }
    }
}
