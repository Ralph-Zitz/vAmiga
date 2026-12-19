// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#pragma once

#include <QColor>
#include <QPointer>
#include <QQuickItem>
#include <array>
#include <optional>
#include "Machine.h"

/* Shows the signals recorded by the logic analyzer: the address bus, the data
 * bus, and four probes. Each segment stands for one DMA cycle.
 */
class LogicView : public QQuickItem {

    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(Machine *machine MEMBER machine NOTIFY viewChanged)
    Q_PROPERTY(int format MEMBER format NOTIFY viewChanged)
    Q_PROPERTY(bool symbolic MEMBER symbolic NOTIFY viewChanged)
    Q_PROPERTY(qreal zoom MEMBER zoom NOTIFY viewChanged)           // Width of all segments in window widths
    Q_PROPERTY(qreal offset MEMBER offset NOTIFY viewChanged)       // Position of the left border
    Q_PROPERTY(QColor color MEMBER color NOTIFY viewChanged)
    Q_PROPERTY(QStringList owners MEMBER owners NOTIFY viewChanged) // Colors of the bus owners
    Q_PROPERTY(qreal headerHeight READ headerHeight NOTIFY viewChanged)

public:

    static constexpr int segments = 256;
    static constexpr int signalCount = 6;

    explicit LogicView(QQuickItem *parent = nullptr);

    qreal headerHeight() const { return height() / (signalCount + 1); }

    // Fetches the latest samples
    Q_INVOKABLE void refresh();

    // Returns the displayed value of a signal (for testing)
    Q_INVOKABLE QString label(int signal, int segment) const;

Q_SIGNALS:

    void viewChanged();

protected:

    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;
    void geometryChange(const QRectF &fresh, const QRectF &old) override;

private:

    struct Segment {
        std::array<std::optional<int>, signalCount> values;
        std::optional<int> position;
        QString owner;
        QString symbol;             // Name of the memory area the address belongs to
        int color = -1;             // Index into 'owners', or -2 for a blocked bus
    };
    QString number(int value, int bits) const;

    QPointer<Machine> machine;
    int format = 0;
    bool symbolic = false;
    qreal zoom = 1, offset = 0;
    QColor color = Qt::black;
    QStringList owners;
    std::array<Segment, segments> data;
};
