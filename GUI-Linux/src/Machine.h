// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QRectF>
#include <QSet>
#include <QSize>
#include <QTimer>
#include <QUrl>
#include <QVariant>
#include <QVariantAnimation>
#include <QtQml/qqmlregistration.h>
#include <array>
#include <functional>
#include <memory>
#include <vector>

namespace vamiga { class VAmiga; class Snapshot; }
class AudioOutput;
class FrameSource;
class QImage;

// GUI-side copy of a message sent by the emulator thread
struct CoreMessage {

    long type = 0;
    qint64 value = 0;
    qint64 value2 = 0;
    std::array<int, 4> payload {};  // Viewport coordinates or drive parameters
    QString error;
    std::shared_ptr<vamiga::Snapshot> snapshot;
};

/* A single virtual Amiga. Each emulator window owns one. All functions must be
 * called on the GUI thread; messages of the emulator thread are forwarded to it.
 */
class Machine : public QObject {

    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(bool powered READ powered NOTIFY stateChanged)
    Q_PROPERTY(bool running READ running NOTIFY stateChanged)
    Q_PROPERTY(bool paused READ paused NOTIFY stateChanged)
    Q_PROPERTY(bool warping READ warping NOTIFY stateChanged)
    Q_PROPERTY(bool hasRom READ hasRom NOTIFY romChanged)
    Q_PROPERTY(QString romTitle READ romTitle NOTIFY romChanged)
    Q_PROPERTY(bool hasAudio READ hasAudio CONSTANT)
    Q_PROPERTY(qreal powerLed MEMBER powerLed NOTIFY powerLedChanged)
    Q_PROPERTY(QVariantList drives READ drives NOTIFY drivesChanged)
    Q_PROPERTY(QVariantList hardDrives READ hardDrives NOTIFY drivesChanged)
    Q_PROPERTY(bool muted MEMBER muted NOTIFY stateChanged)
    Q_PROPERTY(bool tracking READ tracking NOTIFY stateChanged)
    Q_PROPERTY(bool halted READ halted NOTIFY stateChanged)
    Q_PROPERTY(QString infoText MEMBER infoText NOTIFY stateChanged)
    Q_PROPERTY(QString cardProblem READ cardProblem NOTIFY optionsChanged)
    Q_PROPERTY(QString z3RamName READ z3RamName NOTIFY optionsChanged)
    Q_PROPERTY(QString z3RamProblem READ z3RamProblem NOTIFY optionsChanged)
    Q_PROPERTY(int speed READ speed WRITE setSpeed NOTIFY optionsChanged)
    Q_PROPERTY(int warpMode READ warpMode NOTIFY optionsChanged)
    Q_PROPERTY(int acceleration READ acceleration NOTIFY optionsChanged)
    Q_PROPERTY(QVariantList servers READ servers NOTIFY serversChanged)
    Q_PROPERTY(int gameDevice1 READ gameDevice1 WRITE setGameDevice1 NOTIFY gameDevicesChanged)
    Q_PROPERTY(int gameDevice2 READ gameDevice2 WRITE setGameDevice2 NOTIFY gameDevicesChanged)
    Q_PROPERTY(QVariantList snapshots READ snapshots NOTIFY snapshotsChanged)
    Q_PROPERTY(QString workspace MEMBER workspace NOTIFY workspaceChanged)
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

    // Delivers the pictures
    std::shared_ptr<FrameSource> frameSource() const { return frames; }

    bool powered() const;
    bool running() const;
    bool paused() const;
    bool warping() const;
    bool hasRom() const;
    QString romTitle() const;
    bool hasAudio() const;
    QVariantList drives() const { return driveStatus; }
    double fps() const { return emulatedFps; }
    double cpuLoad() const;
    double ciaActivity(int nr);             // Share of time a CIA has been awake lately
    int acceleration() const;                           // Overclocking factor (1 = original speed)
    double frequency() const { return megahertz * acceleration(); }     // CPU frequency in MHz
    int resyncs() const;
    QVariantList hardDrives() const { return hardDriveStatus; }
    bool tracking() const;
    bool halted() const;
    int speed() const;
    void setSpeed(int percent);
    int warpMode() const;
    QVariantList servers() const;

    // Controlling the machine
    Q_INVOKABLE void togglePower();
    Q_INVOKABLE void toggleRun();
    Q_INVOKABLE void toggleWarp();
    Q_INVOKABLE void reset();
    Q_INVOKABLE void powerOff();
    Q_INVOKABLE void stepInto();
    Q_INVOKABLE void stepOver();
    Q_INVOKABLE void finishLine();
    Q_INVOKABLE void finishFrame();
    Q_INVOKABLE QString stateDescription() const;

    // Tells the machine whether its window is active
    Q_INVOKABLE void setActive(bool active);

    // Informs the machine about the refresh rate of the monitor
    Q_INVOKABLE void setRefreshRate(qreal hz);

    // Informs the machine about the size of the picture on the screen
    void setDisplaySize(QSize pixels);

    // Returns the value for the activity display: text and level (0 to 1)
    Q_INVOKABLE QVariantMap activity(int type, double gpuFps) const;

    // Opens a file of any supported type
    Q_INVOKABLE void openFile(const QUrl &url);
    static QString fileKind(const QString &path);

    // Checks for unsaved disks. Returns an empty string if there are none, or if
    // the user does not want to be asked. Use -1 to check all drives
    Q_INVOKABLE QString unsavedFloppies(int nr = -1) const;
    Q_INVOKABLE QString unsavedHardDrives(int nr = -1) const;

    // Reads the state of all drives and emits a signal if something has changed
    void updateDrives();

    // Floppy drives
    Q_INVOKABLE void insertDisk(int nr, const QUrl &url);
    Q_INVOKABLE void ejectDisk(int nr);
    Q_INVOKABLE bool newDisk(int nr, int fileSystem, int bootBlock, const QString &name, const QUrl &folder = {});
    Q_INVOKABLE void exportDiskTo(int nr, const QString &path);
    Q_INVOKABLE void setWriteProtected(int nr, bool value);

    // Hard drives. Those functions that alter the configuration restart the machine
    Q_INVOKABLE bool newHardDrive(int nr, int c, int h, int s, int fileSystem, const QString &name, const QUrl &folder = {});
    Q_INVOKABLE void attachHardDrive(int nr, const QUrl &url);
    Q_INVOKABLE void detachHardDrive(int nr);
    Q_INVOKABLE void keepInMemory(int nr);
    Q_INVOKABLE void keepInFile(int nr, const QUrl &url);
    Q_INVOKABLE void persistHardDrive(int nr);
    Q_INVOKABLE void setHardDriveProtected(int nr, bool value);
    Q_INVOKABLE void setBootable(int nr, bool value);
    Q_INVOKABLE void setWriteThrough(int nr, bool value);
    Q_INVOKABLE QVariantMap geometry(int nr) const;
    Q_INVOKABLE bool changeGeometry(int nr, int c, int h, int s);

    // ROMs
    Q_INVOKABLE void loadRom(const QUrl &url, bool extension = false);
    Q_INVOKABLE void installAros();
    Q_INVOKABLE void installBundledRom(const QString &name);
    Q_INVOKABLE void removeRom(bool extension);
    Q_INVOKABLE QVariantMap romInfo(bool extension) const;
    Q_INVOKABLE QVariantList romLibrary(bool extension) const;
    Q_INVOKABLE QUrl romFolder() const;

    // Snapshots (kept in memory, the latest one comes last)
    QVariantList snapshots() const;
    Q_INVOKABLE bool takeSnapshot();
    Q_INVOKABLE bool restoreSnapshot(int index = -1);
    Q_INVOKABLE void deleteSnapshot(int index);
    Q_INVOKABLE void loadSnapshot(const QUrl &url);
    Q_INVOKABLE void saveSnapshot(const QUrl &url);

    // Workspaces
    Q_INVOKABLE void openWorkspace(const QUrl &url);
    Q_INVOKABLE void saveWorkspace(const QUrl &url);

    // Scripts
    Q_INVOKABLE void runScript(const QUrl &url);

    // Pictures. The emulator texture is returned with 'lines' rows per Amiga line
    QImage texture(int lines) const;

    // The part of the texture to show in a screenshot (in normalized coordinates)
    QRectF cutout(int type) const;
    bool saveTexture(const QString &path);

    // Configuring the machine. Options are addressed by name, e.g., "MON.ZOOM"
    Q_INVOKABLE qint64 option(const QString &key, int id = -1) const;
    Q_INVOKABLE bool setOption(const QString &key, qint64 value, int id = -1);
    Q_INVOKABLE QVariantList choices(const QString &key) const;

    // Managing all options on a page of the settings window
    Q_INVOKABLE void savePage(const QString &page);
    Q_INVOKABLE void revertPage(const QString &page, const QString &preset = {});
    Q_INVOKABLE QStringList presets(const QString &page) const;

    // Presets for the entire machine. Kinds: "model", "monitor", "profile"
    Q_INVOKABLE void applyPreset(const QString &kind, const QString &name);
    Q_INVOKABLE QVariantMap summary() const;

    // Deletes all saved settings
    Q_INVOKABLE void factoryReset();

    // MIDI devices. Index -1 means that nothing is connected
    Q_INVOKABLE QStringList midiDevices(bool output) const;
    Q_INVOKABLE int midiDevice(bool output) const;
    Q_INVOKABLE void setMidiDevice(bool output, int index);

    /* Game devices: -1 = none, 0 = mouse, 1 and 2 = keysets, 3 to 6 = gamepads,
     * 7 and above = a certain mouse (see class Mice)
     */
    int gameDevice1() const { return gameDevices[0]; }
    int gameDevice2() const { return gameDevices[1]; }
    void setGameDevice1(int device) { setGameDevice(0, device); }
    void setGameDevice2(int device) { setGameDevice(1, device); }

    // Inspecting the machine
    //
    // The core keeps a copy of the state of some components (a bit mask), so that
    // they can be shown without stopping the machine. A mask of zero ends this.
    void inspect(const QObject *inspector, quint64 mask);
    QString serialInput() const { return serialText[0]; }
    QString serialOutput() const { return serialText[1]; }

    // Input events
    void hostKey(int key, bool down);       // Takes a Linux key code
    Q_INVOKABLE void resetKeyboard();
    void press(int keyCode);
    void release(int keyCode);
    void releaseAllKeys();
    void releaseMice();

    // Virtual keyboard
    Q_INVOKABLE void tapKey(int keyCode);       // Releases all keys shortly after
    Q_INVOKABLE void toggleKey(int keyCode);
    Q_INVOKABLE QVariantList pressedKeys() const;
    Q_INVOKABLE bool hasBootRom() const;        // Indicates an Amiga 1000
    bool moveMouse(qreal dx, qreal dy, int device = 0);
    void mouseButton(Qt::MouseButton button, bool down, int device = 0);

    // Types a text on the Amiga's keyboard. Returns the number of typed characters
    Q_INVOKABLE int autoType(const QString &text);

Q_SIGNALS:

    void stateChanged();
    void romChanged();
    void powerLedChanged();
    void drivesChanged();
    void textureRectChanged();
    void metricsChanged();
    void optionsChanged();
    void serversChanged();
    void gameDevicesChanged();
    void snapshotsChanged();
    void workspaceChanged();
    void flash(bool restored);              // A snapshot has been taken or restored
    void keyboardChanged();
    void consoleChanged();
    void debugEvent(int type, qint64 value);    // A message of interest for the inspectors
    void consoleRequested(bool open);       // RetroShell wants to be shown or hidden
    void shaken();
    void quitRequested();
    void failed(const QString &title, const QString &details);

    // Emitted on the emulator thread
    void messageReceived(const CoreMessage &msg);

private:

    struct { QElapsedTimer clock; double activity = 0; } cias[2];

    void step(void (vamiga::VAmiga::*command)());

    void startUp();
    void configureFrames();
    void updateDrivesSoon();
    QVariantList floppyInfo() const;
    QVariantList hardDriveInfo() const;
    void process(const CoreMessage &msg);
    void updateTextureRect(bool animated = false);
    void updateMetrics();
    void updateInspection(bool force = false);
    void readSerialPort(int direction);
    void saveRoms();
    void exchangeRom(const std::function<void()> &fn);
    void restarting(const QString &title, const std::function<void()> &fn);
    void appendSnapshot(std::shared_ptr<vamiga::Snapshot> snapshot);
    void setGameDevice(int port, int device);
    void triggerDevice(int device, int action);
    void releaseKeyset(int port);
    void playSound(const CoreMessage &msg);
    void diskInserted(int nr);
    QStringList describeModel(QSet<int> &warnings) const;
    QString cardProblem() const;
    QString z3RamName() const;
    QString z3RamProblem() const;
    QStringList describeMonitor() const;
    QStringList describeProfile() const;
    QString currentPreset(const QString &kind) const;
    bool attempt(const QString &title, const std::function<void()> &fn);

    std::shared_ptr<vamiga::VAmiga> emu;
    std::unique_ptr<AudioOutput> audio;
    std::shared_ptr<FrameSource> frames;
    double refreshRate = 0;
    QVariantList driveStatus, hardDriveStatus;
    QTimer driveTimer;
    QTimer metricsTimer;
    QElapsedTimer metricsClock;
    qint64 lastFrame = 0;
    qint64 lastClock = 0;
    double emulatedFps = 0;
    double megahertz = 0;

    qreal powerLed = 0;
    int underflows = 0;
    bool muted = false;
    bool pausedInBackground = false;
    QString infoText;
    QString workspace, pendingWorkspace;
    std::array<QString, 4> pendingDisks;    // Files that are about to be inserted
    std::array<QString, 4> pendingNames, diskNames;

    QHash<const QObject *, quint64> inspections;
    quint64 inspectionMask = 0;
    std::array<QString, 2> serialText;      // Received and sent characters

    std::array<int, 2> gameDevices { 0, -1 };

    // The selected MIDI devices (in, out). "-" means none
    std::array<QString, 2> midiNames;
    qint64 serialDevice = 0;
    void connectMidi();

    // Host keys that act as an Amiga key, and Amiga keys waiting for another key
    QHash<int, int> actingKeys;
    QSet<int> waitingKeys, heldModifiers;
    bool handleAmigaKeys(int key, bool down);
    QSet<int> pulled;                       // Keyset actions in effect
    qint64 savedWarpMode = -1;              // Set while Caps Lock controls warping

    struct StoredSnapshot { std::shared_ptr<vamiga::Snapshot> data; int id; };
    std::vector<StoredSnapshot> storedSnapshots;

    // Texture cutout in normalized coordinates, and the largest possible one
    QRectF textureRect, largestRect;

    // Moves the cutout if the X-ray overlay is switched on or off
    QVariantAnimation zoomAnimation;
    QSize displaySize;

    // Area used by the running software, in texels (for auto-centering)
    QRectF viewport;
};
