// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#pragma once

#include <QColor>
#include <QPointF>
#include <QRectF>
#include <QSGGeometryNode>
#include <QSGVertexColorMaterial>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <span>
#include <vector>

/* Collects colored triangles that the graphics card draws in a single pass.
 * The borders of lines fade out, which makes them look smooth. Neighboring
 * triangles share their corners. The memory is reused for the next picture.
 */
class Mesh {

public:

    // A color as the graphics card expects it (multiplied with the opacity)
    struct Color {
        uchar r = 0, g = 0, b = 0, a = 0;
        Color() = default;
        Color(const QColor &c) : Color(c.redF(), c.greenF(), c.blueF(), c.alphaF()) { }
        Color(float red, float green, float blue, float alpha)
            : r(part(red * alpha)), g(part(green * alpha)), b(part(blue * alpha)), a(part(alpha)) { }
        static uchar part(float x) { return uchar(255 * x + 0.5f); }
    };

    Mesh() { vertices().clear(); indices().clear(); }

    void quad(QPointF a, QPointF b, QPointF c, QPointF d, Color ca, Color cb, Color cc, Color cd)
    {
        const int first = add(a, ca);
        add(b, cb); add(c, cc); add(d, cd);
        connect(first, first + 1, first + 2, first + 3);
    }
    void rect(const QRectF &r, Color c)
    {
        quad(r.topLeft(), r.topRight(), r.bottomRight(), r.bottomLeft(), c, c, c, c);
    }

    // Fills the area between two lines with the same number of points. 'shade' maps a height to a color
    template <typename F> void area(std::span<const QPointF> top, std::span<const QPointF> bottom, F &&shade)
    {
        for (size_t i = 0; i < top.size(); i++) {
            const int nr = add(top[i], shade(top[i].y()));
            add(bottom[i], shade(bottom[i].y()));
            if (i > 0) connect(nr - 2, nr, nr + 1, nr - 1);
        }
    }

    // Draws a line through all points. Takes one color per point or a single one
    void line(std::span<const QPointF> points, double width, std::span<const Color> colors)
    {
        const size_t count = points.size();
        if (count < 2) return;
        const double inner = std::max(0.0, width / 2 - 0.4), outer = width / 2 + 0.6;

        const auto unit = [](QPointF v) { const double l = std::sqrt(v.x() * v.x() + v.y() * v.y()); return l > 0 ? v / l : QPointF(); };
        QPointF before;
        for (size_t i = 0; i < count; i++) {

            // Compute a vector that is perpendicular to the line
            const QPointF after = i + 1 < count ? unit(points[i + 1] - points[i]) : QPointF();
            const QPointF along = unit(before + after), side = i > 0 ? before : after;
            const QPointF across(-along.y(), along.x());
            const double bend = std::abs(across.x() * -side.y() + across.y() * side.x());
            const QPointF n = across / std::max(0.5, bend);
            before = after;

            const Color color = colors.size() == 1 ? colors[0] : colors[i];
            const int nr = add(points[i] - n * outer, {});
            add(points[i] - n * inner, color);
            add(points[i] + n * inner, color);
            add(points[i] + n * outer, {});
            if (i > 0) for (int k = 0; k < 3; k++) connect(nr - 4 + k, nr - 3 + k, nr + 1 + k, nr + k);
        }
    }
    void line(std::initializer_list<QPointF> points, double width, Color color)
    {
        line(std::span(points.begin(), points.size()), width, std::span(&color, 1));
    }
    void line(std::span<const QPointF> points, double width, Color color) { line(points, width, std::span(&color, 1)); }

    // Passes everything on to the scene graph
    QSGGeometryNode *update(QSGNode *old) const
    {
        auto *node = static_cast<QSGGeometryNode *>(old);
        if (!node) {
            node = new QSGGeometryNode;
            auto *geometry = new QSGGeometry(QSGGeometry::defaultAttributes_ColoredPoint2D(), 0, 0);
            geometry->setDrawingMode(QSGGeometry::DrawTriangles);
            geometry->setVertexDataPattern(QSGGeometry::StreamPattern);
            geometry->setIndexDataPattern(QSGGeometry::StreamPattern);
            node->setGeometry(geometry);
            node->setMaterial(new QSGVertexColorMaterial);
            node->setFlags(QSGNode::OwnsGeometry | QSGNode::OwnsMaterial);
        }
        auto *geometry = node->geometry();
        geometry->allocate(int(vertices().size()), int(indices().size()));
        if (!vertices().empty()) std::memcpy(geometry->vertexData(), vertices().data(), vertices().size() * sizeof(Vertex));
        if (!indices().empty()) std::memcpy(geometry->indexData(), indices().data(), indices().size() * sizeof(quint16));
        node->markDirty(QSGNode::DirtyGeometry);
        return node;
    }

private:

    using Vertex = QSGGeometry::ColoredPoint2D;

    // Each render thread has its own memory. There is never more than one mesh at a time
    static std::vector<Vertex> &vertices() { thread_local std::vector<Vertex> data; return data; }
    static std::vector<quint16> &indices() { thread_local std::vector<quint16> data; return data; }

    static int add(QPointF p, Color c)
    {
        auto &list = vertices();
        list.push_back({ float(p.x()), float(p.y()), c.r, c.g, c.b, c.a });
        return int(list.size()) - 1;
    }
    static void connect(int a, int b, int c, int d)
    {
        if (vertices().size() > 0xFFFF) return;
        auto &list = indices();
        list.insert(list.end(), { quint16(a), quint16(b), quint16(c), quint16(a), quint16(c), quint16(d) });
    }
};
