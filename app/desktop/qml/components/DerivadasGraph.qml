pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import SsaConsultaRapida

// Renders the derivadas relation graph (nodes + directed edges) using a Canvas.
// Mirrors the Python details_graph_renderer SVG layout.
Flickable {
    id: root
    required property var graphModel
    property int currentNodeIndex: graphModel && graphModel.nodeCount > 0 ? 0 : -1
    readonly property int roleFontSize: 11
    readonly property int ssaFontSize: 16
    readonly property int statusFontSize: 13
    // From the center of a line of a node to the center of the next one.
    readonly property int roleLineStep: 14
    readonly property int statusLineStep: 15
    readonly property real edgeLineWidth: 1
    readonly property real nodeLineWidth: 1
    readonly property real targetNodeLineWidth: 2
    readonly property real focusLineWidth: 2
    // Palette of the next PNG export, chosen in the background menu.
    property var exportColors: Theme.palette
    // imageWriter(context, image, path, done): the app writes the PNG on a worker
    // (Theme.writeGrabbedImage).
    property var imageWriter: null
    // True while a PNG is being written: the trigger stays off so a second export cannot reuse
    // the loader and its file.
    readonly property bool exporting: exportLoader.active
    signal nodeClicked(string ssaNumber)
    // Owner 2026-12-09 ("o botao direito na exibicao da ssa grafo nao deixa abrir o navegador"):
    // a right click on a node asks for the open menu at that point.
    signal nodeContextRequested(string ssaNumber, real x, real y)
    signal exportFinished(bool succeeded)

    function updateGraphViewport() {
        if (root.graphModel)
            root.graphModel.setViewportSize(Math.max(0, root.width), Math.max(0, root.height));
    }

    activeFocusOnTab: true
    Accessible.role: Accessible.Pane
    Accessible.name: root.graphModel && root.currentNodeIndex >= 0 ? "Grafo de derivações, SSA " + root.graphModel.nodeSsa(root.currentNodeIndex) : "Grafo de derivações vazio"

    function ensureCurrentNodeVisible() {
        if (!root.graphModel || root.currentNodeIndex < 0)
            return;
        const center = root.graphModel.nodeCenter(root.currentNodeIndex);
        const maxX = Math.max(0, root.contentWidth - root.width);
        const maxY = Math.max(0, root.contentHeight - root.height);
        root.contentX = Math.max(0, Math.min(maxX, center.x - root.width / 2));
        root.contentY = Math.max(0, Math.min(maxY, center.y - root.height / 2));
    }

    function moveCurrentNode(offset) {
        if (!root.graphModel || root.graphModel.nodeCount === 0) {
            root.currentNodeIndex = -1;
            return;
        }
        root.currentNodeIndex = Math.max(0, Math.min(root.graphModel.nodeCount - 1, root.currentNodeIndex + offset));
        root.ensureCurrentNodeVisible();
    }

    function activateCurrentNode() {
        if (root.graphModel && root.currentNodeIndex >= 0)
            root.nodeClicked(root.graphModel.nodeSsa(root.currentNodeIndex));
    }

    Keys.onPressed: event => {
        if (event.key === Qt.Key_Left || event.key === Qt.Key_Up) {
            root.moveCurrentNode(-1);
            event.accepted = true;
        } else if (event.key === Qt.Key_Right || event.key === Qt.Key_Down) {
            root.moveCurrentNode(1);
            event.accepted = true;
        } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
            root.activateCurrentNode();
            event.accepted = true;
        }
    }

    onActiveFocusChanged: canvas.requestPaint()
    onCurrentNodeIndexChanged: canvas.requestPaint()
    onWidthChanged: root.updateGraphViewport()
    onHeightChanged: root.updateGraphViewport()
    onGraphModelChanged: root.updateGraphViewport()

    Component.onCompleted: root.updateGraphViewport()

    function savePng(fileUrl) {
        if (!graphModel || graphModel.nodeCount === 0) {
            root.exportFinished(false);
            return;
        }
        const localPath = graphModel.localFilePath(fileUrl);
        if (localPath.length === 0) {
            root.exportFinished(false);
            return;
        }
        // A second canvas at twice the size paints the same graph with the chosen palette, so
        // the image is sharp and the screen never changes colors.
        exportLoader.localPath = localPath;
        exportLoader.active = true;
    }

    function finishExport(succeeded) {
        exportLoader.active = false;
        root.exportFinished(succeeded);
    }

    function roleLabel(role) {
        if (role === "parent")
            return "Origem";
        if (role === "current")
            return "";
        if (role === "child")
            return "";
        if (role === "related")
            return "Relac.";
        return "SSA";
    }

    // Centers of the lines a node has, from the node center: whatever the lines (role, SSA, status),
    // the block sits in the middle and no line touches the border.
    function nodeLineCenters(hasRole, hasStatus) {
        const above = hasRole ? root.roleLineStep : 0;
        const below = hasStatus ? root.statusLineStep : 0;
        const ssa = Math.floor((above - below) / 2);
        return {
            "role": ssa - above,
            "ssa": ssa,
            "status": ssa + below
        };
    }

    function canvasFont(weight, pixelSize) {
        return weight + " " + pixelSize + "px \"" + Theme.fontFamily + "\"";
    }

    function nodeFillColor(colors, role, isTarget) {
        if (isTarget)
            return colors.accent;
        if (role === "parent")
            return colors.surface;
        if (role === "child")
            return colors.panelRaised;
        if (role === "related")
            return colors.window;
        return colors.surface;
    }

    // Also the stripe color: the stripe always matches the node border.
    function nodeStrokeColor(colors, role, isTarget) {
        if (isTarget)
            return colors.accentStrong;
        if (role === "parent")
            return colors.accentStrong;
        if (role === "child")
            return colors.accent;
        if (role === "related")
            return colors.mutedText;
        return colors.border;
    }

    // Edges, junctions and nodes in graph coordinates. focusIndex < 0 draws no focus ring.
    function paintGraph(ctx, colors, focusIndex) {
        const model = root.graphModel;
        if (!model)
            return;
        const nodeWidth = model.nodeWidth;
        const nodeHeight = model.nodeHeight;

        // Edges first (so nodes draw on top). One bend per edge.
        // Dashed = related, solid = derived.
        ctx.save();
        ctx.translate(0.5, 0.5);
        ctx.lineWidth = root.edgeLineWidth;
        ctx.strokeStyle = colors.border;
        const vertical = model.orientation === "vertical";
        for (const edge of model.edges()) {
            ctx.setLineDash(edge.dashed ? [7, 6] : []);
            ctx.beginPath();
            ctx.moveTo(edge.fromX, edge.fromY);
            if (vertical) {
                const routeY = edge.routeY !== undefined ? edge.routeY : (edge.fromY + edge.toY) / 2;
                ctx.lineTo(edge.fromX, routeY);
                ctx.lineTo(edge.toX, routeY);
                ctx.lineTo(edge.toX, edge.toY);
            } else {
                const routeX = edge.routeX !== undefined ? edge.routeX : (edge.fromX + edge.toX) / 2;
                ctx.lineTo(routeX, edge.fromY);
                ctx.lineTo(routeX, edge.toY);
                ctx.lineTo(edge.toX, edge.toY);
            }
            ctx.stroke();

            ctx.beginPath();
            ctx.moveTo(edge.toX, edge.toY);
            if (vertical) {
                const direction = edge.fromY <= edge.toY ? 1 : -1;
                ctx.lineTo(edge.toX - 4, edge.toY - direction * 5);
                ctx.moveTo(edge.toX, edge.toY);
                ctx.lineTo(edge.toX + 4, edge.toY - direction * 5);
            } else {
                const direction = edge.fromX <= edge.toX ? 1 : -1;
                ctx.lineTo(edge.toX - direction * 5, edge.toY - 4);
                ctx.moveTo(edge.toX, edge.toY);
                ctx.lineTo(edge.toX - direction * 5, edge.toY + 4);
            }
            ctx.stroke();
        }
        ctx.setLineDash([]);

        ctx.fillStyle = colors.border;
        for (const junction of model.junctions()) {
            ctx.beginPath();
            ctx.arc(junction.x, junction.y, 3, 0, Math.PI * 2);
            ctx.fill();
        }
        ctx.restore();

        // Nodes.
        const count = model.rowCount();
        for (let i = 0; i < count; ++i) {
            const center = model.nodeCenter(i);
            const ssa = model.nodeSsa(i);
            const status = model.nodeStatus(i);
            const role = model.nodeRole(i);
            const isTarget = model.nodeIsTarget(i);
            const cx = center.x;
            const cy = center.y;
            const x0 = cx - nodeWidth / 2;
            const y0 = cy - nodeHeight / 2;

            ctx.beginPath();
            ctx.roundedRect(x0, y0, nodeWidth, nodeHeight, 5, 5);
            ctx.fillStyle = root.nodeFillColor(colors, role, isTarget);
            ctx.fill();
            const nodeStrokeWidth = isTarget ? root.targetNodeLineWidth : root.nodeLineWidth;
            const nodeStrokeInset = nodeStrokeWidth / 2;
            ctx.beginPath();
            ctx.roundedRect(x0 + nodeStrokeInset, y0 + nodeStrokeInset, nodeWidth - nodeStrokeWidth, nodeHeight - nodeStrokeWidth, 5, 5);
            ctx.lineWidth = nodeStrokeWidth;
            ctx.strokeStyle = root.nodeStrokeColor(colors, role, isTarget);
            ctx.stroke();
            if (i === focusIndex) {
                const focusInset = root.focusLineWidth / 2;
                ctx.beginPath();
                ctx.roundedRect(x0 + focusInset, y0 + focusInset, nodeWidth - root.focusLineWidth, nodeHeight - root.focusLineWidth, 5, 5);
                ctx.lineWidth = root.focusLineWidth;
                ctx.strokeStyle = colors.accentStrong;
                ctx.stroke();
            }

            ctx.fillStyle = root.nodeStrokeColor(colors, role, isTarget);
            ctx.fillRect(x0 + 5, y0 + 7, 3, nodeHeight - 14);

            ctx.textAlign = "center";
            ctx.textBaseline = "middle";
            const visibleRole = root.roleLabel(role);
            const lines = root.nodeLineCenters(visibleRole.length > 0, status.length > 0);
            if (visibleRole.length > 0) {
                ctx.font = root.canvasFont(600, root.roleFontSize);
                ctx.fillStyle = isTarget ? colors.accentText : root.nodeStrokeColor(colors, role, false);
                ctx.fillText(visibleRole, cx, cy + lines.role);
            }
            ctx.font = root.canvasFont(600, root.ssaFontSize);
            ctx.fillStyle = isTarget ? colors.accentText : colors.text;
            ctx.fillText(ssa, cx, cy + lines.ssa);
            if (status.length > 0) {
                ctx.font = root.canvasFont(600, root.statusFontSize);
                ctx.fillText(status, cx + 1, cy + lines.status);
            }
        }
    }

    contentWidth: Math.max(width, graphModel ? graphModel.graphWidth : 0)
    contentHeight: Math.max(height, graphModel ? graphModel.graphHeight : 0)
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.horizontal: ScrollBar {
        policy: ScrollBar.AsNeeded
    }
    ScrollBar.vertical: ScrollBar {
        policy: ScrollBar.AsNeeded
    }

    Canvas {
        id: canvas
        objectName: "derivadasGraphCanvas"
        x: Math.max(0, (root.width - width) / 2)
        y: Math.max(0, (root.height - height) / 2)
        width: root.graphModel ? root.graphModel.graphWidth : 0
        height: root.graphModel ? root.graphModel.graphHeight : 0
        renderTarget: Canvas.Image

        readonly property real nodeWidth: root.graphModel ? root.graphModel.nodeWidth : 0
        readonly property real nodeHeight: root.graphModel ? root.graphModel.nodeHeight : 0

        function nodeAt(pointX, pointY) {
            const model = root.graphModel;
            if (!model) {
                return "";
            }
            const count = model.rowCount();
            for (let i = 0; i < count; ++i) {
                const center = model.nodeCenter(i);
                const left = center.x - canvas.nodeWidth / 2;
                const right = center.x + canvas.nodeWidth / 2;
                const top = center.y - canvas.nodeHeight / 2;
                const bottom = center.y + canvas.nodeHeight / 2;
                if (pointX >= left && pointX <= right && pointY >= top && pointY <= bottom) {
                    return model.nodeSsa(i);
                }
            }
            return "";
        }

        onPaint: {
            const ctx = getContext("2d");
            ctx.reset();
            root.paintGraph(ctx, Theme.palette, root.activeFocus ? root.currentNodeIndex : -1);
        }

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            onClicked: mouse => {
                root.forceActiveFocus();
                const ssaNumber = canvas.nodeAt(mouse.x, mouse.y);
                if (ssaNumber.length === 0)
                    return;
                if (mouse.button === Qt.RightButton) {
                    // The canvas is centered and scrolls: the point in this item, not in it.
                    const point = canvas.mapToItem(root, mouse.x, mouse.y);
                    root.nodeContextRequested(ssaNumber, point.x, point.y);
                } else {
                    root.nodeClicked(ssaNumber);
                }
            }
        }
    }

    Connections {
        target: root.graphModel
        function onGraphChanged() {
            root.updateGraphViewport();
            root.currentNodeIndex = root.graphModel.nodeCount > 0 ? Math.min(root.currentNodeIndex < 0 ? 0 : root.currentNodeIndex, root.graphModel.nodeCount - 1) : -1;
            canvas.requestPaint();
        }
    }

    Connections {
        target: Theme
        function onThemeNameChanged() {
            canvas.requestPaint();
        }
    }

    Loader {
        id: exportLoader
        property string localPath
        // Out of sight: a grab renders the item even where the window does not show it.
        x: Theme.offscreenExportX
        active: false
        sourceComponent: Canvas {
            id: exportCanvas
            objectName: "derivadasGraphExportCanvas"
            // One grab per export: a resize while the file is written paints again (owner
            // 2026-12-04, exception sweep side note).
            property bool grabStarted: false
            width: canvas.width * 2
            height: canvas.height * 2
            renderTarget: Canvas.Image
            onPaint: {
                const ctx = exportCanvas.getContext("2d");
                ctx.reset();
                ctx.fillStyle = root.exportColors.panel;
                ctx.fillRect(0, 0, exportCanvas.width, exportCanvas.height);
                ctx.scale(2, 2);
                root.paintGraph(ctx, root.exportColors, -1);
            }
            onPainted: {
                if (exportCanvas.grabStarted)
                    return;
                exportCanvas.grabStarted = true;
                const grabbed = exportCanvas.grabToImage(result => Theme.writeGrabbedImage(root.imageWriter, exportCanvas, result, exportLoader.localPath, ok => root.finishExport(ok)));
                if (!grabbed)
                    root.finishExport(false);
            }
        }
    }
}
