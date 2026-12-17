// DerivadasGraphModel: nodes, edges, layout and SVG text of the derivadas relation graph shown in
// the SSA details.
#pragma once

#include <QObject>
#include <QPointF>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVariantList>

#include <optional>
#include <unordered_map>
#include <vector>

namespace ssa::presentation {

    // Layout model for the derivadas relation graph. Nodes are SSAs, edges
    // connect parent->child, and the target SSA is highlighted. Positions are
    // deterministic and adapt to the available viewport.
    class DerivadasGraphModel final : public QObject {
        Q_OBJECT
        Q_PROPERTY(QString target READ target NOTIFY graphChanged)
        Q_PROPERTY(QString summary READ summary NOTIFY graphChanged)
        Q_PROPERTY(QString svg READ svg NOTIFY graphChanged)
        Q_PROPERTY(qreal graphWidth READ graphWidth NOTIFY graphChanged)
        Q_PROPERTY(qreal graphHeight READ graphHeight NOTIFY graphChanged)
        Q_PROPERTY(qreal nodeWidth READ nodeWidth CONSTANT)
        Q_PROPERTY(qreal nodeHeight READ nodeHeight CONSTANT)
        Q_PROPERTY(QString orientation READ orientation NOTIFY graphChanged)
        Q_PROPERTY(int nodeCount READ rowCount NOTIFY graphChanged)

      public:
        explicit DerivadasGraphModel(QObject* parent = nullptr);

        // Target stays fixed; edges are derived from the relation list passed in.
        void buildFromRelations(const QString& targetSsa, const QVariantList& relations);
        Q_INVOKABLE void setViewportSize(qreal width, qreal height);

        Q_INVOKABLE [[nodiscard]] int rowCount() const;

        [[nodiscard]] const QString& target() const;
        [[nodiscard]] QString summary() const;
        [[nodiscard]] QString svg() const;
        [[nodiscard]] qreal graphWidth() const;
        [[nodiscard]] qreal graphHeight() const;
        [[nodiscard]] qreal nodeWidth() const;
        [[nodiscard]] qreal nodeHeight() const;
        [[nodiscard]] QString orientation() const;
        Q_INVOKABLE [[nodiscard]] QString localFilePath(const QUrl& url) const;

        // Edge list for the QML Canvas to draw: each entry is {from, to, dashed}.
        Q_INVOKABLE [[nodiscard]] QVariantList edges() const;
        Q_INVOKABLE [[nodiscard]] QVariantList junctions() const;
        Q_INVOKABLE [[nodiscard]] QPointF nodeCenter(int index) const;
        Q_INVOKABLE [[nodiscard]] QString nodeSsa(int index) const;
        Q_INVOKABLE [[nodiscard]] QString nodeStatus(int index) const;
        Q_INVOKABLE [[nodiscard]] bool nodeIsTarget(int index) const;
        Q_INVOKABLE [[nodiscard]] QString nodeRole(int index) const;

      signals:
        void graphChanged();

      private:
        void relayout();
        void placeNodes();
        [[nodiscard]] qreal verticalRouteY(qreal fromY, qreal toY,
                                           const QString& destination) const;

        // The drawn line of an edge, the same for the QML Canvas, the junctions and the SVG.
        struct EdgeRoute {
            QString from;
            QString to;
            bool dashed = false;
            QPointF start;
            QPointF end;
            // routeY in the vertical layout, routeX in the horizontal one.
            qreal bend = 0;
            // Downward (vertical) or left to right (horizontal): the arrow side.
            bool forward = true;
        };
        [[nodiscard]] std::vector<EdgeRoute> edgeRoutes() const;

        struct GraphNode {
            QString ssa;
            QString status;
            QString role;
            QPointF position;
            bool isTarget = false;
        };
        struct GraphEdge {
            QString from;
            QString to;
            bool dashed = false;
        };

        std::vector<GraphNode> nodes_;
        std::vector<GraphEdge> edges_;
        std::vector<QString> ancestorSsa_;
        std::vector<QString> childSsa_;
        QString target_;
        qreal graphWidth_ = 0;
        qreal graphHeight_ = 0;
        qreal viewportWidth_ = 0;
        qreal viewportHeight_ = 0;
        bool verticalLayout_ = false;
    };

} // namespace ssa::presentation
