// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#include "Machine.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QScreen>
#include <QStandardPaths>
#include "VAmiga.h"
#include "Option.h"
#include "AudioOutput.h"
#include "FrameSource.h"
#include "GamePads.h"
#include "HostLayout.h"
#include "Mice.h"
#include "KeyMap.h"
#include "MachineSupport.h"
#include "Preferences.h"
#include "Snapshot.h"
#include <linux/input-event-codes.h>
#include <sstream>
#include <algorithm>

using namespace vamiga;

std::optional<Opt>
findOption(const QString &key)
{
    static const auto map = [] {
        QHash<QString, Opt> result;
        for (long i = OptEnum::minVal; i <= OptEnum::maxVal; i++) {
            result.insert(QString::fromLatin1(OptEnum::fullKey(Opt(i))), Opt(i));
        }
        return result;
    }();

    if (const auto it = map.find(key); it != map.end()) return *it;
    qWarning("Unknown option: %s", qPrintable(key));
    return {};
}

// Called on the emulator thread
static void
receive(const void *listener, Message msg, std::exception_ptr exception)
{
    auto *machine = const_cast<Machine *>(static_cast<const Machine *>(listener));

    // Give the emulator thread a name (for profilers and the benchmark)
    static thread_local const int named = pthread_setname_np(pthread_self(), "emulator");
    (void)named;

    // Programs may switch between the drives many times per frame. This is of no interest
    if (msg.type == Msg::DRIVE_SELECT) return;

    CoreMessage copy;
    copy.type = long(msg.type);

    switch (msg.type) {

        case Msg::SNAPSHOT_TAKEN:

            // The receiver owns the snapshot
            copy.snapshot.reset(static_cast<Snapshot *>(msg.snapshot.snapshot));
            break;

        case Msg::VIEWPORT:

            copy.payload = { msg.viewport.hstrt, msg.viewport.vstrt, msg.viewport.hstop, msg.viewport.vstop };
            break;

        case Msg::DRIVE_CONNECT: case Msg::DRIVE_LED: case Msg::DRIVE_MOTOR: case Msg::DRIVE_STEP:
        case Msg::DRIVE_POLL: case Msg::DISK_INSERT: case Msg::DISK_EJECT: case Msg::HDR_STEP:

            copy.payload = { msg.drive.nr, msg.drive.value, msg.drive.volume, msg.drive.pan };
            break;

        case Msg::BREAKPOINT_REACHED: case Msg::WATCHPOINT_REACHED: case Msg::CATCHPOINT_REACHED:
        case Msg::SWTRAP_REACHED:

            copy.value = msg.cpu.pc;
            break;

        default:

            copy.value = msg.value;
            copy.value2 = msg.value2;
    }

    if (exception) {
        try { std::rethrow_exception(exception); }
        catch (const std::exception &e) { copy.error = QString::fromUtf8(e.what()); }
        catch (...) { copy.error = QObject::tr("Unknown error"); }
        if (copy.error.isEmpty()) copy.error = QObject::tr("Unknown error");
    }

    Q_EMIT machine->messageReceived(copy);
}

/* The saved options must be loaded before the emulator is created, because the
 * emulator configures itself with them.
 */
static std::shared_ptr<VAmiga>
makeEmulator()
{
    Preferences::instance();
    return std::make_shared<VAmiga>();
}

Machine::Machine(QObject *parent) : QObject(parent), emu(makeEmulator())
{
    auto &prefs = Preferences::instance();
    gameDevices = { prefs.number("Peripherals.GameDevice1"), prefs.number("Peripherals.GameDevice2") };
    midiNames = { prefs.text("Peripherals.MidiIn"), prefs.text("Peripherals.MidiOut") };
    connect(&GamePads::instance(), &GamePads::action, this, &Machine::triggerDevice);
    connect(&GamePads::instance(), &GamePads::devicesChanged, this, &Machine::gameDevicesChanged);

    connect(this, &Machine::messageReceived, this, &Machine::process, Qt::QueuedConnection);

    updateTextureRect();
    zoomAnimation.setDuration(500);
    connect(&zoomAnimation, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
        textureRect = value.toRectF();
        Q_EMIT textureRectChanged();
    });

    metricsTimer.setInterval(500);
    connect(&metricsTimer, &QTimer::timeout, this, &Machine::updateMetrics);
    metricsTimer.start();

    try {
        emu->launch(this, receive);
    } catch (const std::exception &e) {
        qFatal("The emulator thread could not be started: %s", e.what());
    }

    audio = std::make_unique<AudioOutput>(emu);

    frames = std::make_shared<FrameSource>(emu);
    connect(this, &Machine::optionsChanged, this, &Machine::configureFrames);
    connect(this, &Machine::optionsChanged, this, [this] {
        const auto device = emu->get(Opt::SER_DEVICE);
        if (std::exchange(serialDevice, device) != device) connectMidi();
    });

    // The state of the drives changes quickly. Nobody can read it faster than this
    driveTimer.setSingleShot(true);
    driveTimer.setInterval(40);
    connect(&driveTimer, &QTimer::timeout, this, &Machine::updateDrives);
    updateDrives();

    // Let QML connect to the signals first
    QTimer::singleShot(0, this, &Machine::startUp);
}

Machine::~Machine()
{
    // The audio callback and the message callback must not outlive this object
    audio.reset();
    emu->removeListener();
    emu->halt();
}

void
Machine::startUp()
{
    if (const auto *screen = QGuiApplication::primaryScreen()) {
        setRefreshRate(screen->refreshRate());
    }

    // Install the ROMs of the previous session
    if (QFile::exists(romPath("rom.bin"))) {
        attempt(tr("The Kickstart ROM could not be loaded"), [&] { emu->mem.loadRom(fsPath(romPath("rom.bin"))); });
    }
    if (QFile::exists(romPath("ext.bin"))) {
        attempt(tr("The extension ROM could not be loaded"), [&] { emu->mem.loadExt(fsPath(romPath("ext.bin"))); });
    }
    Q_EMIT romChanged();

    if (hasRom() && !powered()) togglePower();
}

bool
Machine::attempt(const QString &title, const std::function<void()> &fn)
{
    try {
        fn();
        return true;
    } catch (const std::exception &e) {
        Q_EMIT failed(title, QString::fromUtf8(e.what()));
        return false;
    }
}

//
// Querying the state
//

bool Machine::powered() const { return emu->isPoweredOn(); }
bool Machine::running() const { return emu->isRunning(); }
bool Machine::paused() const { return emu->isPaused(); }
bool Machine::warping() const { return emu->isWarping(); }
bool Machine::hasAudio() const { return audio && audio->isOpen(); }
double Machine::cpuLoad() const { return emu->getMetrics().cpuLoad; }

double
Machine::ciaActivity(int nr)
{
    // The core measures the time since the previous call. Hence, all windows must share the result
    auto &cia = cias[nr];
    if (!cia.clock.isValid() || cia.clock.elapsed() >= 70) {
        cia.activity = 1.0 - (nr ? emu->ciaB : emu->ciaA).getMetrics().idlePercentage;
        cia.clock.start();
    }
    return cia.activity;
}

int Machine::resyncs() const { return int(emu->getMetrics().resyncs); }

bool
Machine::hasRom() const
{
    const auto &config = emu->mem.getConfig();
    return config.romSize > 0;
}

QString
Machine::romTitle() const
{
    if (!hasRom()) return {};
    const auto traits = emu->mem.getRomTraits();
    return QString::fromUtf8(traits.title);
}

bool Machine::tracking() const { return emu->isTracking(); }
bool Machine::halted() const { return emu->cpu.getInfo().halt; }
int Machine::speed() const { return int(emu->get(Opt::AMIGA_SPEED_BOOST)); }
int Machine::warpMode() const { return int(emu->get(Opt::AMIGA_WARP_MODE)); }

void
Machine::setSpeed(int percent)
{
    emu->setAsync(Opt::AMIGA_SPEED_BOOST, std::clamp(percent, 50, 200));
}

QVariantList
Machine::servers() const
{
    const auto info = emu->remoteManager.getInfo();
    const SrvState states[] = { info.rshInfo.state, info.rpcInfo.state, info.gdbInfo.state, info.promInfo.state, info.serInfo.state };

    QVariantList result;
    for (const auto state : states) result.append(int(state));
    return result;
}

QString
Machine::stateDescription() const
{
    std::stringstream ss;
    emu->suspend();
    emu->amiga.dump(Category::Trace, ss);
    emu->resume();
    return QString::fromStdString(ss.str());
}

QVariantMap
Machine::activity(int type, double gpuFps) const
{
    const double acceleration = double(std::max<i64>(1, emu->get(Opt::CPU_OVERCLOCKING)));
    const double fill = emu->audioPort.getMetrics().fillLevel;

    switch (type) {
        case 0: return { { "text", QString("%1 MHz").arg(megahertz * acceleration, 0, 'f', 2) }, { "level", megahertz / 14.0 } };
        case 1: return { { "text", QString("%1 Hz").arg(qRound(emulatedFps)) }, { "level", emulatedFps / 120.0 } };
        case 2: return { { "text", QString("%1% CPU").arg(qRound(100 * cpuLoad())) }, { "level", cpuLoad() }, { "load", true } };
        case 3: return { { "text", QString("%1 FPS").arg(qRound(gpuFps)) }, { "level", gpuFps / 120.0 } };
        default: return { { "text", QString("Fill level %1%").arg(qRound(100 * fill)) }, { "level", fill } };
    }
}

/* Counts the emulated frames. The core's own counter is of no use here, because
 * it measures how often the emulator thread wakes up.
 */
void
Machine::updateMetrics()
{
    isize nr = 0;
    bool lof, prevlof;
    emu->videoPort.lockTexture();
    emu->videoPort.getTexture(&nr, &lof, &prevlof);
    emu->videoPort.unlockTexture();

    if (metricsClock.isValid() && metricsClock.elapsed() > 0) {
        const double current = 1000.0 * double(nr - lastFrame) / double(metricsClock.elapsed());
        emulatedFps = running() ? std::max(0.0, 0.5 * emulatedFps + 0.5 * current) : 0.0;

        // The clock counts CPU cycles (7.09 million per second in PAL mode)
        const auto clock = emu->cpu.getInfo().clock;
        const double mhz = double(clock - lastClock) / 1000.0 / double(metricsClock.elapsed());
        megahertz = running() ? std::max(0.0, 0.5 * megahertz + 0.5 * mhz) : 0.0;
        lastClock = clock;
    }
    metricsClock.start();
    lastFrame = nr;
    updateDrives();
    Q_EMIT metricsChanged();
}

//
// Controlling the machine
//

void
Machine::togglePower()
{
    if (powered()) {
        attempt(tr("The machine could not be switched off"), [&] { emu->powerOff(); });
    } else {
        attempt(tr("The machine could not be started"), [&] {
            emu->checkReady();
            emu->powerOn();
            emu->run();
        });
    }
    Q_EMIT stateChanged();
}

void
Machine::toggleRun()
{
    attempt(tr("The machine could not be started"), [&] {
        if (running()) emu->pause(); else emu->run();
    });
    Q_EMIT stateChanged();
}

void
Machine::toggleWarp()
{
    Warp next;
    switch (Warp(emu->get(Opt::AMIGA_WARP_MODE))) {
        case Warp::AUTO:  next = Warp::NEVER; break;
        case Warp::NEVER: next = Warp::ALWAYS; break;
        default:          next = Warp::AUTO; break;
    }
    emu->set(Opt::AMIGA_WARP_MODE, i64(next));
    Q_EMIT optionsChanged();
    Q_EMIT stateChanged();
}

void
Machine::powerOff()
{
    if (powered()) togglePower();
}

void
Machine::step(void (VAmiga::*command)())
{
    // Holding down a key is faster than some steps. These are ignored
    if (!powered() || running()) return;
    try { (emu.get()->*command)(); } catch (const CoreError &) { }
}
void Machine::stepInto() { step(&VAmiga::stepInto); }
void Machine::stepOver() { step(&VAmiga::stepOver); }
void Machine::finishLine() { step(&VAmiga::finishLine); }
void Machine::finishFrame() { step(&VAmiga::finishFrame); }

void
Machine::setActive(bool active)
{
    if (!active && running() && Preferences::instance().flag("General.PauseInBackground")) {
        pausedInBackground = true;
        toggleRun();
    } else if (active && pausedInBackground) {
        pausedInBackground = false;
        if (powered() && !running()) toggleRun();
    }
}

void
Machine::setRefreshRate(qreal hz)
{
    if (hz <= 0) return;
    refreshRate = hz;
    emu->setAsync(Opt::HOST_REFRESH_RATE, qRound(hz));
    configureFrames();
}

void
Machine::configureFrames()
{
    const double native = emu->get(Opt::AMIGA_VIDEO_FORMAT) == i64(TV::PAL) ? 50 : 60;
    frames->configure(emu->get(Opt::AMIGA_VSYNC) != 0, int(emu->get(Opt::AMIGA_RUN_AHEAD)),
                      native * speed() / 100.0, refreshRate);
}

void
Machine::updateDrives()
{
    driveTimer.stop();

    // All controls share this information, so it is worth to check for changes
    auto floppies = floppyInfo(), disks = hardDriveInfo();
    if (floppies == driveStatus && disks == hardDriveStatus) return;
    driveStatus = std::move(floppies);
    hardDriveStatus = std::move(disks);
    Q_EMIT drivesChanged();
}

void
Machine::setDisplaySize(QSize pixels)
{
    if (displaySize == pixels) return;
    displaySize = pixels;
    emu->setAsync(Opt::HOST_FRAMEBUF_WIDTH, pixels.width());
    emu->setAsync(Opt::HOST_FRAMEBUF_HEIGHT, pixels.height());
}

void
Machine::updateDrivesSoon()
{
    if (!driveTimer.isActive()) driveTimer.start();
}

void
Machine::reset()
{
    attempt(tr("The machine could not be reset"), [&] {
        emu->hardReset();
        emu->run();
    });
    Q_EMIT stateChanged();
}

//
// Configuring the machine
//

qint64
Machine::option(const QString &key, int id) const
{
    const auto opt = findOption(key);
    if (!opt) return 0;

    try {
        return id < 0 ? emu->get(*opt) : emu->get(*opt, id);
    } catch (const std::exception &e) {
        qWarning("%s: %s", qPrintable(key), e.what());
        return 0;
    }
}

bool
Machine::setOption(const QString &key, qint64 value, int id)
{
    const auto opt = findOption(key);
    if (!opt) return false;

    const bool ok = attempt(tr("The setting could not be changed"), [&] {
        if (id < 0) emu->set(*opt, value); else emu->set(*opt, value, id);
    });
    Q_EMIT optionsChanged();
    return ok;
}

QVariantList
Machine::choices(const QString &key) const
{
    QVariantList result;
    if (const auto opt = findOption(key)) {
        for (const auto &[name, value] : OptionParser::pairs(*opt)) {
            result.append(QVariantMap { { "text", QString::fromStdString(name) }, { "value", qint64(value) } });
        }
    }
    return result;
}

//
// Inspecting the machine
//

void
Machine::inspect(const QObject *inspector, quint64 mask)
{
    if (mask) inspections[inspector] = mask; else inspections.remove(inspector);
    updateInspection();
}

void
Machine::updateInspection(bool force)
{
    quint64 mask = 0;
    for (const auto value : std::as_const(inspections)) mask |= value;
    if (mask == inspectionMask && !force) return;

    // Like in the macOS app, all instructions are recorded while an inspector is open
    constexpr auto cpu = 1ULL << long(Class::CPU);
    if ((mask ^ inspectionMask) & cpu) {
        if (mask & cpu) emu->trackOnAsync(0); else emu->trackOffAsync(0);
    }
    inspectionMask = mask;
    emu->amiga.setAutoInspectionMaskAsync(mask);
}

void
Machine::readSerialPort(int direction)
{
    auto &text = serialText[size_t(direction)];
    const auto read = [&] {
        return direction ? emu->serialPort.readOutgoingPrintableByte() : emu->serialPort.readIncomingPrintableByte();
    };
    for (int c = read(); c != -1; c = read()) text += QLatin1Char(char(c));
    if (text.size() > 8192) text = "...\n" + text.last(8000);
}

//
// Input events
//

void Machine::press(int keyCode) { emu->keyboard.press(KeyCode(keyCode)); }
void Machine::release(int keyCode) { emu->keyboard.release(KeyCode(keyCode)); }
void Machine::resetKeyboard() { emu->keyboard.releaseAll(); }

void
Machine::setGameDevice(int port, int device)
{
    auto &current = gameDevices[size_t(port)];
    if (current == device) return;

    releaseKeyset(port);
    current = device;

    // A device can only be connected to one port
    auto &other = gameDevices[size_t(1 - port)];
    if (device >= 0 && other == device) {
        releaseKeyset(1 - port);
        other = -1;
    }
    Q_EMIT gameDevicesChanged();
}

// Passes an action on to the port the device is connected to
void
Machine::triggerDevice(int device, int action)
{
    for (int port = 0; port < 2; port++) {

        if (gameDevices[size_t(port)] != device) continue;
        auto &control = port ? emu->controlPort2 : emu->controlPort1;
        if (device == 0 || Mice::isMouse(device)) {
            control.mouse.trigger(GamePadAction(action));
        } else {
            control.joystick.trigger(GamePadAction(action));
        }
    }
}

void
Machine::releaseKeyset(int port)
{
    const int device = gameDevices[size_t(port)];
    if (device < 0) return;

    if (device == 0 || Mice::isMouse(device)) {
        for (const auto a : { GamePadAction::RELEASE_LEFT, GamePadAction::RELEASE_MIDDLE, GamePadAction::RELEASE_RIGHT }) {
            triggerDevice(device, int(a));
        }
    } else {
        triggerDevice(device, int(GamePadAction::RELEASE_XY));
        triggerDevice(device, int(GamePadAction::RELEASE_FIRE));
    }
    if (device < 3) pulled.removeIf([=](int entry) { return entry / 100 == device; });
}

void
Machine::releaseAllKeys()
{
    emu->keyboard.releaseAll();
    actingKeys.clear();
    waitingKeys.clear();
    heldModifiers.clear();
    for (int port = 0; port < 2; port++) if (gameDevices[size_t(port)] < 3) releaseKeyset(port);
}

void
Machine::releaseMice()
{
    for (int port = 0; port < 2; port++) if (Mice::isMouse(gameDevices[size_t(port)])) releaseKeyset(port);
}

void
Machine::hostKey(int key, bool down)
{
    const auto &prefs = Preferences::instance();

    if (key == KEY_CAPSLOCK && prefs.flag("Controls.CapsLockWarp")) {

        if (!down) return;
        if (savedWarpMode < 0) {
            savedWarpMode = warpMode();
            emu->setAsync(Opt::AMIGA_WARP_MODE, i64(Warp::ALWAYS));
        } else {
            emu->setAsync(Opt::AMIGA_WARP_MODE, savedWarpMode);
            savedWarpMode = -1;
        }
        return;
    }

    // Check if the key belongs to an emulated mouse or joystick
    for (const int device : gameDevices) {

        if (device < 0 || device > 2) continue;
        const int action = prefs.keysetAction(device, key);
        if (action < 0) continue;

        const int id = 100 * device;
        const auto isDown = [&](GamePadAction a) { return pulled.contains(id + int(a)); };
        if (down) pulled.insert(id + action); else pulled.remove(id + action);

        GamePadAction result = GamePadAction(action);
        if (!down) {

            // If the opposite key is still down, it takes over
            switch (result) {
                case GamePadAction::PULL_UP:
                    result = isDown(GamePadAction::PULL_DOWN) ? GamePadAction::PULL_DOWN : GamePadAction::RELEASE_Y; break;
                case GamePadAction::PULL_DOWN:
                    result = isDown(GamePadAction::PULL_UP) ? GamePadAction::PULL_UP : GamePadAction::RELEASE_Y; break;
                case GamePadAction::PULL_LEFT:
                    result = isDown(GamePadAction::PULL_RIGHT) ? GamePadAction::PULL_RIGHT : GamePadAction::RELEASE_X; break;
                case GamePadAction::PULL_RIGHT:
                    result = isDown(GamePadAction::PULL_LEFT) ? GamePadAction::PULL_LEFT : GamePadAction::RELEASE_X; break;
                case GamePadAction::PRESS_FIRE:   result = GamePadAction::RELEASE_FIRE; break;
                case GamePadAction::PRESS_FIRE2:  result = GamePadAction::RELEASE_FIRE2; break;
                case GamePadAction::PRESS_FIRE3:  result = GamePadAction::RELEASE_FIRE3; break;
                case GamePadAction::PRESS_LEFT:   result = GamePadAction::RELEASE_LEFT; break;
                case GamePadAction::PRESS_MIDDLE: result = GamePadAction::RELEASE_MIDDLE; break;
                case GamePadAction::PRESS_RIGHT:  result = GamePadAction::RELEASE_RIGHT; break;
                default: break;
            }
        }
        triggerDevice(device, int(result));
        if (prefs.flag("Controls.DisconnectKeys")) return;
    }

    if (handleAmigaKeys(key, down)) return;

    if (const int code = amigaKeyCode(quint32(key) + 8); code >= 0) {

        if (down) press(code); else release(code);

        /* Once another key has been typed, the Amiga keys go up again. The core's own
         * delay is of no use here, as it lets go of all other keys, too.
         */
        const bool modifier = code >= 0x60 && code <= 0x67;
        if (down && !modifier) {
            for (const int waiting : std::exchange(waitingKeys, {})) {
                QTimer::singleShot(50, this, [this, waiting] {
                    if (!waitingKeys.contains(waiting) && !actingKeys.values().contains(waiting)) release(waiting);
                });
            }
        }
    }
}

// Lets certain keys act as the Amiga keys. Returns true if the key has been handled
bool
Machine::handleAmigaKeys(int key, bool down)
{
    const auto &prefs = Preferences::instance();
    const int mode = prefs.number("Controls.AmigaKeys");
    const bool lock = prefs.flag("Controls.AmigaKeysLock");
    const bool super = key == KEY_LEFTMETA || key == KEY_RIGHTMETA;
    const bool alt = key == KEY_LEFTALT || key == KEY_RIGHTALT;

    if (!down) {

        heldModifiers.remove(key);
        if (!actingKeys.contains(key)) return super;
        const int code = actingKeys.take(key);
        if (!waitingKeys.contains(code) && !actingKeys.values().contains(code)) release(code);
        return true;
    }

    const auto held = [this](int left, int right) {
        return heldModifiers.contains(right) ? right : heldModifiers.contains(left) ? left : 0;
    };
    int code = amigaKeyCode(quint32(key) + 8);
    if (super || alt) {

        heldModifiers.insert(key);
        if (mode == 2) return super;
        if (mode == 0 && alt) return false;
        if (mode == 1) {

            // The Alt key decides about the side
            const int other = super ? held(KEY_LEFTALT, KEY_RIGHTALT) : held(KEY_LEFTMETA, KEY_RIGHTMETA);
            if (!other) return super;
            if (super) release(amigaKeyCode(quint32(other) + 8));
            code = (super ? other : key) == KEY_LEFTALT ? 0x66 : 0x67;
        }
    }
    if (code != 0x66 && code != 0x67) return false;

    actingKeys[key] = code;
    if (!lock) {
        press(code);
    } else if (waitingKeys.remove(code)) {
        release(code);
        actingKeys.remove(key);
    } else {
        waitingKeys.insert(code);
        press(code);
    }
    return true;
}

int
Machine::autoType(const QString &text)
{
    if (!running()) return 0;

    constexpr int maxLength = 256;
    constexpr int shiftKey = 0x60;
    constexpr double step = 0.02;

    auto characters = QString(text).replace("\r\n", "\n").replace('\r', '\n').toUcs4();
    if (characters.size() > maxLength) {
        characters.resize(maxLength);
        for (int i = 0; i < 3; i++) characters.append(U'.');
    }

    // Let go of the keys that have triggered this function
    releaseAllKeys();

    double delay = step;
    bool shifted = false;
    int count = 0;
    const auto setShift = [&](bool value) {
        if (shifted == value) return;
        if (value) emu->keyboard.press(shiftKey, delay); else emu->keyboard.release(shiftKey, delay);
        delay += step;
        shifted = value;
    };
    for (const char32_t c : std::as_const(characters)) {

        const auto key = HostLayout::instance().find(c);
        if (!key) continue;
        const auto code = KeyCode(amigaKeyCode(key->scanCode));
        setShift(key->shift);
        emu->keyboard.press(code, delay);
        emu->keyboard.release(code, delay + step);
        delay += 2 * step;
        count++;
    }
    setShift(false);
    return count;
}

bool
Machine::moveMouse(qreal dx, qreal dy, int device)
{
    if (device && gameDevices[0] != device && gameDevices[1] != device) return false;

    // Each mouse has its own shake detector
    auto &port = gameDevices[1] == device ? emu->controlPort2 : emu->controlPort1;
    const bool shaken = port.mouse.detectShakeDxDy(dx, dy);
    if (gameDevices[0] == device) emu->controlPort1.mouse.setDxDy(dx, dy);
    if (gameDevices[1] == device) emu->controlPort2.mouse.setDxDy(dx, dy);
    return shaken;
}

void
Machine::mouseButton(Qt::MouseButton button, bool down, int device)
{
    switch (button) {
        case Qt::LeftButton:
            triggerDevice(device, int(down ? GamePadAction::PRESS_LEFT : GamePadAction::RELEASE_LEFT)); break;
        case Qt::RightButton:
            triggerDevice(device, int(down ? GamePadAction::PRESS_RIGHT : GamePadAction::RELEASE_RIGHT)); break;
        case Qt::MiddleButton:
            triggerDevice(device, int(down ? GamePadAction::PRESS_MIDDLE : GamePadAction::RELEASE_MIDDLE)); break;
        default: break;
    }
}

//
// Processing messages
//

void
Machine::playSound(const CoreMessage &msg)
{
    Sound sound = Sound::STEP;
    if (Msg(msg.type) == Msg::DISK_INSERT) sound = Sound::INSERT;
    if (Msg(msg.type) == Msg::DISK_EJECT) sound = Sound::EJECT;
    if (Msg(msg.type) == Msg::HDR_STEP) sound = Sound::MOVE;
    if (audio) audio->play(sound, msg.payload[2], msg.payload[3]);
}

void
Machine::process(const CoreMessage &msg)
{
    const auto info = [&](const QString &text) { infoText = text; Q_EMIT stateChanged(); };

    switch (Msg(msg.type)) {

        case Msg::RESET:

            // The core stops listening to MIDI devices
            connectMidi();
            [[fallthrough]];

        case Msg::POWER: case Msg::RUN: case Msg::STEP:
            infoText.clear();
            Q_EMIT stateChanged();
            break;

        case Msg::PAUSE: case Msg::WARP: case Msg::TRACK: case Msg::CPU_HALT:
            Q_EMIT stateChanged();
            break;

        case Msg::MUTE:
            muted = msg.value != 0;
            Q_EMIT stateChanged();
            break;

        case Msg::SHUTDOWN: case Msg::ABORT:
            Q_EMIT quitRequested();
            break;

        case Msg::BREAKPOINT_REACHED: info(tr("Breakpoint reached")); break;
        case Msg::WATCHPOINT_REACHED: info(tr("Watchpoint reached")); break;
        case Msg::CATCHPOINT_REACHED: info(tr("Exception vector caught")); break;
        case Msg::SWTRAP_REACHED:     info(tr("Software trap reached")); break;
        case Msg::COPPERBP_REACHED:   info(tr("Copper breakpoint reached")); break;
        case Msg::COPPERWP_REACHED:   info(tr("Copper watchpoint reached")); break;
        case Msg::BEAMTRAP_REACHED:   info(tr("Beamtrap reached")); break;
        case Msg::EOL_REACHED:        info(tr("End of line reached")); break;
        case Msg::EOF_REACHED:        info(tr("End of frame reached")); break;

        case Msg::POWER_LED_ON:  powerLed = 1.0; Q_EMIT powerLedChanged(); break;
        case Msg::POWER_LED_DIM: powerLed = 0.5; Q_EMIT powerLedChanged(); break;
        case Msg::POWER_LED_OFF: powerLed = 0.0; Q_EMIT powerLedChanged(); break;

        case Msg::AUDBUF_UNDERFLOW:
            if (running() && !warping()) underflows++;
            break;

        case Msg::VIEWPORT:
            viewport = QRectF(QPointF(msg.payload[0], msg.payload[1]), QPointF(msg.payload[2], msg.payload[3]));
            updateTextureRect();
            break;

        case Msg::VIDEO_FORMAT: case Msg::MON_SETTING: case Msg::XRAY:
            updateTextureRect(Msg(msg.type) == Msg::XRAY);
            Q_EMIT optionsChanged();
            break;

        case Msg::CONFIG:
            if (!msg.error.isEmpty()) Q_EMIT failed(tr("The setting could not be changed"), msg.error);
            Q_EMIT optionsChanged();
            break;

        case Msg::DISK_INSERT:
            if (msg.error.isEmpty()) {
                playSound(msg);
                diskInserted(std::clamp(msg.payload[0], 0, 3));
            } else {
                pendingDisks[size_t(std::clamp(msg.payload[0], 0, 3))].clear();
                Q_EMIT failed(tr("The disk could not be inserted"), msg.error);
            }
            updateDrives();
            break;

        case Msg::DISK_EJECT: case Msg::DRIVE_STEP: case Msg::DRIVE_POLL: case Msg::HDR_STEP:
            playSound(msg);
            updateDrivesSoon();
            break;

        case Msg::DRIVE_CONNECT: case Msg::HDC_CONNECT:
            updateDrivesSoon();
            Q_EMIT optionsChanged();
            break;

        case Msg::DRIVE_READ: case Msg::DRIVE_WRITE: case Msg::DRIVE_LED: case Msg::DRIVE_MOTOR:
        case Msg::DISK_PROTECTED: case Msg::HDC_STATE: case Msg::HDR_ATTACH: case Msg::HDR_DETACH:
        case Msg::HDR_IDLE: case Msg::HDR_READ: case Msg::HDR_WRITE:
            updateDrivesSoon();
            break;

        case Msg::ROM_LOADED:
            Q_EMIT romChanged();
            break;

        case Msg::CTRL_AMIGA_AMIGA:
            reset();
            break;

        case Msg::SNAPSHOT_TAKEN:
            appendSnapshot(msg.snapshot);
            break;

        case Msg::SNAPSHOT_RESTORED:
            if (!msg.error.isEmpty()) {
                Q_EMIT failed(tr("The snapshot could not be restored"), msg.error);
                break;
            }
            connectMidi();
            updateTextureRect();
            updateInspection(inspectionMask != 0);
            Q_EMIT flash(true);
            updateDrives();
            Q_EMIT optionsChanged();
            Q_EMIT stateChanged();
            break;

        case Msg::SNAPSHOT_SAVED:
            if (!msg.error.isEmpty()) Q_EMIT failed(tr("The snapshot could not be saved"), msg.error);
            break;

        case Msg::WORKSPACE_SAVED:
            if (msg.error.isEmpty()) {
                workspace = pendingWorkspace;
                Preferences::instance().addRecent("workspace", workspace);
                Q_EMIT workspaceChanged();
            } else {
                Q_EMIT failed(tr("The workspace could not be saved"), msg.error);
            }
            break;

        case Msg::WORKSPACE_LOADED:
            updateTextureRect();
            updateInspection(inspectionMask != 0);
            Q_EMIT romChanged();
            updateDrives();
            Q_EMIT optionsChanged();
            Q_EMIT stateChanged();
            break;

        case Msg::KB_PRESS: case Msg::KB_RELEASE: case Msg::KB_LOCK: case Msg::KB_UNLOCK:
            Q_EMIT keyboardChanged();
            break;

        // There are other shells for remote connections (value != 0)
        case Msg::RSH_UPDATE: case Msg::RSH_WAIT: case Msg::RSH_ERROR: case Msg::RSH_SWITCH:
            if (msg.value == 0) Q_EMIT consoleChanged();
            break;

        case Msg::RSH_CLOSE:
            if (msg.value == 0) Q_EMIT consoleRequested(false);
            break;

        case Msg::SER_IN:  readSerialPort(0); break;
        case Msg::SER_OUT: readSerialPort(1); break;

        case Msg::SHAKING:
            Q_EMIT shaken();
            break;

        case Msg::SRV_STATE:
            Q_EMIT serversChanged();
            break;

        default:
            break;
    }
    Q_EMIT debugEvent(int(msg.type), msg.value);
}

//
// Virtual keyboard
//

void
Machine::tapKey(int keyCode)
{
    press(keyCode);

    // This also releases the keys that have been held down with toggleKey()
    QTimer::singleShot(100, this, &Machine::resetKeyboard);
}

void
Machine::toggleKey(int keyCode)
{
    if (keyCode >= 0 && keyCode < 0x80) emu->keyboard.toggle(KeyCode(keyCode));
}

QVariantList
Machine::pressedKeys() const
{
    QVariantList result;
    for (int i = 0; i < 0x80; i++) if (emu->keyboard.isPressed(KeyCode(i))) result.append(i);
    return result;
}

bool
Machine::hasBootRom() const
{
    return emu->mem.getInfo().hasBootRom;
}

/* Determines the visible part of the emulator texture from the zoom and center
 * options. This mirrors TextureRect.swift of the macOS app.
 */
void
Machine::updateTextureRect(bool animated)
{
    const qreal texW = Tex::width, texH = Tex::height;
    QRectF rect;
    const auto normalized = [&](const QRectF &r) {
        return QRectF(r.x() / texW, r.y() / texH, r.width() / texW, r.height() / texH);
    };

    if (emu->get(Opt::XRAY_MODE) != i64(XRayMode::NONE)) {

        rect = QRectF(0, 0, 8 * HPOS_CNT, VPOS_CNT);

    } else {

        const bool pal = emu->get(Opt::AMIGA_VIDEO_FORMAT) == i64(TV::PAL);
        const qreal x1 = 8 * HBLANK_CNT;
        const qreal x2 = 8 * PAL::HPOS_CNT;
        const qreal y1 = qreal(pal ? PAL::VBLANK_CNT : NTSC::VBLANK_CNT);
        const qreal y2 = qreal(pal ? PAL::VPOS_CNT : NTSC::VPOS_CNT);
        const QRectF largest(x1, y1, x2 - x1, y2 - y1 - 1);
        largestRect = normalized(largest);

        qreal hZoom = qreal(emu->get(Opt::MON_HZOOM)) / 1000.0;
        qreal vZoom = qreal(emu->get(Opt::MON_VZOOM)) / 1000.0;

        switch (Zoom(emu->get(Opt::MON_ZOOM))) {
            case Zoom::NARROW:  hZoom = 1.0;   vZoom = 0.27;  break;
            case Zoom::WIDE:    hZoom = 0.747; vZoom = 0.032; break;
            case Zoom::EXTREME: hZoom = 0.0;   vZoom = 0.0;   break;
            default: break;
        }
        const qreal w = (1.0 - 0.2 * hZoom) * largest.width();
        const qreal h = (1.0 - 0.2 * vZoom) * largest.height();
        qreal x, y;

        if (Center(emu->get(Opt::MON_CENTER)) == Center::AUTO) {

            // Compensate the texture shift and crop to the visible area
            QRectF used = viewport.translated(-8.0 * HBLANK_MIN, 0).intersected(largest);
            if (used.isEmpty()) used = largest;
            x = std::clamp(used.center().x() - 0.5 * w, largest.left(), largest.right() - w);
            y = std::clamp(used.center().y() - 0.5 * h, largest.top(), largest.bottom() - h);

        } else {

            x = largest.left() + qreal(emu->get(Opt::MON_HCENTER)) / 1000.0 * (largest.width() - w);
            y = largest.top() + qreal(emu->get(Opt::MON_VCENTER)) / 1000.0 * (largest.height() - h);
        }
        rect = QRectF(x, y, w, h);
    }

    rect = normalized(rect);
    const bool moving = zoomAnimation.state() == QAbstractAnimation::Running;
    if (rect == (moving ? zoomAnimation.endValue().toRectF() : textureRect)) return;

    zoomAnimation.stop();
    if (animated) {
        zoomAnimation.setStartValue(textureRect);
        zoomAnimation.setEndValue(rect);
        zoomAnimation.start();
    } else {
        textureRect = rect;
        Q_EMIT textureRectChanged();
    }
}

QRectF
Machine::cutout(int type) const
{
    switch (type) {

        case 1: return largestRect;

        case 2: {
            double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
            emu->videoPort.findInnerAreaNormalized(x1, x2, y1, y2);
            return x2 > x1 && y2 > y1 ? QRectF(x1, y1, x2 - x1, y2 - y1) : largestRect;
        }
        default: return textureRect;
    }
}
