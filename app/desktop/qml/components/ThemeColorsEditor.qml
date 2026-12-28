// The list of themes beside the colors of the theme on screen. Shared by the theme window and
// the Aparencia tab of Preferencias; a pick only reports the theme, the caller applies it.
// Owner 2026-12-09: each color shows its hex in a box beside it (a new one is typed there), the
// hex on hover, and copies it on a right click. A hex typed is a draft until the buttons at the
// top of the colors box: "Testar" puts the drafts on the whole screen, "Desfazer" drops them and
// "Salvar" keeps them as a theme of the user under the name beside it (a theme of the program is
// never overwritten). The caller drops a test when its window closes (dropDraft).
// Owner 2026-12-20 (P157 (9)): a theme of the user on screen is renamed to the name beside the
// buttons ("Renomear") or deleted after a question ("Apagar"); the screen then shows the new name,
// or the theme the deleted one was made from.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SsaConsultaRapida

RowLayout {
    id: root
    // The theme the list marks.
    required property string selectedTheme
    // MainViewModel: ui.saveUserTheme and copyTextToClipboard.
    required property var viewModel
    // Owner 2026-12-07 (questionnaire 4): Preferencias picks the theme in its "Tema" box only.
    property bool listVisible: true
    // Colors typed and not saved, "#rrggbb" by palette key.
    property var draftColors: ({})
    readonly property bool hasDraft: Object.keys(draftColors).length > 0
    readonly property bool testing: Object.keys(Theme.testColors).length > 0
    readonly property bool userThemeShown: Theme.userTheme(root.selectedTheme) !== null
    readonly property string typedName: nameField.text.trim()
    // What the last action reports: a refused save, a saved theme, a copied hex.
    property string message: ""
    // Width of the widest color name, for one column of names. A binding follows properties, not
    // advanceWidth(): until the metrics have the letter of the names the measure is of another
    // letter (80 px for 106 measured on 2026-12-09), and reading the font here measures again then.
    readonly property real colorLabelWidth: {
        if (labelMetrics.font.family !== Theme.fontFamily || labelMetrics.font.pixelSize !== Theme.fontSizeBody)
            return 0;
        let widest = 0;
        for (let index = 0; index < swatchModel.count; ++index)
            widest = Math.max(widest, labelMetrics.advanceWidth(swatchModel.get(index).label));
        return Math.ceil(widest) + 2;
    }
    readonly property real hexFieldWidth: Math.ceil(hexProbe.contentWidth) + hexProbe.leftPadding + hexProbe.rightPadding + 2
    // Owner 2026-12-09: the action buttons of the colors bar share one width, the widest
    // implicitWidth of the group.
    readonly property int actionButtonWidth: Math.ceil(Math.max(testButton.implicitWidth, undoButton.implicitWidth, saveButton.implicitWidth, renameButton.implicitWidth, deleteButton.implicitWidth))
    readonly property int themeListMargin: 6
    readonly property int themeListWidth: 180
    readonly property int themeNameMaxLength: 40 // matches ports::kMaxUserThemeNameLength
    readonly property int hexMaxLength: 7
    signal themePicked(string theme)

    // The size that shows the list and every color whole; the theme window opens at it (owner
    // 2026-12-10). Not the implicit size, which stays 0: Preferencias lays the editor out in the
    // room left in its tab, and a taller implicit size would squeeze the boxes above it. A hidden
    // window does not lay out, so the column measures itself first; else a message shown before
    // the window closed still counted (955 px for 810 on 2026-12-10).
    function neededSize() {
        colorsColumn.ensurePolished();
        const margins = 2 * colorsColumn.anchors.margins;
        return Qt.size((root.listVisible ? themeListBox.Layout.preferredWidth + root.spacing : 0) + colorsColumn.implicitWidth + margins, colorsColumn.implicitHeight + margins);
    }

    // The hex shown for a color: the draft, else the color on screen.
    function hexOf(key) {
        return root.draftColors[key] !== undefined ? root.draftColors[key] : String(Theme[key]);
    }

    // A typed hex, "#rrggbb" or "rrggbb"; anything else puts the color back in its box.
    function typeHex(key, typed) {
        const hex = (typed.startsWith("#") ? typed : "#" + typed).toLowerCase();
        if (!/^#[0-9a-f]{6}$/.test(hex) || hex === root.hexOf(key))
            return false;
        const next = Object.assign({}, root.draftColors);
        next[key] = hex;
        root.draftColors = next;
        root.message = "";
        return true;
    }

    function testDraft() {
        Theme.testColors = Object.assign({}, root.draftColors);
        root.message = "";
    }

    function dropDraft() {
        root.draftColors = {};
        Theme.testColors = {};
        root.message = "";
    }

    function saveDraft() {
        const name = nameField.text.trim();
        // The colors on screen are the base: a theme of the user keeps its own colors under the
        // drafts.
        const reason = root.viewModel.ui.saveUserTheme(name, Theme.themeName, root.draftColors);
        if (reason.length > 0) {
            root.message = reason;
            return;
        }
        // The saved theme is on screen; the theme window keeps it with OK. The report last: a new
        // theme on screen clears the message.
        root.themePicked(name);
        root.dropDraft();
        root.message = "Tema salvo: " + name;
    }

    // The report goes last, as in saveDraft: another theme on screen clears the message.
    function renameShown() {
        const name = root.typedName;
        const reason = root.viewModel.ui.renameUserTheme(root.selectedTheme, name);
        if (reason.length > 0) {
            root.message = reason;
            return;
        }
        root.themePicked(name);
        root.message = "Tema renomeado: " + name;
    }

    function deleteShown() {
        const name = root.selectedTheme;
        const base = Theme.userTheme(name).base;
        const reason = root.viewModel.ui.deleteUserTheme(name);
        if (reason.length > 0) {
            root.message = reason;
            return;
        }
        root.themePicked(base);
        root.message = "Tema apagado: " + name;
    }

    function copyHex(hex) {
        root.viewModel.copyTextToClipboard(hex);
        root.message = "Copiado: " + hex;
    }

    // Another theme on screen: the drafts were over the old one.
    onSelectedThemeChanged: {
        root.dropDraft();
        nameField.text = Theme.userTheme(root.selectedTheme) ? root.selectedTheme : "";
    }

    spacing: Theme.cardGap

    // Deleting asks first (UI rule 50: a list's "Restaurar padrao" asks first too).
    RestoreListConfirm {
        id: deleteConfirm
        objectName: "themeColorsDeleteConfirm"
        question: "Apagar o tema " + root.selectedTheme + "?"
        acceptText: "Apagar"
        onAccepted: root.deleteShown()
    }

    FontMetrics {
        id: labelMetrics
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeBody
    }

    Rectangle {
        id: themeListBox
        visible: root.listVisible
        Layout.preferredWidth: root.themeListWidth
        Layout.fillHeight: true
        color: Theme.surface
        border.color: Theme.border
        radius: Theme.radius

        ListView {
            id: themeList
            anchors.fill: parent
            anchors.margins: root.themeListMargin
            clip: true
            model: Theme.allThemeOptions
            currentIndex: Theme.allThemeOptions.indexOf(root.selectedTheme)
            delegate: ItemDelegate {
                id: themeDelegate
                required property string modelData
                required property int index
                width: themeList.width
                text: themeDelegate.modelData
                highlighted: ListView.isCurrentItem
                onClicked: root.themePicked(themeDelegate.modelData)
                contentItem: Label {
                    text: themeDelegate.text
                    color: themeDelegate.highlighted ? Theme.readableText(Theme.accentSoft, Theme.accentText) : Theme.readableText(Theme.surface, Theme.text)
                    font.bold: themeDelegate.highlighted
                    font.pixelSize: Theme.fontSizeBody
                }
                background: Rectangle {
                    color: themeDelegate.highlighted ? Theme.accentSoft : "transparent"
                    radius: Theme.radiusSoft
                }
            }
        }
    }

    Rectangle {
        objectName: "themeColorsBox"
        Layout.fillWidth: true
        Layout.fillHeight: true
        color: Theme.surface
        border.color: Theme.border
        radius: Theme.radius

        // Measures the hex box: the text of a color in its letter (never shown).
        AppTextField {
            id: hexProbe
            visible: false
            text: "#dddddd"
            font.family: Theme.fontFamilyMonospace
        }

        ColumnLayout {
            id: colorsColumn
            anchors.fill: parent
            anchors.margins: Theme.cardPadding
            spacing: Theme.gap

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.gap

                SettingsPartTitle {
                    objectName: "themeColorsTitle"
                    text: "Cores do tema"
                    lineGap: 0
                }
                SettingsLabel {
                    objectName: "themeColorsMessage"
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    elide: Text.ElideRight
                    color: Theme.mutedText
                    text: root.message.length > 0 ? root.message : root.hasDraft ? "Cores alteradas e não salvas" : ""
                }
            }

            // The name and the buttons in a row of their own, still at the right of the top of the
            // box: with "Renomear" and "Apagar" (2026-12-20) one row passed the box by 44 px at the
            // normal letter (measured by test_font_size_offers_one_step_above_larger). Design
            // choice, not asked to the owner.
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.gap

                Item {
                    Layout.fillWidth: true
                }
                TextMetrics {
                    id: nameMetrics
                    font: nameField.font
                    text: nameField.placeholderText
                }
                AppTextField {
                    id: nameField
                    objectName: "themeColorsName"
                    placeholderText: "Nome do novo tema"
                    Layout.preferredWidth: Math.ceil(nameMetrics.advanceWidth) + leftPadding + rightPadding + 2
                    maximumLength: root.themeNameMaxLength
                    text: Theme.userTheme(root.selectedTheme) ? root.selectedTheme : ""
                    onAccepted: if (saveButton.enabled)
                        root.saveDraft()
                }
                ActionButton {
                    id: testButton
                    objectName: "themeColorsTest"
                    Layout.preferredWidth: root.actionButtonWidth
                    Layout.minimumWidth: root.actionButtonWidth
                    text: "Testar"
                    secondary: true
                    enabled: root.hasDraft
                    onClicked: root.testDraft()
                }
                ActionButton {
                    id: undoButton
                    objectName: "themeColorsUndo"
                    Layout.preferredWidth: root.actionButtonWidth
                    Layout.minimumWidth: root.actionButtonWidth
                    text: "Desfazer"
                    secondary: true
                    enabled: root.hasDraft || root.testing
                    onClicked: root.dropDraft()
                }
                ActionButton {
                    id: saveButton
                    objectName: "themeColorsSave"
                    Layout.preferredWidth: root.actionButtonWidth
                    Layout.minimumWidth: root.actionButtonWidth
                    text: "Salvar"
                    enabled: root.hasDraft && nameField.text.trim().length > 0
                    onClicked: root.saveDraft()
                }
                // Colors typed and not saved go with "Salvar" first: a rename keeps the theme as
                // it was saved.
                ActionButton {
                    id: renameButton
                    objectName: "themeColorsRename"
                    Layout.preferredWidth: root.actionButtonWidth
                    Layout.minimumWidth: root.actionButtonWidth
                    text: "Renomear"
                    secondary: true
                    enabled: root.userThemeShown && !root.hasDraft && root.typedName.length > 0 && root.typedName !== root.selectedTheme
                    onClicked: root.renameShown()
                }
                ActionButton {
                    id: deleteButton
                    objectName: "themeColorsDelete"
                    Layout.preferredWidth: root.actionButtonWidth
                    Layout.minimumWidth: root.actionButtonWidth
                    text: "Apagar"
                    secondary: true
                    enabled: root.userThemeShown
                    onClicked: deleteConfirm.open()
                }
            }

            GridLayout {
                id: colorGrid
                objectName: "themeColorsGrid"
                // Owner 2026-12-09: always two columns of theme colors, never three; spacing from Theme tokens.
                columns: 2
                columnSpacing: 2 * Theme.cardPadding
                rowSpacing: Theme.spacingSm

                ListModel {
                    id: swatchModel
                    ListElement {
                        label: "Janela"
                        colorKey: "window"
                    }
                    ListElement {
                        label: "Superfície"
                        colorKey: "surface"
                    }
                    ListElement {
                        label: "Painel"
                        colorKey: "panel"
                    }
                    ListElement {
                        label: "Painel elevado"
                        colorKey: "panelRaised"
                    }
                    ListElement {
                        label: "Cabeçalho"
                        colorKey: "header"
                    }
                    ListElement {
                        label: "Cabeçalho da tabela"
                        colorKey: "tableHeader"
                    }
                    ListElement {
                        label: "Borda"
                        colorKey: "border"
                    }
                    ListElement {
                        label: "Borda suave"
                        colorKey: "borderSoft"
                    }
                    ListElement {
                        label: "Texto"
                        colorKey: "text"
                    }
                    ListElement {
                        label: "Texto apagado"
                        colorKey: "mutedText"
                    }
                    ListElement {
                        label: "Destaque"
                        colorKey: "accent"
                    }
                    ListElement {
                        label: "Texto do destaque"
                        colorKey: "accentText"
                    }
                    ListElement {
                        label: "Destaque suave"
                        colorKey: "accentSoft"
                    }
                    ListElement {
                        label: "Destaque forte"
                        colorKey: "accentStrong"
                    }
                    ListElement {
                        label: "Link"
                        colorKey: "link"
                    }
                    ListElement {
                        label: "Perigo"
                        colorKey: "danger"
                    }
                    ListElement {
                        label: "Perigo suave"
                        colorKey: "dangerSoft"
                    }
                    ListElement {
                        label: "Perigo forte"
                        colorKey: "dangerStrong"
                    }
                    ListElement {
                        label: "Linha alternada"
                        colorKey: "rowAlt"
                    }
                    ListElement {
                        label: "Linha selecionada"
                        colorKey: "rowSelected"
                    }
                }

                Repeater {
                    model: swatchModel

                    delegate: RowLayout {
                        id: cell
                        required property string label
                        required property string colorKey
                        readonly property string hex: root.hexOf(colorKey)
                        objectName: "themeColor_" + colorKey
                        spacing: Theme.gap
                        // The box keeps what is typed until the color changes.
                        onHexChanged: hexField.text = cell.hex

                        Rectangle {
                            objectName: "themeColorSwatch_" + cell.colorKey
                            Layout.preferredWidth: hexField.implicitHeight
                            Layout.preferredHeight: hexField.implicitHeight
                            radius: Theme.radius
                            color: cell.hex
                            border.color: Theme.border
                            border.width: 1
                            ToolTip.visible: swatchHover.hovered
                            ToolTip.text: cell.hex
                            ToolTip.delay: Theme.toolTipDelayMs

                            HoverHandler {
                                id: swatchHover
                            }
                            TapHandler {
                                acceptedButtons: Qt.RightButton
                                onTapped: root.copyHex(cell.hex)
                            }
                        }
                        AppTextField {
                            id: hexField
                            objectName: "themeColorHex_" + cell.colorKey
                            Layout.preferredWidth: root.hexFieldWidth
                            font.family: Theme.fontFamilyMonospace
                            text: cell.hex
                            maximumLength: root.hexMaxLength
                            validator: RegularExpressionValidator {
                                regularExpression: /#?[0-9a-fA-F]{0,6}/
                            }
                            onEditingFinished: {
                                if (!root.typeHex(cell.colorKey, text))
                                    text = cell.hex;
                            }
                        }
                        SettingsLabel {
                            Layout.preferredWidth: root.colorLabelWidth
                            text: cell.label
                            elide: Text.ElideRight
                        }
                    }
                }
            }

            Item {
                Layout.fillHeight: true
            }
        }
    }
}
