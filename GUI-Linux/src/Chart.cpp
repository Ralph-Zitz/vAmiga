// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#include "Chart.h"
#include <QQuickWindow>
#include <QSGSimpleTextureNode>
#include <algorithm>
#include <array>
#include <numbers>
#include <utility>
#include "Mesh.h"
#include "VAmiga.h"

using namespace vamiga;

//
// Chart
//

Chart::Chart(QQuickItem *parent) : QQuickItem(parent)
{
    setFlag(ItemHasContents);
    connect(this, &Chart::viewChanged, this, &QQuickItem::update);
    clock.start();
}

double
Chart::scaled(double value) const
{
    if (!std::isfinite(value) || maximum <= 0) return 0;
    value = std::clamp(value, 0.0, double(maximum));
    return logarithmic ? std::log(1 + 19 * value / maximum) / std::log(20.0) * maximum : value;
}

void
Chart::append(qreal value1, qreal value2)
{
    const auto now = clock.elapsed();
    samples.push_back({ now, scaled(value1), scaled(value2) });

    // Keep one more value to the left of the visible area
    while (samples.size() > 2 && samples[1].time < now - timeSpan) samples.pop_front();
    Q_EMIT appended();

    // Don't draw the same picture again
    if (gauge) {
        if (std::abs(latest() - drawn) * 500 < maximum) return;
    } else if (samples.front().time <= now - timeSpan && std::ranges::all_of(samples, [&](const Sample &s) {
        return s.value1 == samples.back().value1 && s.value2 == samples.back().value2; })) {
        if (std::exchange(flat, true)) return;
    } else {
        flat = false;
    }
    update();
}

// Adds points between the given ones to make a line look smooth
static std::vector<QPointF>
smoothed(const std::vector<QPointF> &points, double bottom, int steps)
{
    std::vector<QPointF> result;
    if (points.empty()) return result;
    if (steps == 1) return points;
    result.reserve(points.size() * size_t(steps));

    for (size_t i = 0; i + 1 < points.size(); i++) {
        const QPointF p0 = points[i ? i - 1 : 0], p1 = points[i], p2 = points[i + 1], p3 = points[std::min(i + 2, points.size() - 1)];
        for (int k = 0; k < steps; k++) {
            const double t = double(k) / steps;
            const double y = 0.5 * (2 * p1.y() + (p2.y() - p0.y()) * t + (2 * p0.y() - 5 * p1.y() + 4 * p2.y() - p3.y()) * t * t
                                    + (3 * p1.y() - p0.y() - 3 * p2.y() + p3.y()) * t * t * t);
            result.push_back({ p1.x() + (p2.x() - p1.x()) * t, std::clamp(y, 0.0, bottom) });
        }
    }
    result.push_back(points.back());
    return result;
}

QSGNode *
Chart::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    Mesh mesh;
    const double w = width(), h = height();
    drawn = latest();

    if (gauge) {

        // Three quarters of a circle with a gap at the bottom
        const double radius = std::min(w, h) / 2 - 5, thickness = std::max(3.0, radius * 0.16);
        const QPointF center(w / 2, h / 2 + radius * 0.1);
        const auto at = [&](double t) {
            const double angle = (0.75 + 1.5 * t) * std::numbers::pi;
            return center + radius * QPointF(std::cos(angle), std::sin(angle));
        };
        const auto shade = [&](double t) {
            if (gradient.size() < 2) return color1;
            const double position = t * double(gradient.size() - 1);
            const auto nr = std::min(qsizetype(position), gradient.size() - 2);
            const QColor a(gradient[nr]), b(gradient[nr + 1]);
            const float f = float(position - double(nr)), g = 1 - f;
            return QColor::fromRgbF(g * a.redF() + f * b.redF(), g * a.greenF() + f * b.greenF(), g * a.blueF() + f * b.blueF());
        };
        std::array<QPointF, 65> points;
        std::array<Mesh::Color, 65> colors;
        for (size_t i = 0; i < points.size(); i++) { points[i] = at(double(i) / 64); colors[i] = shade(double(i) / 64); }
        mesh.line(points, thickness, colors);

        // The marker
        const auto marker = at(maximum > 0 ? std::clamp(latest() / maximum, 0.0, 1.0) : 0.0);
        const auto dot = [&](double size, const QColor &color) {
            const double r = size / 4;
            std::array<QPointF, 25> circle;
            for (size_t i = 0; i < circle.size(); i++) {
                const double angle = double(i) * std::numbers::pi / 12;
                circle[i] = marker + r * QPointF(std::cos(angle), std::sin(angle));
            }
            mesh.line(circle, 2 * r, color);
        };
        dot(thickness + 5, QColor("#202020"));
        dot(thickness + 1, Qt::white);
        return mesh.update(old);
    }

    // Grid lines
    QColor grid = lineColor;
    grid.setAlphaF(0.2f);
    const int lines = logarithmic ? 7 : 5;
    for (int i = 0; i < lines; i++) {
        double y = double(i) / (lines - 1);
        if (logarithmic) y = std::log(1 + 19 * y) / std::log(20.0);
        mesh.rect({ 0, std::min(h - 1, h - h * y), w, 1 }, grid);
    }

    // The second value is at the bottom
    if (samples.size() >= 2) {
        const auto now = samples.back().time;
        std::vector<QPointF> lower, upper;
        lower.reserve(samples.size());
        upper.reserve(samples.size());
        bool both = false;
        for (const auto &sample : samples) {
            const double x = std::max(0.0, w - w * double(now - sample.time) / timeSpan);
            lower.push_back({ x, h - h * sample.value2 / maximum });
            upper.push_back({ x, h - h * std::min(1.0, (sample.value1 + sample.value2) / maximum) });
            both |= sample.value2 > 0;
        }
        // Additional points are only needed if the samples are far apart
        const double distance = w / double(samples.size() - 1);
        const int steps = std::clamp(int(std::ceil(distance / 3)), 1, 4);
        lower = smoothed(lower, h, steps);
        upper = smoothed(upper, h, steps);

        const auto area = [&](const std::vector<QPointF> &top, const std::vector<QPointF> &bottom, const QColor &color) {
            const float red = color.redF(), green = color.greenF(), blue = color.blueF();
            mesh.area(top, bottom, [&](double y) { return Mesh::Color(red, green, blue, float(0.75 - 0.5 * y / h)); });
        };
        std::vector<QPointF> base = lower;
        for (auto &p : base) p.setY(h);
        if (both) area(lower, base, color2);
        area(upper, both ? lower : base, color1);

        QColor edge = lineColor;
        edge.setAlphaF(0.5f);
        mesh.line(upper, 1.5, edge);
    }
    return mesh.update(old);
}

//
// Waveform
//

Waveform::Waveform(QQuickItem *parent) : QQuickItem(parent)
{
    setFlag(ItemHasContents);
    image.fill(Qt::transparent);
}

void
Waveform::refresh()
{
    if (!machine || !isVisible()) return;

    // The core returns the highest amplitude, which is used to scale the next picture
    const auto &port = machine->core()->audioPort;
    auto *pixels = reinterpret_cast<u32 *>(image.bits());
    if (amplitude <= 0) amplitude = 0.01f;
    amplitude = channel == 0 ? port.drawL(pixels, image.width(), image.height(), amplitude, 0xFF888888)
                             : port.drawR(pixels, image.width(), image.height(), amplitude, 0xFF888888);
    dirty = true;
    update();
}

QSGNode *
Waveform::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    auto *node = static_cast<QSGSimpleTextureNode *>(old);
    if (!node) {
        node = new QSGSimpleTextureNode;
        node->setOwnsTexture(true);
        node->setFiltering(QSGTexture::Linear);
        dirty = true;
    }
    if (std::exchange(dirty, false)) node->setTexture(window()->createTextureFromImage(image, QQuickWindow::TextureHasAlphaChannel));
    node->setRect(boundingRect());
    return node;
}

//
// Dashboard
//

QList<double>
Dashboard::values(int kind, double gpuFps) const
{
    if (!machine) return { 0 };
    const auto &core = *machine->core();

    if (kind <= 4) {
        const auto &mem = core.mem.getMetrics();
        switch (kind) {
            case 1:  return { mem.chipReads.accumulated, mem.chipWrites.accumulated };
            case 2:  return { mem.slowReads.accumulated, mem.slowWrites.accumulated };
            case 3:  return { mem.fastReads.accumulated, mem.fastWrites.accumulated };
            default: return { mem.kickReads.accumulated, mem.kickWrites.accumulated };
        }
    }
    if (kind <= 10) {
        const auto &dma = core.agnus.getMetrics();
        switch (kind) {
            case 5:  return { dma.copperActivity };
            case 6:  return { dma.blitterActivity };
            case 7:  return { dma.diskActivity };
            case 8:  return { dma.audioActivity };
            case 9:  return { dma.spriteActivity };
            default: return { dma.bitplaneActivity };
        }
    }
    switch (kind) {
        case 11: return { machine->ciaActivity(0) };
        case 12: return { machine->ciaActivity(1) };
        case 13: return { machine->frequency() * double(std::max<qint64>(1, machine->option("CPU.OVERCLOCKING"))) };
        case 14: return { machine->fps() };
        case 15: return { machine->cpuLoad() };
        case 16: return { gpuFps };
        default: return { core.audioPort.getMetrics().fillLevel };
    }
}
