// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#pragma once

#include <QMutex>
#include <QPointer>
#include <QQuickRhiItem>
#include <memory>
#include "Machine.h"

// Performance data, written by the render thread
struct DisplayStats {

    QMutex mutex;
    QString device, backend;
    bool software = false;
    QList<float> intervals;     // Time between two rendered frames in ms
    QList<float> gpuTimes;      // Time the GPU spent on a frame in ms
    qint64 uploaded = 0;        // Amiga frames handed over to the GPU
    qint64 repeated = 0;        // Host frames without a new Amiga frame
    qint64 skipped = 0;         // Amiga frames that were never shown
};

// Shows the picture of a machine and passes on keyboard and mouse events
class AmigaScreen : public QQuickRhiItem {

    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(Machine *machine READ machine WRITE setMachine NOTIFY machineChanged)
    Q_PROPERTY(QString gpu MEMBER gpu NOTIFY gpuChanged)
    Q_PROPERTY(bool softwareRendering MEMBER softwareRendering NOTIFY gpuChanged)
    Q_PROPERTY(bool mouseGrabbed READ mouseGrabbed NOTIFY mouseGrabbedChanged)

public:

    explicit AmigaScreen(QQuickItem *parent = nullptr);

    Machine *machine() const { return m_machine; }
    void setMachine(Machine *machine);
    bool mouseGrabbed() const;
    QQuickRhiItemRenderer *createRenderer() override;

    Q_INVOKABLE void grabMouse();
    Q_INVOKABLE void releaseMouse();

    // Called by the renderer when the graphics device is known
    void setGpu(const QString &name, bool software);

    // Returns a summary of the collected data and starts over
    Q_INVOKABLE QVariantMap takeStats();

    std::shared_ptr<DisplayStats> stats = std::make_shared<DisplayStats>();

Q_SIGNALS:

    void machineChanged();
    void gpuChanged();
    void mouseGrabbedChanged();

protected:

    bool event(QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void hoverMoveEvent(QHoverEvent *event) override;

private:

    QPointer<Machine> m_machine;
    QString gpu;
    bool softwareRendering = false;
};
