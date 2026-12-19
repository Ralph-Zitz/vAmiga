// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#pragma once

#include <QColor>
#include <QLineF>
#include <QPointF>
#include <QRectF>
#include <QSGGeometryNode>
#include <QSGVertexColorMaterial>
#include <cmath>
#include <vector>

/* Collects colored triangles that the graphics card draws in a single pass.
 * The borders of lines fade out, which makes them look smooth.
 */
class Mesh {

    using Vertex = QSGGeometry::ColoredPoint2D;
    std::vector<Vertex> vertices;

    static Vertex vertex(QPointF p, const QColor &c)
    {
        Vertex v;
        const float a = c.alphaF();
        const auto part = [&](float x) { return uchar(std::lround(255 * x * a)); };
        v.set(float(p.x()), float(p.y()), part(c.redF()), part(c.greenF()), part(c.blueF()), uchar(c.alpha()));
        return v;
    }
    static QColor faded(QColor c) { c.setAlpha(0); return c; }

public:

    void quad(QPointF a, QPointF b, QPointF c, QPointF d, const QColor &ca, const QColor &cb, const QColor &cc, const QColor &cd)
    {
        for (const auto &[p, color] : { std::pair(a, ca), std::pair(b, cb), std::pair(c, cc),
                                        std::pair(a, ca), std::pair(c, cc), std::pair(d, cd) }) {
            vertices.push_back(vertex(p, color));
        }
    }
    void rect(const QRectF &r, const QColor &c)
    {
        quad(r.topLeft(), r.topRight(), r.bottomRight(), r.bottomLeft(), c, c, c, c);
    }

    // Draws a line through all points. Takes one color per point or a single one
    void line(const std::vector<QPointF> &points, double width, const std::vector<QColor> &colors)
    {
        const size_t count = points.size();
        if (count < 2) return;
        const auto color = [&](size_t i) { return colors.size() == 1 ? colors[0] : colors[i]; };
        const double inner = std::max(0.0, width / 2 - 0.4), outer = width / 2 + 0.6;

        // Computes a vector that is perpendicular to the line
        const auto normal = [&](size_t i) {
            const auto unit = [](QPointF v) { const double l = std::hypot(v.x(), v.y()); return l > 0 ? v / l : QPointF(); };
            const QPointF before = i > 0 ? unit(points[i] - points[i - 1]) : QPointF();
            const QPointF after = i + 1 < count ? unit(points[i + 1] - points[i]) : QPointF();
            const QPointF along = unit(before + after);
            const QPointF result(-along.y(), along.x());
            const QPointF side = i > 0 ? before : after;
            const double bend = std::abs(result.x() * -side.y() + result.y() * side.x());
            return result / std::max(0.5, bend);
        };
        QPointF n1 = normal(0);
        for (size_t i = 0; i + 1 < count; i++) {
            const QPointF n2 = normal(i + 1), p = points[i], q = points[i + 1];
            const QColor c = color(i), d = color(i + 1);
            quad(p - n1 * inner, p + n1 * inner, q + n2 * inner, q - n2 * inner, c, c, d, d);
            quad(p + n1 * inner, p + n1 * outer, q + n2 * outer, q + n2 * inner, c, faded(c), faded(d), d);
            quad(p - n1 * inner, p - n1 * outer, q - n2 * outer, q - n2 * inner, c, faded(c), faded(d), d);
            n1 = n2;
        }
    }

    // Passes everything on to the scene graph
    QSGGeometryNode *update(QSGNode *old) const
    {
        auto *node = static_cast<QSGGeometryNode *>(old);
        if (!node) {
            node = new QSGGeometryNode;
            auto *geometry = new QSGGeometry(QSGGeometry::defaultAttributes_ColoredPoint2D(), 0);
            geometry->setDrawingMode(QSGGeometry::DrawTriangles);
            geometry->setVertexDataPattern(QSGGeometry::StreamPattern);
            node->setGeometry(geometry);
            node->setMaterial(new QSGVertexColorMaterial);
            node->setFlags(QSGNode::OwnsGeometry | QSGNode::OwnsMaterial);
        }
        auto *geometry = node->geometry();
        geometry->allocate(int(vertices.size()));
        std::copy(vertices.begin(), vertices.end(), geometry->vertexDataAsColoredPoint2D());
        node->markDirty(QSGNode::DirtyGeometry);
        return node;
    }
};
