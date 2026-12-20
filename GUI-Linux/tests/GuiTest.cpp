// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#include <QImageReader>
#include <QJsonArray>
#include <QQuickWindow>
#include <SDL3/SDL.h>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>
#include <random>
#include <linux/uinput.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <unistd.h>
#ifdef VAMIGA_ALSA
#include <alsa/asoundlib.h>
#endif
#include "VAmiga.h"
#include "AmigaScreen.h"
#include "AudioOutput.h"
#include "Chart.h"
#include "DiskExporter.h"
#include "DisplayMode.h"
#include "FrameSource.h"
#include "GamePads.h"
#include "HostLayout.h"
#include "Mice.h"
#include "ImageFile.h"
#include "Inspector.h"
#include "LogicView.h"
#include "KeyMap.h"
#include "Machine.h"
#include "MemoryModel.h"
#include "PointerLock.h"
#include "Preferences.h"

using namespace vamiga;

class GuiTest : public QObject {

    Q_OBJECT

    std::unique_ptr<QTemporaryDir> home;

    // Waits until the Amiga reads its keyboard, whose buffer only holds a few keys
    static void boot(Machine &machine)
    {
        machine.installAros();
        machine.setOption("AMIGA.WARP_MODE", 2);
        QTRY_VERIFY_WITH_TIMEOUT(machine.core()->amiga.getInfo().frame > 1000, 60000);
        machine.setOption("AMIGA.WARP_MODE", 1);
    }

    static void sendKey(QObject *target, QEvent::Type type, int code)
    {
        QKeyEvent event(type, 0, Qt::NoModifier, quint32(code + 8), 0, 0);
        QCoreApplication::sendEvent(target, &event);
    }

private Q_SLOTS:

    // Keep away from the user's own files
    void init()
    {
        home = std::make_unique<QTemporaryDir>();
        qputenv("XDG_DATA_HOME", home->path().toUtf8());
        qputenv("XDG_CONFIG_HOME", home->path().toUtf8());
        qputenv("XDG_PICTURES_DIR", home->path().toUtf8());
        Preferences::instance().load();
    }

    void keyMap()
    {
        QCOMPARE(amigaKeyCode(KEY_A + 8), 0x20);
        QCOMPARE(amigaKeyCode(KEY_LEFTMETA + 8), 0x66);
        QCOMPARE(amigaKeyCode(KEY_F12 + 8), -1);
        QCOMPARE(amigaKeyCode(0), -1);
    }

    void startsWithoutRom()
    {
        Machine machine;
        QSignalSpy failures(&machine, &Machine::failed);
        QTest::qWait(100);
        QVERIFY(!machine.hasRom());
        QVERIFY(!machine.powered());
        QCOMPARE(failures.count(), 0);

        machine.togglePower();
        QCOMPARE(failures.count(), 1);
    }

    void remembersRom()
    {
        {   Machine machine;
            machine.installAros();
            QVERIFY(machine.running());
        }
        Machine machine;
        QTRY_VERIFY(machine.running());
        QVERIFY(!machine.romTitle().isEmpty());
        QTRY_VERIFY(machine.fps() > 30);
    }

    void cpuFrequency()
    {
        Machine machine;
        machine.installAros();
        const auto mhz = [&] { return machine.activity(0, 60)["text"].toString().section(' ', 0, 0).toDouble(); };
        QTest::qWait(4000);
        QVERIFY2(std::abs(mhz() - 7.09) < 0.4, qPrintable(QString::number(mhz())));
    }

    void unsteadyRedrawsLoseNoFrames()
    {
        Machine machine;
        machine.installAros();
        machine.setRefreshRate(60);
        auto source = machine.frameSource();
        std::mt19937 random(1);
        QTest::qWait(300);

        // Redraw with 60 Hz on average, but in intervals of 11 to 23 ms
        int frames = 0, lost = 0, behind = 0;
        long last = -1;
        auto time = std::chrono::steady_clock::now();
        QElapsedTimer clock;
        clock.start();
        while (clock.elapsed() < 5000) {
            source->next([&](const Frame &frame) {
                isize newest; bool lof, prevlof;
                machine.core()->videoPort.getTexture(&newest, &lof, &prevlof);
                QCOMPARE_GE(long(newest), frame.nr);
                behind += long(newest) > frame.nr;
                if (last >= 0) lost += int(frame.nr - last - 1);
                last = frame.nr;
                frames++;
            });
            time += std::chrono::microseconds(std::uniform_int_distribution(11000, 22300)(random));
            std::this_thread::sleep_until(time);
        }
        qInfo() << "frames" << frames << "lost" << lost << "shown one frame late" << behind;
        QVERIFY(std::abs(frames - 250) <= 5);
        QCOMPARE(lost, 0);
        QVERIFY(behind < frames / 5);       // The queue must not cause a permanent delay
    }

    void frameSourceModes()
    {
        Machine machine;
        machine.installAros();
        machine.setRefreshRate(60);
        auto source = machine.frameSource();
        const auto run = [&](int ms, int step) {
            int frames = 0;
            long first = -1, last = -1;
            QElapsedTimer clock;
            clock.start();
            while (clock.elapsed() < ms) {
                source->next([&](const Frame &frame) { if (first < 0) first = frame.nr; last = frame.nr; frames++; });
                QTest::qWait(step);
            }
            return std::pair(frames, last - first + 1);
        };
        run(200, 10);

        // Run ahead and run behind
        for (const int ahead : { 2, -6, 0 }) {
            machine.setOption("AMIGA.RUN_AHEAD", ahead);
            run(100, 10);
            const auto [frames, range] = run(1000, 8);
            QVERIFY2(frames >= 45 && frames <= 55, qPrintable(QString("%1: %2").arg(ahead).arg(frames)));
        }

        // Nobody may lag behind if the monitor is slower than the Amiga
        machine.setRefreshRate(30);
        const auto [slow, range] = run(1000, 33);
        QVERIFY(slow <= 31 && range >= 45);
        machine.setRefreshRate(60);

        // In VSYNC mode, the redraws set the pace
        machine.setOption("AMIGA.VSYNC", 1);
        run(100, 16);
        const auto [synced, all] = run(1000, 16);
        QVERIFY2(synced >= 52 && synced <= 64, qPrintable(QString::number(synced)));

        // A hidden window is not redrawn, but the machine must go on
        QTest::qWait(300);
        const auto before = machine.core()->agnus.getInfo().frame;
        QTest::qWait(1000);
        const auto after = machine.core()->agnus.getInfo().frame;
        QVERIFY2(after - before >= 45 && after - before <= 55, qPrintable(QString::number(after - before)));
        machine.setOption("AMIGA.VSYNC", 0);

        // No new frames in pause mode
        machine.toggleRun();
        run(100, 10);
        QCOMPARE(run(300, 10).first, 0);
        QVERIFY(!source->isActive());
        machine.toggleRun();
        QVERIFY(run(500, 10).first > 15);
    }

    void keyboardAndFocus()
    {
        Machine machine;
        machine.installAros();
        QQuickWindow window;
        AmigaScreen screen(window.contentItem());
        screen.setMachine(&machine);
        auto &keyboard = machine.core()->keyboard;

        sendKey(&screen, QEvent::KeyPress, KEY_A);
        QTRY_VERIFY(keyboard.isPressed(0x20));
        sendKey(&screen, QEvent::KeyRelease, KEY_A);
        QTRY_VERIFY(!keyboard.isPressed(0x20));

        // No key may get stuck if the window loses the focus
        sendKey(&screen, QEvent::KeyPress, KEY_LEFTMETA);
        QTRY_VERIFY(keyboard.isPressed(0x66));
        QFocusEvent focusOut(QEvent::FocusOut);
        QCoreApplication::sendEvent(&screen, &focusOut);
        QTRY_VERIFY(!keyboard.isPressed(0x66));
    }

    void menuShortcutsAreNotStolen()
    {
        AmigaScreen screen;
        QKeyEvent plain(QEvent::ShortcutOverride, Qt::Key_C, Qt::ControlModifier);
        QCoreApplication::sendEvent(&screen, &plain);
        QVERIFY(plain.isAccepted());
        QKeyEvent menu(QEvent::ShortcutOverride, Qt::Key_P, Qt::ControlModifier | Qt::ShiftModifier);
        QCoreApplication::sendEvent(&screen, &menu);
        QVERIFY(!menu.isAccepted());
    }

    void mouseMovesCounters()
    {
        Machine machine;
        machine.installAros();
        const auto counter = [&] { return machine.core()->controlPort1.getInfo().joydat; };
        const auto before = counter();
        machine.moveMouse(40, 25);
        QTRY_VERIFY(counter() != before);
    }

    void disks()
    {
        QTemporaryDir dir;
        const QString good = dir.filePath("Good Disk.adf"), bad = dir.filePath("bad.adf");
        {   QFile file(good); QVERIFY(file.open(QIODevice::WriteOnly)); file.write(QByteArray(901120, 0)); }
        {   QFile file(bad); QVERIFY(file.open(QIODevice::WriteOnly)); file.write("not a disk"); }

        Machine machine;
        machine.installAros();
        QSignalSpy failures(&machine, &Machine::failed);

        machine.insertDisk(0, QUrl::fromLocalFile(good));
        QTRY_COMPARE(machine.drives()[0].toMap()["name"].toString(), "Good Disk");
        QVERIFY(machine.drives()[0].toMap()["hasDisk"].toBool());

        machine.ejectDisk(0);
        QTRY_VERIFY(!machine.drives()[0].toMap()["hasDisk"].toBool());

        machine.insertDisk(0, QUrl::fromLocalFile(bad));
        QTRY_COMPARE(failures.count(), 1);
    }

    void options()
    {
        Machine machine;
        QVERIFY(machine.setOption("MON.ZOOM", qint64(Zoom::EXTREME)));
        QCOMPARE(machine.option("MON.ZOOM"), qint64(Zoom::EXTREME));
        QVERIFY(!machine.choices("MON.PALETTE").isEmpty());
        const auto extreme = machine.property("textureRect").toRectF();
        QVERIFY(machine.setOption("MON.ZOOM", qint64(Zoom::NARROW)));
        QTRY_VERIFY(machine.property("textureRect").toRectF().width() < extreme.width());
    }

    void inspection()
    {
        Machine machine;
        machine.installAros();

        MemoryModel model;
        model.setProperty("machine", QVariant::fromValue(&machine));
        model.refresh(0xF80000 / 16, 0xF80000 / 16 + 40);
        const auto row = model.index(0xF80000 / 16, 0);
        QCOMPARE(row.data().toString(), "F80000");
        QCOMPARE(row.siblingAtColumn(1).data().toString().size(), 39);

        // The text is the same as in the core's own memory dump
        const auto &debugger = machine.core()->mem.debugger;
        for (int nr = 0xFC0000 / 16; nr < 0xFC0000 / 16 + 2000; nr++) {
            const auto ascii = QString::fromStdString(debugger.ascDump(Accessor::CPU, quint32(nr * 16), 16));
            QCOMPARE(model.index(nr, 2).data().toString(), ascii);
        }
    }

    // Writes into the memory or the custom registers of a machine
    static void poke(Machine &machine, quint32 addr, quint32 value, int bytes = 2)
    {
        machine.core()->retroShell.press(
            QString("w.%1 $%2 $%3\n").arg(bytes == 4 ? "l" : "w").arg(value, 0, 16).arg(addr, 0, 16).toStdString());
    }

    void inspectorPanels()
    {
        Machine machine;
        machine.installAros();
        Inspector inspector;
        inspector.setMachine(&machine);
        inspector.setActive(true);
        const auto info = [&](const char *key) { return inspector.property("info").toMap()[key]; };

        // All panels supply data, no matter whether the machine is running
        const QList<QPair<QString, QString>> panels = {
            { "CPU", "PC" }, { "Memory", "areas" }, { "Bus", "colors" }, { "CIA", "TA" }, { "Agnus", "BPLPT" },
            { "Copper", "COP1LC" }, { "Blitter", "minterms" }, { "Denise", "colors" }, { "Paula", "audio" },
            { "Ports", "port1" }, { "Events", "cpu" }
        };
        for (const bool running : { true, false }) {
            if (!running) machine.toggleRun();
            QTRY_COMPARE(machine.running(), running);
            for (const auto &[panel, key] : panels) {
                inspector.setPanel(panel);
                QVERIFY(!info(qPrintable(key)).isValid() || running || panel == "CPU");
                QTRY_VERIFY2(info(qPrintable(key)).isValid(), qPrintable(panel));
            }
        }

        // The number format
        QCOMPARE(inspector.number(0x1F, 16), "1F");
        inspector.setFormat(1);
        QCOMPARE(inspector.number(0x1F, 16), "001F");
        inspector.setFormat(2);
        QCOMPARE(inspector.number(0x1F, 16), "31");
        inspector.setFormat(3);
        QCOMPARE(inspector.number(0x1F, 16), "00031");

        // Right after a reset, the Rom is visible at address 0
        inspector.setPanel("Memory");
        machine.toggleRun();
        QTRY_COMPARE_WITH_TIMEOUT(inspector.findBank({ "CHIP" }), 0, 20000);
        QVERIFY(inspector.findBank({ "ROM" }) >= 0xE0);
        QCOMPARE(inspector.findBank({ "Nonsense" }), -1);
        QCOMPARE(inspector.getBanks()->count(), 0x100);
    }

    void debugging()
    {
        Machine machine;
        machine.installAros();
        machine.toggleRun();
        QTRY_VERIFY(!machine.running());

        Inspector inspector;
        inspector.setMachine(&machine);
        inspector.setActive(true);
        auto &core = *machine.core();
        const auto pc = [&] { return core.cpu.getInfo().pc0; };
        const auto row = [](RowModel *model, int nr) { return model->data(model->index(nr), Qt::UserRole).toStringList(); };
        const auto mark = [](RowModel *model, int nr) { return model->data(model->index(nr), Qt::UserRole + 1).toInt(); };
        const auto addr = [](RowModel *model, int nr) { return model->data(model->index(nr), Qt::UserRole + 3).toLongLong(); };
        auto *program = inspector.getProgram();

        QTRY_VERIFY(program->count() > 10);
        QCOMPARE(addr(program, program->current()), qint64(pc()));

        // Stepping moves the marked line
        const auto before = pc();
        machine.stepInto();
        QTRY_VERIFY(pc() != before);
        QTRY_COMPARE(addr(program, program->current()), qint64(pc()));

        // A click on the margin sets, disables, and enables. A double click removes
        auto *breakpoints = inspector.getBreakpoints();
        const auto target = addr(program, program->current());
        inspector.cycleGuard(0, target);
        QTRY_COMPARE(breakpoints->count(), 1);
        QTRY_COMPARE(mark(program, program->current()), int(RowModel::Enabled));
        inspector.cycleGuard(0, target);
        QTRY_COMPARE(mark(breakpoints, 0), int(RowModel::Disabled));
        inspector.toggleGuard(0, 0);
        QTRY_COMPARE(mark(breakpoints, 0), int(RowModel::Enabled));
        inspector.switchGuard(0, target);
        QTRY_COMPARE(breakpoints->count(), 0);

        // Adding, moving, and removing by address
        QVERIFY(inspector.moveGuard(1, -1, "$1000"));
        auto *watchpoints = inspector.getWatchpoints();
        QTRY_COMPARE(watchpoints->count(), 1);
        QVERIFY(inspector.moveGuard(1, 0, "2000"));
        QTRY_COMPARE(addr(watchpoints, 0), 0x2000);
        QVERIFY(!inspector.moveGuard(1, -1, "nonsense"));
        inspector.removeGuard(1, 0);
        QTRY_COMPARE(watchpoints->count(), 0);

        // A breakpoint stops the machine
        QSignalSpy stopped(&inspector, &Inspector::stopped);
        for (int i = 0; i < 20; i++) machine.stepInto();
        QTest::qWait(200);
        const auto next = pc();
        QVERIFY(inspector.moveGuard(0, -1, QString::number(next, 16)));
        QTRY_COMPARE(breakpoints->count(), 1);
        machine.reset();            // The same instructions are executed again
        if (!machine.running()) machine.toggleRun();
        QTRY_VERIFY_WITH_TIMEOUT(!stopped.empty() && !machine.running(), 10000);
        QCOMPARE(qint64(pc()), qint64(next));
        QTRY_COMPARE(mark(program, program->current()), int(RowModel::Enabled));
        QCOMPARE(addr(program, program->current()), qint64(next));

        // The executed instructions are recorded as long as the panel is open
        inspector.setCpuTab(1);
        QTRY_VERIFY(inspector.getTrace()->count() > 0);
        QCOMPARE(row(inspector.getTrace(), 0).size(), 3);
        inspector.clearTrace();
        QTRY_COMPARE(inspector.getTrace()->count(), 0);
        QTRY_VERIFY(core.isTracking());
        inspector.setActive(false);
        QTRY_VERIFY(!core.isTracking());
    }

    void copperDebugging()
    {
        Machine machine;
        machine.installAros();
        Inspector inspector;
        inspector.setMachine(&machine);
        inspector.setPanel("Memory");
        inspector.setActive(true);
        const auto info = [&](const char *key) { return inspector.property("info").toMap()[key].toString(); };

        // Wait until the Rom is no longer visible at address 0
        QTRY_COMPARE_WITH_TIMEOUT(inspector.findBank({ "CHIP" }), 0, 20000);
        machine.toggleRun();
        QTRY_VERIFY(!machine.running());
        inspector.setPanel("Copper");

        // Nothing but the Copper is busy
        machine.core()->retroShell.press("debugger\n");
        QTest::qWait(200);
        poke(machine, 0xDFF09A, 0x7FFF);
        poke(machine, 0xDFF096, 0x7FFF);
        const quint32 list[] = { 0x01800F00, 0x8001FFFE, 0xFFFFFFFE, 0xFFFFFFFE };     // Waits at the breakpoint
        for (quint32 i = 0; i < 4; i++) poke(machine, 0x1000 + 4 * i, list[i], 4);
        poke(machine, 0xDFF080, 0x1000, 4);
        poke(machine, 0xDFF096, 0x8280);
        QVERIFY(inspector.moveGuard(2, -1, "1008"));
        QTRY_COMPARE(inspector.getCopperBreakpoints()->count(), 1);
        machine.toggleRun();
        QTRY_VERIFY(!machine.running());

        QTRY_COMPARE(info("COPPC"), "1008");
        QCOMPARE(info("COP1LC"), "1000");
        auto *lines = inspector.getCopperList1();
        QTRY_VERIFY(lines->count() >= 3);
        QCOMPARE(lines->data(lines->index(2), Qt::UserRole + 3).toInt(), 0x1008);
        QCOMPARE(lines->current(), 2);

        // Other views of the same thing
        Dashboard dashboard;
        dashboard.setProperty("machine", QVariant::fromValue(&machine));
        inspector.removeGuard(2, 0);
        machine.toggleRun();
        QTRY_VERIFY(dashboard.values(5, 0).value(0) > 0);
        QCOMPARE(dashboard.values(6, 0).value(0), 0.0);
        for (int kind = 1; kind <= 17; kind++) QVERIFY(!dashboard.values(kind, 60).isEmpty());
        QTRY_VERIFY(dashboard.values(13, 0)[0] > 5 && dashboard.values(13, 0)[0] < 9);
        machine.setOption("CPU.OVERCLOCKING", 12);
        QTRY_VERIFY(dashboard.values(13, 0)[0] > 70 && dashboard.values(13, 0)[0] < 100);
        QCOMPARE(dashboard.values(16, 60)[0], 60.0);
    }

    // Both CIAs sleep most of the time, unless a short timer keeps them awake
    void ciaActivity()
    {
        Machine machine;
        machine.installAros();
        Dashboard dashboard, second;
        dashboard.setProperty("machine", QVariant::fromValue(&machine));
        second.setProperty("machine", QVariant::fromValue(&machine));
        machine.core()->retroShell.press("debugger\n");
        QTest::qWait(200);

        const auto average = [&](int kind) {
            double sum = 0;
            for (int i = 0; i < 10; i++) {
                QTest::qWait(50);
                const double value = dashboard.values(kind, 0)[0];
                if (second.values(kind, 0)[0] != value) return -1.0;        // All windows show the same
                sum += value;
            }
            return sum / 10;
        };
        const quint32 bases[] = { 0xBFE001, 0xBFD000 };
        for (int nr = 0; nr < 2; nr++) {
            const double before = average(11 + nr);
            const auto poke8 = [&](quint32 reg, quint32 value) {
                machine.core()->retroShell.press(QString("w.b $%1 $%2\n").arg(value, 0, 16).arg(bases[nr] + (reg << 8), 0, 16).toStdString());
            };
            poke8(4, 2);
            poke8(5, 0);
            poke8(14, 0x11);
            QTest::qWait(200);
            const double after = average(11 + nr);
            qInfo("CIA %c: %.4f -> %.4f", 'A' + nr, before, after);
            QVERIFY(before >= 0 && before < 0.2);
            QVERIFY(after > 0.5);
        }
    }

    void logicAnalyzer()
    {
        Machine machine;
        machine.installAros();
        machine.setOption("LA.CONNECT", 1);
        machine.setOption("LA.PROBE0", 1);
        machine.setOption("LA.ADDR0", 0xDFF006);
        LogicView view;
        view.setProperty("machine", QVariant::fromValue(&machine));
        QTest::qWait(200);
        machine.toggleRun();
        QTRY_VERIFY(!machine.running());
        view.refresh();
        int addresses = 0, positions = 0;
        for (int i = 0; i < LogicView::segments; i++) {
            addresses += !view.label(0, i).isEmpty();
            positions += !view.label(2, i).isEmpty();
        }
        QVERIFY(addresses > 0);
        QVERIFY(positions > 50);
        QVERIFY(view.label(5, 0).isEmpty());
    }

    void twoMachines()
    {
        Machine first, second;
        first.installAros();
        second.installAros();
        first.toggleRun();
        QVERIFY(!first.running());
        QVERIFY(second.running());
    }

    void preferences()
    {
        auto &prefs = Preferences::instance();
        QVERIFY(Preferences::file().startsWith(home->path()));
        QVERIFY(prefs.flag("View.StatusBar"));
        prefs.set("View.StatusBar", false);
        prefs.set("Cap.ScreenshotWidth", 321);
        prefs.addRecent("floppy", "/a.adf");
        prefs.addRecent("floppy", "/b.adf");
        prefs.addRecent("floppy", "/a.adf");

        prefs.load();
        QVERIFY(!prefs.flag("View.StatusBar"));
        QCOMPARE(prefs.number("Cap.ScreenshotWidth"), 321);
        QCOMPARE(prefs.recent("floppy"), QStringList({ "/a.adf", "/b.adf" }));

        prefs.reset("View");
        QVERIFY(prefs.flag("View.StatusBar"));
        QCOMPARE(prefs.number("Cap.ScreenshotWidth"), 321);
    }

    void machineSettingsAreKept()
    {
        {   Machine machine;
            machine.installAros();
            machine.setOption("MON.ZOOM", qint64(Zoom::EXTREME));
            machine.setOption("AUD.VOLL", 17);
            machine.savePage("video");
        }
        Preferences::instance().load();
        Machine machine;
        QTRY_VERIFY(machine.running());
        QCOMPARE(machine.option("MON.ZOOM"), qint64(Zoom::EXTREME));
        QVERIFY(machine.option("AUD.VOLL") != 17);      // This page has not been saved

        machine.setOption("MON.ZOOM", qint64(Zoom::NARROW));
        machine.revertPage("video", machine.presets("video").first());
        QVERIFY(machine.option("MON.ZOOM") != qint64(Zoom::NARROW));
    }

    void machinePresets()
    {
        Machine machine;
        for (const auto &name : machine.presets("hardware").mid(1)) {
            machine.applyPreset("model", name);
            QCOMPARE(machine.summary()["modelPreset"].toString(), name);
        }
        for (const QString name : { "CRT", "TFT" }) {
            machine.applyPreset("monitor", name);
            QCOMPARE(machine.summary()["monitorPreset"].toString(), name);
        }
        for (const QString name : { "Gaming", "Productivity", "Default" }) {
            machine.applyPreset("profile", name);
            QCOMPARE(machine.summary()["profilePreset"].toString(), name);
        }
    }

    void keysets()
    {
        Machine machine;
        machine.installAros();
        QQuickWindow window;
        AmigaScreen screen(window.contentItem());
        screen.setMachine(&machine);
        const auto joydat = [&] { return machine.core()->controlPort2.getInfo().joydat; };
        auto &keyboard = machine.core()->keyboard;

        machine.setGameDevice2(1);
        Preferences::instance().bindKey(Preferences::JOY_KEYS_1, 3, KEY_L, "L");
        QCOMPARE(Preferences::instance().keyName(1, 3), QString("L"));

        sendKey(&screen, QEvent::KeyPress, KEY_L);
        QTRY_COMPARE(joydat() & 3, 3);                  // Right
        QVERIFY(!keyboard.isPressed(0x28));
        sendKey(&screen, QEvent::KeyRelease, KEY_L);
        QTRY_COMPARE(joydat() & 3, 0);

        // Without a joystick in the port, the key belongs to the keyboard
        machine.setGameDevice2(-1);
        sendKey(&screen, QEvent::KeyPress, KEY_L);
        QTRY_VERIFY(keyboard.isPressed(0x28));
        sendKey(&screen, QEvent::KeyRelease, KEY_L);
    }

    void amigaKeys()
    {
        Machine machine;
        AmigaScreen screen;
        boot(machine);
        screen.setMachine(&machine);
        auto &keyboard = machine.core()->keyboard;
        auto &prefs = Preferences::instance();
        const auto press = [&](int key) { sendKey(&screen, QEvent::KeyPress, key); };
        const auto release = [&](int key) { sendKey(&screen, QEvent::KeyRelease, key); };

        // Super + Alt. The Alt key decides about the side, in any order
        prefs.set("Controls.AmigaKeys", 1);
        press(KEY_LEFTMETA);
        QTest::qWait(50);
        QVERIFY(!keyboard.isPressed(0x66));
        press(KEY_RIGHTALT);
        QTRY_VERIFY(keyboard.isPressed(0x67));
        QVERIFY(!keyboard.isPressed(0x65) && !keyboard.isPressed(0x66));
        release(KEY_RIGHTALT);
        QTRY_VERIFY(!keyboard.isPressed(0x67));
        release(KEY_LEFTMETA);

        press(KEY_LEFTALT);
        QTRY_VERIFY(keyboard.isPressed(0x64));
        press(KEY_LEFTMETA);
        QTRY_VERIFY(keyboard.isPressed(0x66) && !keyboard.isPressed(0x64));
        release(KEY_LEFTALT);
        release(KEY_LEFTMETA);
        QTRY_VERIFY(!keyboard.isPressed(0x66) && !keyboard.isPressed(0x64));

        // Other keys always work
        prefs.set("Controls.AmigaKeys", 2);
        press(KEY_LEFTMETA);
        press(KEY_RIGHTCTRL);
        QTRY_VERIFY(keyboard.isPressed(0x67) && !keyboard.isPressed(0x66));
        release(KEY_LEFTMETA);
        release(KEY_RIGHTCTRL);
        QTRY_VERIFY(!keyboard.isPressed(0x67));

        // Press once to hold the key until another one has been typed
        prefs.set("Controls.AmigaKeys", 0);
        prefs.set("Controls.AmigaKeysLock", 1);
        press(KEY_LEFTMETA);
        release(KEY_LEFTMETA);
        QTest::qWait(100);
        QVERIFY(keyboard.isPressed(0x66));
        press(KEY_LEFTSHIFT);
        QTest::qWait(150);
        QVERIFY(keyboard.isPressed(0x66));
        press(KEY_N);
        QTRY_VERIFY(keyboard.isPressed(0x36));
        QTRY_VERIFY(!keyboard.isPressed(0x66));
        QVERIFY(keyboard.isPressed(0x36) && keyboard.isPressed(0x60));
        release(KEY_N);
        release(KEY_LEFTSHIFT);

        // Pressing it twice gives it up
        press(KEY_LEFTMETA);
        release(KEY_LEFTMETA);
        QTRY_VERIFY(keyboard.isPressed(0x66));
        press(KEY_LEFTMETA);
        release(KEY_LEFTMETA);
        QTRY_VERIFY(!keyboard.isPressed(0x66));
    }

    void hostLayout()
    {
        auto &layout = HostLayout::instance();
        const auto find = [&](char32_t c) {
            const auto key = layout.find(c);
            return key ? std::pair(int(key->scanCode) - 8, key->shift) : std::pair(0, false);
        };
        layout.setLayout("us");
        QCOMPARE(find(U'a'), std::pair(KEY_A, false));
        QCOMPARE(find(U'A'), std::pair(KEY_A, true));
        QCOMPARE(find(U'*'), std::pair(KEY_8, true));
        QCOMPARE(find(U'-'), std::pair(KEY_MINUS, false));
        QCOMPARE(find(U'\n'), std::pair(KEY_ENTER, false));
        QVERIFY(!layout.find(U'ø'));

        layout.setLayout("de");
        QCOMPARE(find(U'z'), std::pair(KEY_Y, false));
        QCOMPARE(find(U'ö'), std::pair(KEY_SEMICOLON, false));
        layout.setLayout("dk");
        QCOMPARE(find(U'ø'), std::pair(KEY_APOSTROPHE, false));
        QCOMPARE(find(U'/'), std::pair(KEY_7, true));
        layout.setLayout("us");
    }

    void autoTyping()
    {
        Machine machine;
        boot(machine);
        HostLayout::instance().setLayout("us");
        QCOMPARE(machine.autoType("Hi!\r\nø"), 4);

        // Watch the keys go down
        QList<int> keys;
        std::array<bool, 128> down {};
        QElapsedTimer timer;
        timer.start();
        while (timer.elapsed() < 1500) {
            for (int i = 0; i < 128; i++) {
                const bool now = machine.core()->keyboard.isPressed(KeyCode(i));
                if (std::exchange(down[size_t(i)], now) != now && now) keys.append(i);
            }
            QThread::usleep(500);
        }
        QCOMPARE(keys, (QList<int> { 0x60, 0x25, 0x17, 0x60, 0x01, 0x44 }));
        QVERIFY(std::none_of(down.begin(), down.end(), [](bool b) { return b; }));

        // Long texts are cut off, but no key gets lost
        machine.setOption("AMIGA.WARP_MODE", 1);
        QCOMPARE(machine.autoType(QString("xY").repeated(500)), 259);
        int count = 0;
        timer.start();
        for (bool x = false, y = false; timer.elapsed() < 17000; QThread::usleep(500)) {
            const bool nowX = machine.core()->keyboard.isPressed(0x32), nowY = machine.core()->keyboard.isPressed(0x15);
            count += (nowX && !x) + (nowY && !y);
            x = nowX;
            y = nowY;
        }
        QCOMPARE(count, 256);
    }

    void severalMice()
    {
        const int fd = ::open("/dev/uinput", O_WRONLY | O_NONBLOCK);
        if (fd < 0) QSKIP("No access to /dev/uinput");
        const auto cleanup = qScopeGuard([&] { ::close(fd); });

        for (const int bit : { EV_REL, EV_KEY }) ioctl(fd, UI_SET_EVBIT, bit);
        for (const int bit : { REL_X, REL_Y }) ioctl(fd, UI_SET_RELBIT, bit);
        for (const int bit : { BTN_LEFT, BTN_RIGHT, BTN_MIDDLE }) ioctl(fd, UI_SET_KEYBIT, bit);
        uinput_setup setup {};
        setup.id.bustype = BUS_VIRTUAL;
        std::strcpy(setup.name, "vAmiga test mouse");
        QVERIFY(ioctl(fd, UI_DEV_SETUP, &setup) == 0 && ioctl(fd, UI_DEV_CREATE) == 0);
        const auto send = [&](int type, int code, int value) {
            input_event event {};
            event.type = quint16(type);
            event.code = quint16(code);
            event.value = value;
            QCOMPARE(::write(fd, &event, sizeof(event)), ssize_t(sizeof(event)));
        };

        auto &mice = Mice::instance();
        const auto slotOf = [&] {
            for (const auto &m : mice.devices()) if (m.toMap()["name"] == "vAmiga test mouse") return m.toMap()["slot"].toInt();
            return -1;
        };
        // Found without asking for it
        for (int i = 0; i < 40 && slotOf() < 0; i++) QTest::qWait(100);
        if (slotOf() < 0 && mice.blocked()) QSKIP("No access to /dev/input");
        const int slot = slotOf();
        QVERIFY(slot >= Mice::firstSlot);

        Machine machine;
        machine.installAros();
        QQuickWindow window;
        window.resize(800, 600);
        window.show();
        AmigaScreen screen(window.contentItem());
        screen.setSize({ 800, 600 });
        screen.setMachine(&machine);
        machine.setGameDevice2(slot);
        QVERIFY(!mice.isCaptured(slot));

        // The mouse only belongs to the emulator while the pointer is grabbed
        screen.grabMouse();
        QTRY_VERIFY(mice.isCaptured(slot));
        const auto joydat = [&](int port) {
            return (port == 2 ? machine.core()->controlPort2 : machine.core()->controlPort1).getInfo().joydat;
        };
        const auto before1 = joydat(1), before2 = joydat(2);
        send(EV_REL, REL_X, 40);
        send(EV_REL, REL_Y, 20);
        send(EV_SYN, SYN_REPORT, 0);
        QTRY_VERIFY(joydat(2) != before2);
        QCOMPARE(joydat(1), before1);

        // The left button pulls down a line of CIA A
        const auto fire = [&] { return (machine.core()->ciaA.getInfo().portA.port & 0x80) == 0; };
        QVERIFY(!fire());
        send(EV_KEY, BTN_LEFT, 1);
        send(EV_SYN, SYN_REPORT, 0);
        QTRY_VERIFY(fire());

        // No button gets stuck, and the desktop gets the mouse back
        screen.releaseMouse();
        QTRY_VERIFY(!fire());
        QVERIFY(!mice.isCaptured(slot));

        // A held button delays the takeover
        screen.grabMouse();
        QTest::qWait(100);
        QVERIFY(!mice.isCaptured(slot));
        send(EV_KEY, BTN_LEFT, 0);
        send(EV_SYN, SYN_REPORT, 0);
        QTRY_VERIFY(mice.isCaptured(slot));

        // Unplugging
        ioctl(fd, UI_DEV_DESTROY);
        for (int i = 0; i < 40 && slotOf() >= 0; i++) QTest::qWait(100);
        QCOMPARE(slotOf(), -1);
        QVERIFY(!mice.isCaptured(slot));
        screen.releaseMouse();
    }

#ifdef VAMIGA_ALSA
    void midi()
    {
        // Act as a synthesizer with a keyboard
        snd_seq_t *seq = nullptr;
        if (snd_seq_open(&seq, "default", SND_SEQ_OPEN_DUPLEX, SND_SEQ_NONBLOCK) < 0) QSKIP("No MIDI support");
        const auto cleanup = qScopeGuard([&] { snd_seq_close(seq); });
        snd_seq_set_client_name(seq, "Test Synth");
        const int port = snd_seq_create_simple_port(seq, "Test Synth Port",
            SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_SUBS_READ | SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_WRITE,
            SND_SEQ_PORT_TYPE_MIDI_GENERIC);
        QVERIFY(port >= 0);

        Machine machine;
        machine.installAros();
        machine.core()->retroShell.press("debugger\n");
        const auto out = machine.midiDevices(true), in = machine.midiDevices(false);
        qInfo() << out << in;
        QVERIFY(out.contains("Test Synth Port") && in.contains("Test Synth Port"));
        QCOMPARE(machine.midiDevice(true), 0);
        machine.setOption("SER.DEVICE", 5);
        machine.setMidiDevice(true, int(out.indexOf("Test Synth Port")));
        machine.setMidiDevice(false, int(in.indexOf("Test Synth Port")));

        const auto poke = [&](quint32 reg, quint32 value) {
            machine.core()->retroShell.press(QString("w.w $%1 $%2\n").arg(value, 0, 16).arg(0xDFF000 + reg, 0, 16).toStdString());
            QTest::qWait(30);
        };
        const auto roundTrip = [&] {

            // Amiga to synthesizer: a note, and a system exclusive message
            snd_seq_event_t *event = nullptr;
            while (snd_seq_event_input(seq, &event) >= 0) { }
            poke(0x32, 113);
            for (const quint32 byte : { 0x90, 0x3C, 0x64, 0xF0, 0x43, 0x12, 0xF7 }) poke(0x30, 0x100 | byte);
            const auto receive = [&](int type) {
                for (int i = 0; i < 100; i++) {
                    if (snd_seq_event_input(seq, &event) >= 0 && event->type == type) return true;
                    QTest::qWait(10);
                }
                return false;
            };
            if (!receive(SND_SEQ_EVENT_NOTEON)) return QString("no note");
            if (event->data.note.note != 0x3C || event->data.note.velocity != 0x64) return QString("wrong note");
            if (!receive(SND_SEQ_EVENT_SYSEX)) return QString("no sysex");
            if (QByteArray(static_cast<char *>(event->data.ext.ptr), event->data.ext.len).toHex() != "f04312f7") return QString("wrong sysex");

            // Synthesizer to Amiga. The serial port only records printable bytes
            while (machine.core()->serialPort.readIncomingPrintableByte() >= 0) { }
            snd_seq_event_t note;
            snd_seq_ev_clear(&note);
            snd_seq_ev_set_source(&note, (unsigned char)port);
            snd_seq_ev_set_subs(&note);
            snd_seq_ev_set_direct(&note);
            snd_seq_ev_set_noteon(&note, 0, 'A', 'B');
            snd_seq_event_output_direct(seq, &note);
            QString text;
            for (int i = 0; i < 100 && text.size() < 2; i++) {
                const int c = machine.core()->serialPort.readIncomingPrintableByte();
                if (c >= 0) text.append(QChar(c)); else QTest::qWait(10);
            }
            return text == "AB" ? QString() : "received: " + text;
        };
        QCOMPARE(roundTrip(), QString());

        // The connection survives a reset and a restart
        machine.reset();
        QTest::qWait(300);
        QCOMPARE(roundTrip(), QString());
        machine.togglePower();
        QTRY_VERIFY(!machine.powered());
        machine.togglePower();
        QTRY_VERIFY(machine.powered());
        QTest::qWait(300);
        QCOMPARE(roundTrip(), QString());

        machine.setMidiDevice(true, -1);
        QCOMPARE(machine.midiDevice(true), -1);
    }
#endif

    void gamepads()
    {
        auto &pads = GamePads::instance();
        const auto connected = [&] {
            int count = 0;
            for (const auto &d : pads.devices()) count += d.toMap()["connected"].toBool();
            return count;
        };
        pads.poll();
        const int before = connected();
        if (before == GamePads::slots) QSKIP("All slots are in use");

        SDL_VirtualJoystickDesc desc;
        SDL_INIT_INTERFACE(&desc);
        desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
        desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        desc.name = "Test Pad";
        const auto id = SDL_AttachVirtualJoystick(&desc);
        QVERIFY(id);
        QTRY_VERIFY((pads.poll(), connected() == before + 1));

        int slot = 0;
        for (const auto &d : pads.devices()) {
            if (d.toMap()["name"].toString() == "Test Pad") slot = d.toMap()["slot"].toInt();
        }
        QVERIFY(slot >= GamePads::firstSlot);

        Machine machine;
        machine.installAros();
        machine.setGameDevice2(slot);
        const auto joydat = [&] { return machine.core()->controlPort2.getInfo().joydat; };

        auto *stick = SDL_OpenJoystick(id);
        QVERIFY(stick);
        SDL_SetJoystickVirtualAxis(stick, SDL_GAMEPAD_AXIS_LEFTX, 32767);
        QTRY_COMPARE((pads.poll(), joydat() & 3), 3);
        SDL_SetJoystickVirtualAxis(stick, SDL_GAMEPAD_AXIS_LEFTX, 0);
        QTRY_COMPARE((pads.poll(), joydat() & 3), 0);

        // The fire button pulls down a line of CIA A
        const auto fire = [&] { pads.poll(); return (machine.core()->ciaA.getInfo().portA.port & 0x80) == 0; };
        QVERIFY(!fire());
        SDL_SetJoystickVirtualButton(stick, SDL_GAMEPAD_BUTTON_SOUTH, true);
        QTRY_VERIFY(fire());
        SDL_SetJoystickVirtualButton(stick, SDL_GAMEPAD_BUTTON_SOUTH, false);
        QTRY_VERIFY(!fire());

        SDL_CloseJoystick(stick);
        SDL_DetachVirtualJoystick(id);
        QTRY_VERIFY((pads.poll(), connected() == before));

        // Devices without a stick are ignored
        desc.type = SDL_JOYSTICK_TYPE_UNKNOWN;
        desc.naxes = 1;
        desc.nbuttons = 2;
        const auto keyboard = SDL_AttachVirtualJoystick(&desc);
        QTest::qWait(50);
        pads.poll();
        QCOMPARE(connected(), before);
        SDL_DetachVirtualJoystick(keyboard);
        pads.poll();
    }

    void driveSounds()
    {
        for (const QString name : { "insert", "eject", "drive_head", "hdr_click" }) {
            QFile file(":/sounds/" + name + ".aiff");
            QVERIFY(file.open(QIODevice::ReadOnly));
            const auto data = file.readAll();
            double rate = 0;
            const auto samples = AudioOutput::readAiff({ data.begin(), data.end() }, rate);
            QVERIFY(samples.size() > 500);
            QVERIFY(rate >= 8000 && rate <= 96000);
            const auto [low, high] = std::minmax_element(samples.begin(), samples.end());
            QVERIFY(*low >= -1 && *high <= 1 && *high - *low > 0.01f);
        }
        double rate = 0;
        QVERIFY(AudioOutput::readAiff({ 'F', 'O', 'R', 'M', 0, 0 }, rate).empty());
    }

    void imageFiles_data()
    {
        QTest::addColumn<int>("type");
        for (int i = 0; i <= 4; i++) QTest::newRow(qPrintable(imageSuffix(ImageType(i)))) << i;
    }

    void imageFiles()
    {
        QFETCH(int, type);

        // More than 256 colors, and an odd size
        QImage image(331, 127, QImage::Format_RGBA8888);
        for (int y = 0; y < image.height(); y++) {
            for (int x = 0; x < image.width(); x++) image.setPixelColor(x, y, QColor(x * 255 / 330, y * 2, (x + y) & 0xFF));
        }
        const QString path = home->filePath("image." + imageSuffix(ImageType(type)));
        QVERIFY(saveImage(image, path, ImageType(type)));
        const QImage copy = QImageReader(path).read();
        QCOMPARE(copy.size(), image.size());

        int worst = 0;
        for (int y = 0; y < image.height(); y++) {
            for (int x = 0; x < image.width(); x++) {
                const auto a = image.pixelColor(x, y), b = copy.pixelColor(x, y);
                worst = std::max({ worst, std::abs(a.red() - b.red()), std::abs(a.green() - b.green()) });
            }
        }
        const bool lossy = ImageType(type) == ImageType::GIF || ImageType(type) == ImageType::JPG;
        QVERIFY2(worst <= (lossy ? 60 : 0), qPrintable(QString::number(worst)));
    }

    void gifWithFewColors()
    {
        // Long runs stress the code table of the compressor
        QImage image(716, 566, QImage::Format_RGBA8888);
        image.fill(QColor(0, 0x55, 0xAA));
        for (int i = 0; i < 566; i++) image.setPixelColor(i, i, Qt::white);
        const QString path = home->filePath("few.gif");
        QVERIFY(saveImage(image, path, ImageType::GIF));
        const QImage copy = QImageReader(path).read();
        QCOMPARE(copy.convertToFormat(QImage::Format_RGB32), image.convertToFormat(QImage::Format_RGB32));
    }

    void displayModes()
    {
        const auto monitor = [](const QJsonArray &modes) {
            return QJsonObject { { "name", "DP-1" }, { "width", 1920 }, { "height", 1200 }, { "refreshRate", 59.95 },
                                 { "x", 0 }, { "y", 0 }, { "scale", 1.25 }, { "availableModes", modes } };
        };
        const auto good = monitor({ "1920x1200@59.95Hz", "1920x1080@60.00Hz", "1280x720@50.00Hz", "1920x1080@50.00Hz", "720x576@50.00Hz" });
        const QString mode = DisplayMode::findMode(good);
        QVERIFY2(mode.startsWith("1920x1080@50"), qPrintable(mode));
        QVERIFY(DisplayMode::findMode(monitor({ "1920x1200@59.95Hz", "1920x1080@60.00Hz" })).isEmpty());

        for (const bool lua : { true, false }) {
            const QString command = DisplayMode::command(good, mode, lua).join(' ');
            QVERIFY(command.contains("DP-1") && command.contains(mode) && command.contains("1.25"));
        }
    }

    void snapshotsAndWorkspaces()
    {
        Machine machine;
        machine.installAros();
        QSignalSpy failures(&machine, &Machine::failed);
        QTest::qWait(300);

        QVERIFY(machine.takeSnapshot());
        QTRY_COMPARE(machine.snapshots().size(), 1);
        const auto frame = machine.core()->agnus.getInfo().frame;
        QTest::qWait(300);
        QTRY_VERIFY(machine.core()->agnus.getInfo().frame > frame + 5);
        const auto later = machine.core()->agnus.getInfo().frame;
        QVERIFY(machine.restoreSnapshot());
        QVERIFY(machine.core()->agnus.getInfo().frame < later);

        const QUrl file = QUrl::fromLocalFile(home->filePath("state.vasnap"));
        machine.saveSnapshot(file);
        QVERIFY(QFileInfo(file.toLocalFile()).size() > 1000);
        machine.loadSnapshot(file);
        QVERIFY(machine.powered());

        // The number of snapshots is limited
        for (int i = 0; i < 18; i++) machine.takeSnapshot();
        QTRY_COMPARE(machine.snapshots().size(), 16);
        machine.deleteSnapshot(0);
        QCOMPARE(machine.snapshots().size(), 15);

        // A workspace contains the configuration and the disks
        QVERIFY(machine.newDisk(0, 1, 0, "Work"));
        QTRY_VERIFY(machine.drives()[0].toMap()["hasDisk"].toBool());
        machine.setOption("AUD.VOLL", 23);
        const QUrl folder = QUrl::fromLocalFile(home->filePath("Test.vamiga"));
        machine.saveWorkspace(folder);
        QTRY_VERIFY(QFile::exists(folder.toLocalFile() + "/config.retrosh"));
        QCOMPARE(failures.count(), 0);

        Machine other;
        QSignalSpy otherFailures(&other, &Machine::failed);
        other.openWorkspace(folder);
        QTRY_COMPARE(other.option("AUD.VOLL"), 23);
        QTRY_VERIFY(other.drives()[0].toMap()["hasDisk"].toBool());
        QTRY_VERIFY(other.hasRom());
        QCOMPARE(otherFailures.count(), 0);
    }

    void newDisksAndExport()
    {
        QDir(home->path()).mkdir("files");
        {   QFile file(home->filePath("files/hello.txt")); QVERIFY(file.open(QIODevice::WriteOnly)); file.write("Hello Amiga"); }
        const auto files = QUrl::fromLocalFile(home->filePath("files"));

        Machine machine;
        machine.installAros();
        QSignalSpy failures(&machine, &Machine::failed);
        QVERIFY(machine.newDisk(0, 2, 2, "Export", files));
        QTRY_VERIFY(machine.drives()[0].toMap()["hasDisk"].toBool());

        DiskExporter exporter;
        QVERIFY(exporter.open(&machine, 0, false));
        QVERIFY(exporter.formats().contains("ADF") && exporter.formats().contains("Folder"));
        QCOMPARE(exporter.fileName("ADF"), QString("Export.adf"));
        const auto adf = QUrl::fromLocalFile(home->filePath("Export.adf"));
        QCOMPARE(exporter.save("ADF", adf), QString());
        QCOMPARE(QFileInfo(adf.toLocalFile()).size(), 901120);
        QVERIFY(machine.unsavedFloppies(0).isEmpty());
        QVERIFY(Preferences::instance().recent("export0").contains(adf.toLocalFile()));

        QDir(home->path()).mkdir("out");
        QCOMPARE(exporter.save("Folder", QUrl::fromLocalFile(home->filePath("out"))), QString());
        QDirIterator it(home->filePath("out"), { "hello.txt" }, QDir::Files, QDirIterator::Subdirectories);
        QVERIFY(it.hasNext());
        QFile copy(it.next());
        QVERIFY(copy.open(QIODevice::ReadOnly));
        QCOMPARE(copy.readAll(), QByteArray("Hello Amiga"));

        machine.setWriteProtected(0, true);
        QTRY_VERIFY(machine.drives()[0].toMap()["writeProtected"].toBool());
        QCOMPARE(failures.count(), 0);
    }

    void hardDrives()
    {
        Machine machine;
        machine.installAros();
        QSignalSpy failures(&machine, &Machine::failed);

        QVERIFY(machine.newHardDrive(0, 512, 1, 32, 2, "System"));
        if (failures.count()) qWarning() << failures.first();
        QCOMPARE(failures.count(), 0);
        QVERIFY(machine.hardDrives()[0].toMap()["connected"].toBool());
        const auto geometry = machine.geometry(0);
        QCOMPARE(geometry["bytes"].toLongLong(), 512 * 32 * 512);
        QVERIFY(!geometry["choices"].toList().isEmpty());
        QVERIFY(machine.changeGeometry(0, 256, 2, 32));
        QCOMPARE(machine.geometry(0)["h"].toInt(), 2);

        DiskExporter exporter;
        QVERIFY(exporter.open(&machine, 0, true));
        const auto hdf = QUrl::fromLocalFile(home->filePath("System.hdf"));
        QCOMPARE(exporter.save("HDF", hdf), QString());
        exporter.close();
        QCOMPARE(QFileInfo(hdf.toLocalFile()).size(), 512 * 32 * 512);

        machine.detachHardDrive(0);
        QVERIFY(!machine.hardDrives()[0].toMap()["connected"].toBool());
        machine.attachHardDrive(0, hdf);
        QVERIFY(machine.hardDrives()[0].toMap()["connected"].toBool());
        QVERIFY(Preferences::instance().recent("hd").contains(hdf.toLocalFile()));
        QCOMPARE(failures.count(), 0);
    }

    void bundledRoms()
    {
        Machine machine;
        QSignalSpy failures(&machine, &Machine::failed);
        for (const QString name : { "aros-20260820", "aros-svn54705", "diagrom-20", "diagrom-13", "diagrom-121", "emutos-13",
                                    "kickslopstart-00-02-72", "aros-svn55696", "aros-20250219" }) {
            machine.powerOff();
            machine.installBundledRom(name);
            QVERIFY2(machine.romInfo(false)["installed"].toBool(), qPrintable(name));
        }
        QVERIFY(machine.romInfo(true)["installed"].toBool());
        machine.powerOff();
        machine.removeRom(true);
        QVERIFY(!machine.romInfo(true)["installed"].toBool());
        QCOMPARE(failures.count(), 0);
    }

    void factoryReset()
    {
        Machine machine;
        machine.installAros();
        Preferences::instance().set("View.StatusBar", false);
        machine.setOption("AUD.VOLL", 11);
        machine.savePage("audio");
        machine.factoryReset();
        QVERIFY(Preferences::instance().flag("View.StatusBar"));
        QVERIFY(machine.option("AUD.VOLL") != 11);
        QVERIFY(!machine.powered());
    }

    void waylandPointerLock()
    {
        if (QGuiApplication::platformName() != "wayland") QSKIP("Needs a Wayland session");

        QQuickWindow window;
        window.resize(320, 240);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto &lock = PointerLock::instance();
        QTRY_VERIFY(lock.constraints && lock.relativeManager && lock.inhibitManager);
        QVERIFY(lock.lock(&window));

        // A protocol error would terminate the application here
        QTest::qWait(500);
        lock.unlock();
        QTest::qWait(200);
        QVERIFY(!lock.isLocked());
    }
};

QTEST_MAIN(GuiTest)
#include "GuiTest.moc"
