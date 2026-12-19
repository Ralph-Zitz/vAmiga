// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#pragma once

#include <QColor>
#include <QElapsedTimer>
#include <QImage>
#include <QPointer>
#include <QQuickItem>
#include <deque>
#include "Machine.h"

/* Shows how a value has changed within the last five seconds, or the current
 * value as a gauge. A value may be the sum of two parts.
 */
class Chart : public QQuickItem {

    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool gauge MEMBER gauge NOTIFY viewChanged)
    Q_PROPERTY(bool logarithmic MEMBER logarithmic NOTIFY viewChanged)
    Q_PROPERTY(qreal maximum MEMBER maximum NOTIFY viewChanged)
    Q_PROPERTY(QColor color1 MEMBER color1 NOTIFY viewChanged)
    Q_PROPERTY(QColor color2 MEMBER color2 NOTIFY viewChanged)
    Q_PROPERTY(QColor lineColor MEMBER lineColor NOTIFY viewChanged)
    Q_PROPERTY(QStringList gradient MEMBER gradient NOTIFY viewChanged)     // Colors of the gauge
    Q_PROPERTY(qreal latest READ latest NOTIFY appended)

public:

    explicit Chart(QQuickItem *parent = nullptr);

    Q_INVOKABLE void append(qreal value1, qreal value2 = 0);

    // The displayed value. It is scaled if the chart is logarithmic
    qreal latest() const { return samples.empty() ? 0 : samples.back().value1 + samples.back().value2; }

Q_SIGNALS:

    void viewChanged();
    void appended();

protected:

    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;

private:

    static constexpr qint64 timeSpan = 5000;

    struct Sample { qint64 time; double value1, value2; };
    std::deque<Sample> samples;
    QElapsedTimer clock;

    double scaled(double value) const;

    double drawn = 0;                   // The value in the latest picture
    bool flat = false;                  // All values are the same

    bool gauge = false, logarithmic = false;
    qreal maximum = 1;
    QColor color1 = "#3399ff", color2 = "#ff3399", lineColor = Qt::gray;
    QStringList gradient;
};

// Shows what the Amiga is playing
class Waveform : public QQuickItem {

    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(Machine *machine MEMBER machine NOTIFY viewChanged)
    Q_PROPERTY(int channel MEMBER channel NOTIFY viewChanged)       // 0 = left, 1 = right

public:

    explicit Waveform(QQuickItem *parent = nullptr);
    Q_INVOKABLE void refresh();

Q_SIGNALS:

    void viewChanged();

protected:

    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;

private:

    QPointer<Machine> machine;
    int channel = 0;
    float amplitude = 0;            // The highest one of the previous picture
    QImage image { 300, 100, QImage::Format_RGBA8888_Premultiplied };
    bool dirty = true;
};

// Supplies the dashboard with data
class Dashboard : public QObject {

    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(Machine *machine MEMBER machine NOTIFY machineChanged)

public:

    using QObject::QObject;

    /* Returns the current values (one or two). The kinds are numbered like the
     * panels of the macOS app, from 1 (Chip Ram) to 17 (audio buffer).
     */
    Q_INVOKABLE QList<double> values(int kind, double gpuFps) const;

Q_SIGNALS:

    void machineChanged();

private:

    QPointer<Machine> machine;
};
