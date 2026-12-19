// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#pragma once

#include <QElapsedTimer>
#include <QImage>
#include <QMutex>
#include <QPointer>
#include <QQuickRhiItem>
#include <QTimer>
#include <QUrl>
#include <memory>
#include <utility>
#include "EffectChain.h"
#include "Machine.h"

// Performance data, written by the render thread
struct DisplayStats {

    QMutex mutex;
    QString device, backend;
    bool software = false;
    QList<float> intervals;     // Time between two rendered frames in ms
    QList<float> gpuTimes;      // Time the GPU spent on a frame in ms
    qint64 frames = 0;          // Number of rendered frames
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
    Q_PROPERTY(double aspect READ aspect NOTIFY cardPictureChanged)
    Q_PROPERTY(QSize cardPicture READ cardPicture NOTIFY cardPictureChanged)
    Q_PROPERTY(bool mouseGrabbed READ mouseGrabbed NOTIFY mouseGrabbedChanged)

public:

    // Textures of the renderer that can be read back
    enum Source { None, Emulator, Upscaled };

    explicit AmigaScreen(QQuickItem *parent = nullptr);

    Machine *machine() const { return m_machine; }
    void setMachine(Machine *machine);
    bool mouseGrabbed() const;
    QQuickRhiItemRenderer *createRenderer() override;

    Q_INVOKABLE void grabMouse();
    Q_INVOKABLE void releaseMouse();

    // Releases the mouse if the user has shaken it
    Q_INVOKABLE void mouseShaken();

    // Saves a screenshot as specified in the preferences
    Q_INVOKABLE void takeScreenshot();

    // Returns the number of frames per second since the last call
    Q_INVOKABLE double measureFps();

    // Interface for the renderer: the emulator texture is read back on request
    Source takeTextureRequest() { return std::exchange(requestedTexture, None); }
    void textureReceived(const QImage &image, bool card);

    // The effects to apply
    const Effects &effects() const { return m_effects; }

    // Size of the picture of the graphics card. Empty if the native video is shown
    QSize cardPicture() const { return m_cardPicture; }
    void setCardPicture(const QSize &size);

    // Aspect ratio of the picture
    double aspect() const;

    // Called by the renderer when the graphics device is known
    void setGpu(const QString &name, bool software);

    // Returns a summary of the collected data and starts over
    Q_INVOKABLE QVariantMap takeStats();

    std::shared_ptr<DisplayStats> stats = std::make_shared<DisplayStats>();

Q_SIGNALS:

    void machineChanged();
    void gpuChanged();
    void cardPictureChanged();
    void mouseGrabbedChanged();
    void exitFullscreenRequested();
    void screenshotSaved(const QUrl &url);
    void screenshotFailed(const QString &details);

protected:

    bool event(QEvent *event) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void hoverMoveEvent(QHoverEvent *event) override;
    void hoverEnterEvent(QHoverEvent *event) override;

private:

    QPointer<Machine> m_machine;
    QString gpu;
    bool softwareRendering = false;
    Source requestedTexture = None;
    Effects m_effects;
    QSize m_cardPicture;
    QTimer idleTimer;                   // Hides the mouse cursor in full screen
    QElapsedTimer fpsClock;
    qint64 lastFrames = 0;

    void saveScreenshot(const QImage &image);
    void cursorMoved();
    QPointF scaledMovement(qreal dx, qreal dy) const;
    void updateEffects();
    void captureMice();
    bool capturing = false;
    void reportSize();
};
