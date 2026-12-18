// Qt Quick Test of ToolTipWidthPolicy (owner 2026-12-18, P192): short attached tooltips keep
// their text width, while long attached tooltips cap at Theme.toolTipMaxWidth and wrap between
// words.
import QtQuick
import QtQuick.Controls
import QtTest
import SsaConsultaRapida

Item {
    id: scene
    width: 800
    height: 300

    ToolTipWidthPolicy {
        id: policy
    }

    Item {
        id: anchorItem
        x: 40
        y: 120
        width: 120
        height: 30
        ToolTip.delay: 0
        ToolTip.text: ""
        ToolTip.visible: false
    }

    TestCase {
        name: "ToolTipWidth"
        when: windowShown

        function cleanup() {
            anchorItem.ToolTip.visible = false;
            anchorItem.ToolTip.text = "";
            tryCompare(anchorItem.ToolTip.toolTip, "visible", false);
        }

        function test_short_tooltip_keeps_its_text_width() {
            anchorItem.ToolTip.text = "Abrir SSA";
            anchorItem.ToolTip.visible = true;
            const tip = anchorItem.ToolTip.toolTip;
            tryCompare(tip, "visible", true);
            verify(tip.implicitWidth > 0 && tip.implicitWidth < Theme.toolTipMaxWidth);
            tryCompare(tip, "width", tip.implicitWidth);
            compare(tip.contentItem.lineCount, 1);
        }

        function test_long_tooltip_caps_at_max_width_and_wraps_between_words() {
            const longText = "Esta dica descreve um campo longo da SSA com varias palavras separadas por espacos para conferir que o balao respeita a largura maxima unica do tema e quebra o texto em multiplas linhas entre palavras em vez de atravessar toda a largura da janela principal do aplicativo quando o ponteiro do mouse para sobre o controle na tela de consulta.";
            verify(longText.length >= 300);
            anchorItem.ToolTip.text = longText;
            anchorItem.ToolTip.visible = true;
            const tip = anchorItem.ToolTip.toolTip;
            tryCompare(tip, "visible", true);
            verify(tip.implicitWidth > Theme.toolTipMaxWidth);
            tryVerify(() => tip.width > 0 && tip.width <= Theme.toolTipMaxWidth);
            compare(tip.width, Theme.toolTipMaxWidth);
            tryVerify(() => tip.contentItem.lineCount > 1);
        }
    }
}
