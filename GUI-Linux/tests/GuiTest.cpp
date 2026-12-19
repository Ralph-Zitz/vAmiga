// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#include <QQuickWindow>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>
#include <linux/input-event-codes.h>
#include "VAmiga.h"
#include "AmigaScreen.h"
#include "KeyMap.h"
#include "Machine.h"
#include "MemoryModel.h"
#include "PointerLock.h"

using namespace vamiga;

class GuiTest : public QObject {

    Q_OBJECT

    std::unique_ptr<QTemporaryDir> home;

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
        QCOMPARE(machine.cpuState(14)["program"].toStringList().size(), 14);

        MemoryModel model;
        model.setProperty("machine", QVariant::fromValue(&machine));
        model.refresh(0xF80000 / 16, 0xF80000 / 16 + 40);
        const auto row = model.index(0xF80000 / 16, 0);
        QCOMPARE(row.data().toString(), "F80000");
        QCOMPARE(row.siblingAtColumn(1).data().toString().size(), 39);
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
