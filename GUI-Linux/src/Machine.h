// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QRectF>
#include <QTimer>
#include <QUrl>
#include <QVariant>
#include <QtQml/qqmlregistration.h>
#include <array>
#include <functional>
#include <memory>

namespace vamiga { class VAmiga; }
class AudioOutput;

// GUI-side copy of a message sent by the emulator thread
struct CoreMessage {

    long type = 0;
    qint64 value = 0;
    qint64 value2 = 0;
    std::array<int, 4> payload {};  // Viewport coordinates or drive parameters
    QString error;
};

/* A single virtual Amiga. Each emulator window owns one. All functions must be
 * called on the GUI thread; messages of the emulator thread are forwarded to it.
 */
class Machine : public QObject {

    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(bool powered READ powered NOTIFY stateChanged)
    Q_PROPERTY(bool running READ running NOTIFY stateChanged)
    Q_PROPERTY(bool warping READ warping NOTIFY stateChanged)
    Q_PROPERTY(bool hasRom READ hasRom NOTIFY romChanged)
    Q_PROPERTY(QString romTitle READ romTitle NOTIFY romChanged)
    Q_PROPERTY(bool hasAudio READ hasAudio CONSTANT)
    Q_PROPERTY(qreal powerLed MEMBER powerLed NOTIFY powerLedChanged)
    Q_PROPERTY(QVariantList drives READ drives NOTIFY drivesChanged)
    Q_PROPERTY(QRectF textureRect MEMBER textureRect NOTIFY textureRectChanged)
    Q_PROPERTY(double fps READ fps NOTIFY metricsChanged)
    Q_PROPERTY(double cpuLoad READ cpuLoad NOTIFY metricsChanged)
    Q_PROPERTY(int resyncs READ resyncs NOTIFY metricsChanged)
    Q_PROPERTY(int underflows MEMBER underflows NOTIFY metricsChanged)

public:

    explicit Machine(QObject *parent = nullptr);
    ~Machine() override;

    // The renderer shares ownership, because it lives on another thread
    std::shared_ptr<vamiga::VAmiga> core() const { return emu; }

    bool powered() const;
    bool running() const;
    bool warping() const;
    bool hasRom() const;
    QString romTitle() const;
    bool hasAudio() const;
    QVariantList drives() const;
    double fps() const { return emulatedFps; }
    double cpuLoad() const;
    int resyncs() const;

    // Controlling the machine
    Q_INVOKABLE void togglePower();
    Q_INVOKABLE void toggleRun();
    Q_INVOKABLE void toggleWarp();
    Q_INVOKABLE void reset();

    // Managing media files
    Q_INVOKABLE void openFile(const QUrl &url);
    Q_INVOKABLE void insertDisk(int nr, const QUrl &url);
    Q_INVOKABLE void ejectDisk(int nr);
    Q_INVOKABLE void loadRom(const QUrl &url, bool extension = false);
    Q_INVOKABLE void installAros();
    bool saveTexture(const QString &path);

    // Configuring the machine. Options are addressed by name, e.g., "MON.ZOOM"
    Q_INVOKABLE qint64 option(const QString &key, int id = -1) const;
    Q_INVOKABLE bool setOption(const QString &key, qint64 value, int id = -1);
    Q_INVOKABLE QVariantList choices(const QString &key) const;

    // Inspecting the machine
    Q_INVOKABLE QVariantMap cpuState(int instructions) const;

    // Input events
    void press(int keyCode);
    void release(int keyCode);
    void releaseAllKeys();
    bool moveMouse(qreal dx, qreal dy);
    void mouseButton(Qt::MouseButton button, bool down);

Q_SIGNALS:

    void stateChanged();
    void romChanged();
    void powerLedChanged();
    void drivesChanged();
    void textureRectChanged();
    void metricsChanged();
    void optionsChanged();
    void failed(const QString &title, const QString &details);

    // Emitted on the emulator thread
    void messageReceived(const CoreMessage &msg);

private:

    void startUp();
    void process(const CoreMessage &msg);
    void updateTextureRect();
    void updateMetrics();
    void saveRoms();
    bool attempt(const QString &title, const std::function<void()> &fn);

    std::shared_ptr<vamiga::VAmiga> emu;
    std::unique_ptr<AudioOutput> audio;
    QTimer metricsTimer;
    QElapsedTimer metricsClock;
    qint64 lastFrame = 0;
    double emulatedFps = 0;

    qreal powerLed = 0;
    int underflows = 0;
    std::array<QString, 4> diskNames;
    std::array<QString, 4> pendingNames;

    // Texture cutout in normalized coordinates
    QRectF textureRect;

    // Area used by the running software, in texels (for auto-centering)
    QRectF viewport;
};
