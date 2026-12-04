// Padroes globais tab of Preferencias (owner 2026-12-03, A33, A34): every option back to the
// default of the program after a confirmation, or the options read from a file. The view model
// copies the current file before it writes.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import SsaConsultaRapida

Rectangle {
    id: root
    required property var viewModel

    color: Theme.surface
    border.color: Theme.border
    radius: Theme.radius

    ColumnLayout {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: Theme.cardPadding
        spacing: Theme.cardGap

        Label {
            Layout.fillWidth: true
            text: "Restaurar tudo volta todas as opcoes ao padrao do programa. Antes, o arquivo atual e copiado. Filtros salvos e Atualizacao SAM nao mudam."
            color: Theme.readableText(Theme.surface, Theme.danger)
            font.pixelSize: Theme.fontSizeLabel
            wrapMode: Text.WordWrap
        }

        RowLayout {
            spacing: Theme.gap

            ActionButton {
                id: restoreEverythingButton
                objectName: "preferencesRestoreEverything"
                text: "Restaurar tudo..."
                danger: true
                onClicked: Theme.openPopupAt(restoreConfirm, Overlay.overlay, restoreEverythingButton, 0, restoreEverythingButton.height)
            }
            ActionButton {
                objectName: "preferencesImportFrom"
                text: "Recuperar de arquivo..."
                onClicked: importFromDialog.open()
            }
        }

        Label {
            Layout.fillWidth: true
            visible: text.length > 0
            text: root.viewModel.preferenceFlow.defaultsMessage
            color: Theme.mutedText
            font.pixelSize: Theme.fontSizeBody
            wrapMode: Text.WordWrap
        }
    }

    // Opens under "Restaurar tudo...", kept inside the window.
    Dialog {
        id: restoreConfirm
        objectName: "preferencesRestoreConfirm"
        modal: true
        padding: Theme.cardPadding

        background: Rectangle {
            color: Theme.panelRaised
            border.color: Theme.border
            radius: Theme.radius
        }

        contentItem: ColumnLayout {
            spacing: Theme.cardGap

            Label {
                text: "Restaurar tudo?"
                color: Theme.text
                font.pixelSize: Theme.fontSizeLabel
            }

            RowLayout {
                spacing: Theme.gap

                ActionButton {
                    objectName: "preferencesRestoreCancel"
                    text: "Cancelar"
                    onClicked: restoreConfirm.close()
                }
                ActionButton {
                    objectName: "preferencesRestoreAccept"
                    text: "Restaurar"
                    danger: true
                    onClicked: {
                        root.viewModel.preferenceFlow.restoreEverything();
                        restoreConfirm.close();
                    }
                }
            }
        }
    }

    FileDialog {
        id: importFromDialog
        objectName: "preferencesImportFromFileDialog"
        title: "Recuperar de arquivo"
        fileMode: FileDialog.OpenFile
        nameFilters: ["JSON (*.json)"]

        onAccepted: root.viewModel.preferenceFlow.importFrom(importFromDialog.selectedFile)
    }
}
