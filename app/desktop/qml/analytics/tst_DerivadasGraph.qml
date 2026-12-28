// Qt Quick Test of the text of a node of the derivadas graph: whatever the lines it has (role, SSA
// number, status), they sit in the middle of the node and none touches its border. Seen in the real
// window 2026-12-28: "Origem" without a status sat on the top border.
import QtQuick
import QtTest
import SsaConsultaRapida
import "../components" as Components

Item {
    id: scene
    width: 600
    height: 300

    Components.DerivadasGraph {
        id: graph
        width: 600
        height: 300
        graphModel: null
    }

    TestCase {
        name: "DerivadasGraph"
        when: windowShown

        // Height of a node (kNodeHeight of DerivadasGraphModel.cpp).
        readonly property int nodeHeight: 48
        // Air between the letters and the border of the node.
        readonly property int minimumAir: 4

        function capitalHeight(pixelSize) {
            metrics.font.pixelSize = pixelSize;
            return metrics.capitalHeight;
        }

        FontMetrics {
            id: metrics
            readonly property real capitalHeight: tightBoundingRect("O").height
            font.family: Theme.fontFamily
            font.weight: Font.DemiBold
        }

        function test_node_lines_are_centered_and_clear_of_the_border_data() {
            return [
                {
                    tag: "role, number and status",
                    role: true,
                    status: true
                },
                {
                    tag: "role and number",
                    role: true,
                    status: false
                },
                {
                    tag: "number and status",
                    role: false,
                    status: true
                },
                {
                    tag: "number",
                    role: false,
                    status: false
                }
            ];
        }

        function test_node_lines_are_centered_and_clear_of_the_border(data) {
            const centers = graph.nodeLineCenters(data.role, data.status);
            const first = data.role ? [centers.role, graph.roleFontSize] : [centers.ssa, graph.ssaFontSize];
            const last = data.status ? [centers.status, graph.statusFontSize] : [centers.ssa, graph.ssaFontSize];
            const airAbove = nodeHeight / 2 + first[0] - capitalHeight(first[1]) / 2;
            const airBelow = nodeHeight / 2 - last[0] - capitalHeight(last[1]) / 2;
            verify(airAbove >= minimumAir, "above " + airAbove);
            verify(airBelow >= minimumAir, "below " + airBelow);
            verify(Math.abs(airAbove - airBelow) <= 3, "above " + airAbove + ", below " + airBelow);
        }
    }
}
