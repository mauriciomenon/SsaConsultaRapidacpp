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

    // One node in the middle of a graph smaller than the pane.
    QtObject {
        id: oneNode
        property int nodeCount: 1
        property real graphWidth: 200
        property real graphHeight: 100
        property real nodeWidth: 118
        property real nodeHeight: 48
        property string orientation: "horizontal"
        signal graphChanged
        function setViewportSize(width, height) {
        }
        function rowCount() {
            return 1;
        }
        function edges() {
            return [];
        }
        function junctions() {
            return [];
        }
        function nodeCenter(index) {
            return Qt.point(100, 50);
        }
        function nodeSsa(index) {
            return "202600001";
        }
        function nodeStatus(index) {
            return "ADM";
        }
        function nodeRole(index) {
            return "current";
        }
        function nodeIsTarget(index) {
            return true;
        }
    }

    SignalSpy {
        id: contextSpy
        target: graph
        signalName: "nodeContextRequested"
    }

    TestCase {
        name: "DerivadasGraph"
        when: windowShown

        // External review 2026-12-28: the menu of a node opened away from the click, by the room
        // around a small graph.
        function test_node_menu_is_asked_at_the_point_of_the_click() {
            graph.graphModel = oneNode;
            contextSpy.clear();
            try {
                mouseClick(graph, 300, 150, Qt.RightButton);
                compare(contextSpy.count, 1);
                compare(contextSpy.signalArguments[0][0], "202600001");
                compare(contextSpy.signalArguments[0][1], 300);
                compare(contextSpy.signalArguments[0][2], 150);
            } finally {
                graph.graphModel = null;
            }
        }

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
