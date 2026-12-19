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
#include <algorithm>

using namespace vamiga;

static std::filesystem::path
fsPath(const QString &path)
{
    return std::filesystem::path(path.toStdU16String());
}

static QString
romPath(const QString &name)
{
    const QDir dir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/Roms");
    dir.mkpath(".");
    return dir.filePath(name);
}

static std::optional<Opt>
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

    CoreMessage copy;
    copy.type = long(msg.type);

    switch (msg.type) {

        case Msg::SNAPSHOT_TAKEN:

            // The receiver owns the snapshot
            delete static_cast<Snapshot *>(msg.snapshot.snapshot);
            return;

        case Msg::VIEWPORT:

            copy.payload = { msg.viewport.hstrt, msg.viewport.vstrt, msg.viewport.hstop, msg.viewport.vstop };
            break;

        case Msg::DRIVE_CONNECT: case Msg::DRIVE_LED: case Msg::DRIVE_MOTOR: case Msg::DRIVE_STEP:
        case Msg::DRIVE_POLL: case Msg::DISK_INSERT: case Msg::DISK_EJECT:

            copy.payload = { msg.drive.nr, msg.drive.value, msg.drive.volume, msg.drive.pan };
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

Machine::Machine(QObject *parent) : QObject(parent), emu(std::make_shared<VAmiga>())
{
    connect(this, &Machine::messageReceived, this, &Machine::process, Qt::QueuedConnection);

    updateTextureRect();

    metricsTimer.setInterval(500);
    connect(&metricsTimer, &QTimer::timeout, this, &Machine::updateMetrics);
    metricsTimer.start();

    try {
        emu->launch(this, receive);
    } catch (const std::exception &e) {
        qFatal("The emulator thread could not be started: %s", e.what());
    }

    audio = std::make_unique<AudioOutput>(emu);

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
        emu->setAsync(Opt::HOST_REFRESH_RATE, qRound(screen->refreshRate()));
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
bool Machine::warping() const { return emu->isWarping(); }
bool Machine::hasAudio() const { return audio && audio->isOpen(); }
double Machine::cpuLoad() const { return emu->getMetrics().cpuLoad; }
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

QVariantList
Machine::drives() const
{
    QVariantList result;

    for (int i = 0; i < 4; i++) {

        const auto &info = emu->df[i]->getInfo();
        result.append(QVariantMap {
            { "nr", i },
            { "connected", info.isConnected },
            { "hasDisk", info.hasDisk },
            { "modified", info.hasModifiedDisk },
            { "writeProtected", info.hasProtectedDisk },
            { "motor", info.motor },
            { "writing", info.writing },
            { "cylinder", int(info.head.cylinder) },
            { "name", diskNames[size_t(i)] }
        });
    }
    return result;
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
    }
    metricsClock.start();
    lastFrame = nr;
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
    const auto mode = Warp(emu->get(Opt::AMIGA_WARP_MODE));
    const auto next = mode == Warp::ALWAYS ? Warp::NEVER : Warp::ALWAYS;
    emu->setAsync(Opt::AMIGA_WARP_MODE, i64(next));
}

void
Machine::reset()
{
    attempt(tr("The machine could not be reset"), [&] { emu->hardReset(); });
}

//
// Managing media files
//

void
Machine::openFile(const QUrl &url)
{
    const QString suffix = QFileInfo(url.toLocalFile()).suffix().toLower();

    if (suffix == "rom" || suffix == "bin") {
        loadRom(url);
    } else {
        insertDisk(0, url);
    }
}

void
Machine::insertDisk(int nr, const QUrl &url)
{
    if (nr < 0 || nr > 3 || !url.isLocalFile()) return;

    // The outcome is reported by a DISK_INSERT message
    pendingNames[size_t(nr)] = QFileInfo(url.toLocalFile()).completeBaseName();
    emu->df[nr]->insertAsync(fsPath(url.toLocalFile()), false);
}

void
Machine::ejectDisk(int nr)
{
    if (nr < 0 || nr > 3) return;
    attempt(tr("The disk could not be ejected"), [&] { emu->df[nr]->ejectDisk(); });
}

void
Machine::loadRom(const QUrl &url, bool extension)
{
    if (!url.isLocalFile()) return;
    const auto path = fsPath(url.toLocalFile());

    const bool ok = attempt(tr("The ROM could not be loaded"), [&] {

        // ROMs can only be exchanged while the machine is switched off
        emu->powerOff();
        if (extension) emu->mem.loadExt(path); else emu->mem.loadRom(path);
    });
    if (ok) saveRoms();

    Q_EMIT romChanged();
    Q_EMIT stateChanged();
    if (hasRom() && !powered()) togglePower();
}

void
Machine::installAros()
{
    const auto read = [](const QString &name) {
        QFile file(name);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    };
    const QByteArray rom = read(":/roms/aros-rom.bin");
    const QByteArray ext = read(":/roms/aros-ext.bin");

    const bool ok = attempt(tr("The AROS ROM could not be installed"), [&] {

        emu->powerOff();
        emu->mem.loadRom(reinterpret_cast<const u8 *>(rom.constData()), rom.size());
        emu->mem.loadExt(reinterpret_cast<const u8 *>(ext.constData()), ext.size());
        emu->set(Opt::MEM_EXT_START, 0xE0);

        // AROS needs at least 1 MB of memory
        const auto ram = emu->get(Opt::MEM_CHIP_RAM) + emu->get(Opt::MEM_SLOW_RAM) + emu->get(Opt::MEM_FAST_RAM);
        if (ram < 1024) emu->set(Opt::MEM_SLOW_RAM, 512);
    });
    if (ok) saveRoms();

    Q_EMIT romChanged();
    Q_EMIT stateChanged();
    Q_EMIT optionsChanged();
    if (hasRom() && !powered()) togglePower();
}

bool
Machine::saveTexture(const QString &path)
{
    return attempt(tr("The picture could not be saved"), [&] { emu->videoPort.saveTexture(fsPath(path)); });
}

void
Machine::saveRoms()
{
    attempt(tr("The ROM could not be stored for the next session"), [&] {

        const auto &config = emu->mem.getConfig();
        if (config.romSize > 0) emu->mem.saveRom(fsPath(romPath("rom.bin")));
        if (config.extSize > 0) emu->mem.saveExt(fsPath(romPath("ext.bin")));
    });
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

QVariantMap
Machine::cpuState(int instructions) const
{
    QVariantMap result;
    const auto hex = [](u32 value, int digits) {
        return QString("%1").arg(value, digits, 16, QChar('0')).toUpper();
    };

    // Suspend once, not once per instruction
    emu->suspend();
    try {

        const auto &info = emu->cpu.getInfo();
        QStringList d, a, program;
        for (int i = 0; i < 8; i++) { d << hex(info.d[i], 8); a << hex(info.a[i], 8); }

        u32 addr = info.pc0;
        for (int i = 0; i < instructions; i++) {
            isize length = 0;
            program << QString::fromStdString(emu->cpu.debugger.disassemble(addr, "%p  %24b %i", &length));
            addr += u32(std::max(length, isize(2)));
        }
        result = {
            { "pc", hex(info.pc0, 8) }, { "sr", hex(info.sr, 4) },
            { "usp", hex(info.usp, 8) }, { "isp", hex(info.isp, 8) },
            { "d", d }, { "a", a }, { "program", program }
        };

    } catch (const std::exception &e) {
        qWarning("CPU inspection failed: %s", e.what());
    }
    emu->resume();

    return result;
}

//
// Input events
//

void Machine::press(int keyCode) { emu->keyboard.press(KeyCode(keyCode)); }
void Machine::release(int keyCode) { emu->keyboard.release(KeyCode(keyCode)); }
void Machine::releaseAllKeys() { emu->keyboard.releaseAll(); }

bool
Machine::moveMouse(qreal dx, qreal dy)
{
    const bool shaken = emu->controlPort1.mouse.detectShakeDxDy(dx, dy);
    emu->controlPort1.mouse.setDxDy(dx, dy);
    return shaken;
}

void
Machine::mouseButton(Qt::MouseButton button, bool down)
{
    auto &mouse = emu->controlPort1.mouse;

    switch (button) {
        case Qt::LeftButton:   mouse.trigger(down ? GamePadAction::PRESS_LEFT : GamePadAction::RELEASE_LEFT); break;
        case Qt::RightButton:  mouse.trigger(down ? GamePadAction::PRESS_RIGHT : GamePadAction::RELEASE_RIGHT); break;
        case Qt::MiddleButton: mouse.trigger(down ? GamePadAction::PRESS_MIDDLE : GamePadAction::RELEASE_MIDDLE); break;
        default: break;
    }
}

//
// Processing messages
//

void
Machine::process(const CoreMessage &msg)
{
    const auto drive = size_t(std::clamp(msg.payload[0], 0, 3));

    switch (Msg(msg.type)) {

        case Msg::POWER: case Msg::RUN: case Msg::PAUSE: case Msg::WARP: case Msg::RESET:
            Q_EMIT stateChanged();
            break;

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
            updateTextureRect();
            Q_EMIT optionsChanged();
            break;

        case Msg::CONFIG:
            if (!msg.error.isEmpty()) Q_EMIT failed(tr("The setting could not be changed"), msg.error);
            Q_EMIT optionsChanged();
            break;

        case Msg::DISK_INSERT:
            if (msg.error.isEmpty()) {
                diskNames[drive] = pendingNames[drive];
            } else {
                Q_EMIT failed(tr("The disk could not be inserted"), msg.error);
            }
            Q_EMIT drivesChanged();
            break;

        case Msg::DISK_EJECT:
            diskNames[drive].clear();
            Q_EMIT drivesChanged();
            break;

        case Msg::DRIVE_CONNECT: case Msg::DRIVE_LED: case Msg::DRIVE_MOTOR: case Msg::DRIVE_STEP:
        case Msg::DISK_PROTECTED:
            Q_EMIT drivesChanged();
            break;

        default:
            break;
    }
}

/* Determines the visible part of the emulator texture from the zoom and center
 * options. This mirrors TextureRect.swift of the macOS app.
 */
void
Machine::updateTextureRect()
{
    const qreal texW = Tex::width, texH = Tex::height;
    QRectF rect;

    if (emu->get(Opt::XRAY_OVERLAY)) {

        rect = QRectF(0, 0, 8 * HPOS_CNT, VPOS_CNT);

    } else {

        const bool pal = emu->get(Opt::AMIGA_VIDEO_FORMAT) == i64(TV::PAL);
        const qreal x1 = 8 * HBLANK_CNT;
        const qreal x2 = 8 * PAL::HPOS_CNT;
        const qreal y1 = qreal(pal ? PAL::VBLANK_CNT : NTSC::VBLANK_CNT);
        const qreal y2 = qreal(pal ? PAL::VPOS_CNT : NTSC::VPOS_CNT);
        const QRectF largest(x1, y1, x2 - x1, y2 - y1 - 1);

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

    rect = QRectF(rect.x() / texW, rect.y() / texH, rect.width() / texW, rect.height() / texH);
    if (rect != textureRect) {
        textureRect = rect;
        Q_EMIT textureRectChanged();
    }
}
