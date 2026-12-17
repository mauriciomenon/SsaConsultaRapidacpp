import QtQuick
import QtQuick.Controls
import SsaConsultaRapida

// Right-click menu of an SSA details field (panel and details window): one instance per list,
// pointed at the clicked row when it opens. Every copy goes through copyTextRequested, so the
// user gets the same feedback as the table copy, plus a "Copiado" tip on the field.
AppMenu {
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
    // Owner 2026-12-09 ("o botao direito ... em cima do numero da ssa ou outros locais em detalhes
    // da ssa"): open the SSA of these details in the SAM, as the table menu does.
    property string ssaNumber: ""
    property bool internalBrowserAvailable: false
    signal openSsaRequested(string ssaNumber)
    signal openSsaExternalRequested(string ssaNumber)

    // Without the SAM tabs the first item already goes to the browser: no second item.
    Component.onCompleted: {
        if (!root.internalBrowserAvailable)
            root.removeItem(openSsaExternalItem);
    }

    MenuItem {
        objectName: "detailsOpenSsaAction"
        text: root.internalBrowserAvailable ? "Abrir SSA no programa" : "Abrir SSA no SAM"
        enabled: root.ssaNumber.length > 0
        onTriggered: root.internalBrowserAvailable ? root.openSsaRequested(root.ssaNumber) : root.openSsaExternalRequested(root.ssaNumber)
    }
    MenuItem {
        id: openSsaExternalItem
        objectName: "detailsOpenSsaExternalAction"
        text: "Abrir SSA no navegador externo"
        enabled: root.ssaNumber.length > 0
        onTriggered: root.openSsaExternalRequested(root.ssaNumber)
    }
    MenuSeparator {}

    function openFor(item, x, y, valueText, label, value) {
        root.valueText = valueText;
        root.fieldLabel = label;
        root.fieldValue = value;
        Theme.openPopupAt(root, Overlay.overlay, item, x, y);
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
        text: "Copiar seleção"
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
