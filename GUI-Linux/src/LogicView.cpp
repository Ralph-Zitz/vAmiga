// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#include "LogicView.h"
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QQuickWindow>
#include <QSGTextNode>
#include <QTextLayout>
#include "Mesh.h"
#include "VAmiga.h"

using namespace vamiga;

LogicView::LogicView(QQuickItem *parent) : QQuickItem(parent)
{
    setFlag(ItemHasContents);
    setClip(true);
    connect(this, &LogicView::viewChanged, this, &QQuickItem::update);
}

void
LogicView::geometryChange(const QRectF &fresh, const QRectF &old)
{
    QQuickItem::geometryChange(fresh, old);
    Q_EMIT viewChanged();
}

// Returns the name of a memory area
static QString
symbolize(const MemoryDebuggerAPI &debugger, u32 addr)
{
    switch (debugger.getMemSrc(Accessor::CPU, addr)) {
        case MemSrc::NONE:                                      return "-";
        case MemSrc::CHIP: case MemSrc::CHIP_MIRROR:            return "CHIP";
        case MemSrc::SLOW: case MemSrc::SLOW_MIRROR:            return "SLOW";
        case MemSrc::FAST:                                      return "FAST";
        case MemSrc::CIA: case MemSrc::CIA_MIRROR:              return "CIA";
        case MemSrc::RTC:                                       return "RTC";
        case MemSrc::CUSTOM: case MemSrc::CUSTOM_MIRROR:        return debugger.regName(addr);
        case MemSrc::ZOR2_AUTOCONF: case MemSrc::ZOR3_AUTOCONF: return "ACONF";
        case MemSrc::ZOR2: case MemSrc::ZOR3:                   return "ZORRO";
        case MemSrc::ROM: case MemSrc::ROM_MIRROR: case MemSrc::EXT: return "ROM";
        case MemSrc::WOM:                                       return "WOM";
        case MemSrc::MOBO:                                      return "MOBO";
        case MemSrc::MOBO_REGS:                                 return "MBREG";
        case MemSrc::SDMAC:                                     return "SDMAC";
        case MemSrc::GAYLE:                                     return "GAYLE";
        default:                                                return {};
    }
}

// Returns the name of a bus owner and the index of its color
static std::pair<QString, int>
describe(BusOwner owner)
{
    const long nr = long(owner);
    if (nr >= BUS_AUD0 && nr <= BUS_AUD3) return { QString("AUD%1").arg(nr - BUS_AUD0), 3 };
    if (nr >= BUS_BPL1 && nr <= BUS_BPL6) return { QString("BPL%1").arg(nr - BUS_BPL1 + 1), 5 };
    if (nr >= BUS_SPRITE0 && nr <= BUS_SPRITE7) return { QString("SPR%1").arg(nr - BUS_SPRITE0), 4 };
    switch (nr) {
        case BUS_COPPER:  return { "COP", 0 };
        case BUS_BLITTER: return { "BLT", 1 };
        case BUS_DISK:    return { "DSK", 2 };
        case BUS_CPU:     return { "CPU", 6 };
        case BUS_REFRESH: return { "REF", 7 };
        case BUS_BLOCKED: return { "BLK", -2 };
        default:          return { "-", -1 };
    }
}

void
LogicView::refresh()
{
    data = {};
    if (!machine) return;

    const auto &core = *machine->core();
    const auto &analyzer = core.agnus.logicAnalyzer;

    // All samples have to stem from the same recording
    core.suspend();
    const auto count = std::min(analyzer.getTraceCount(), isize(segments));
    for (isize nr = 0; nr < count; nr++) {

        // The latest sample comes last
        const auto sample = analyzer.getTraceSample(nr);
        auto &segment = data[size_t(segments - 1 - nr)];
        segment.position = int(sample.hpos);
        for (size_t i = 0; i < 4; i++) if (sample.values[i] >= 0) segment.values[i + 2] = int(sample.values[i]);
        std::tie(segment.owner, segment.color) = describe(sample.owner);
        if (segment.color == -1) continue;
        segment.values[0] = int(sample.addrBus);
        segment.values[1] = int(sample.dataBus);
        if (symbolic) segment.symbol = symbolize(core.mem.debugger, sample.addrBus);
    }
    core.resume();
    update();
}

QString
LogicView::number(int value, int bits) const
{
    const bool hex = format < 2, padding = format & 1;
    const int digits = !padding ? 0 : hex ? (bits + 3) / 4 : int(QString::number((1 << bits) - 1).size());
    return QString("%1").arg(value, digits, hex ? 16 : 10, QChar('0')).toUpper();
}

QString
LogicView::label(int signal, int segment) const
{
    const auto &s = data[size_t(segment)];
    const auto value = s.values[size_t(signal)];
    if (!value) return {};
    return signal == 0 && symbolic && !s.symbol.isEmpty() ? s.symbol : number(*value, signal == 0 ? 24 : 16);
}

QSGNode *
LogicView::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    // The first child holds the lines, the second one the text
    if (!old) {
        old = new QSGNode;
        old->appendChildNode(Mesh().update(nullptr));
        old->appendChildNode(window()->createTextNode());
    }
    auto *text = static_cast<QSGTextNode *>(old->lastChild());
    text->clear();
    text->setColor(color);

    Mesh mesh;
    const double dx = width() * zoom / segments, dy = headerHeight(), slope = std::min(3.0, dx / 4);
    const double signalHeight = std::min(24.0, dy - 4);
    QColor hairline = color;
    hairline.setAlphaF(0.15f);
    const Mesh::Color ink = color;

    auto mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    mono.setPixelSize(11);
    QFont header = QGuiApplication::font();
    header.setPixelSize(11);
    const QFontMetricsF monoMetrics(mono), headerMetrics(header);

    // Draws centered text if there is enough space for it
    const auto write = [&](const QString &string, const QRectF &rect, const QFont &font, const QFontMetricsF &metrics) {
        const double space = metrics.horizontalAdvance(string);
        if (string.isEmpty() || space > rect.width() - 2) return;
        QTextLayout layout(string, font);
        layout.beginLayout();
        layout.createLine();
        layout.endLayout();
        text->addTextLayout(QPointF(rect.center().x() - space / 2, rect.center().y() - metrics.height() / 2), &layout);
    };

    // Only deal with the visible part
    const int first = std::clamp(int(offset / dx), 0, segments - 1);
    const int last = std::clamp(int((offset + width()) / dx), 0, segments - 1);
    for (int i = first; i <= last; i++) {

        const auto &segment = data[size_t(i)];
        const double x = i * dx - offset;
        if (i > 0) mesh.rect({ x - 0.25, 0, 0.5, height() }, hairline);

        if (segment.position) write(number(*segment.position, 8), { x, 0, dx, dy / 2 - 2 }, header, headerMetrics);
        if (segment.color != -1) {
            const auto bar = segment.color < 0 ? QColor(Qt::red) : QColor(owners.value(segment.color, "#808080"));
            mesh.rect({ x, dy / 2 - 2, dx, 4 }, bar);
        }
        write(segment.owner, { x, dy / 2 + 2, dx, dy / 2 - 2 }, header, headerMetrics);

        for (int nr = 0; nr < signalCount; nr++) {

            const double y1 = dy * (nr + 1) + (dy - signalHeight) / 2, y2 = y1 + signalHeight, mid = (y1 + y2) / 2;
            const auto value = segment.values[size_t(nr)];
            const auto same = [&](int other) {
                return other < 0 || other >= segments || data[size_t(other)].values[size_t(nr)] == value;
            };
            if (!value) {
                mesh.line({ { x, mid }, { x + dx, mid } }, 1, hairline);
                continue;
            }

            // The lines cross each other where the value changes
            const double left = same(i - 1) ? 0 : slope, right = same(i + 1) ? 0 : slope;
            for (const double y : { y1, y2 }) {
                std::array<QPointF, 4> points;
                size_t count = 0;
                if (left > 0) points[count++] = { x, mid };
                points[count++] = { x + left, y };
                points[count++] = { x + dx - right, y };
                if (right > 0) points[count++] = { x + dx, mid };
                mesh.line(std::span(points.data(), count), 1.2, ink);
            }
            write(label(nr, i), { x, y1, dx, signalHeight }, mono, monoMetrics);
        }
    }
    mesh.update(old->firstChild());
    return old;
}
