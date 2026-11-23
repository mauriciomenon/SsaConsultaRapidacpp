import QtQuick
import QtQuick.Controls
import SsaConsultaRapida

// Right-click menu of an SSA details field (panel and details window): one instance per list,
// pointed at the clicked row when it opens. Every copy goes through copyTextRequested, so the
// user gets the same feedback as the table copy, plus a "Copiado" tip on the field.
Menu {
    id: root
    objectName: "detailsFieldMenu"
    // Text of all the fields as "Label: value" lines.
    property var fieldsModel: null
    property TextEdit valueText: null
    property string fieldLabel: ""
    property string fieldValue: ""
    property ToolTip copiedTip: ToolTip {
        objectName: "detailsCopiedTip"
        text: "Copiado"
        timeout: 1200
    }
    signal copyTextRequested(string text)

    function openFor(item, x, y, valueText, label, value) {
        root.valueText = valueText;
        root.fieldLabel = label;
        root.fieldValue = value;
        const menuParent = Overlay.overlay !== null ? Overlay.overlay : item;
        if (root.parent !== menuParent)
            root.parent = menuParent;
        const position = item.mapToItem(menuParent, x, y);
        root.x = Theme.clampedPopupX(menuParent.width, position.x + root.width, root.width);
        root.y = Theme.clampedPopupY(menuParent.height, position.y, 0, root.height);
        root.open();
    }

    function copy(text, item) {
        if (text.length === 0)
            return;
        root.copyTextRequested(text);
        root.copiedTip.parent = item;
        root.copiedTip.open();
    }

    MenuItem {
        objectName: "detailsCopySelectionAction"
        text: "Copiar selecao"
        enabled: root.valueText !== null && root.valueText.selectedText.length > 0
        onTriggered: root.copy(root.valueText.selectedText, root.valueText)
    }
    MenuItem {
        objectName: "detailsCopyValueAction"
        text: "Copiar valor"
        enabled: root.fieldValue.length > 0
        onTriggered: root.copy(root.fieldValue, root.valueText)
    }
    MenuItem {
        objectName: "detailsCopyFieldAction"
        text: "Copiar campo e valor"
        enabled: root.fieldValue.length > 0
        onTriggered: root.copy(root.fieldLabel + ": " + root.fieldValue, root.valueText)
    }
    MenuItem {
        objectName: "detailsCopyAllAction"
        text: "Copiar todos os campos"
        enabled: root.fieldsModel !== null
        onTriggered: root.copy(root.fieldsModel.allText(), root.valueText)
    }
    MenuSeparator {}
    MenuItem {
        objectName: "detailsSelectAllAction"
        text: "Selecionar tudo"
        enabled: root.valueText !== null
        onTriggered: root.valueText.selectAll()
    }
}
