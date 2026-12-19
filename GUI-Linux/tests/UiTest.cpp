// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#include <QQuickItem>
#include <QQuickStyle>
#include <QTemporaryDir>
#include <QtTest>
#include <linux/input-event-codes.h>
#include "VAmiga.h"
#include "AmigaScreen.h"
#include "App.h"

using namespace vamiga;

// Operates the main window and the settings window like a user would do
class UiTest : public QObject {

    Q_OBJECT

    std::unique_ptr<QTemporaryDir> home;
    std::unique_ptr<App> app;
    QPointer<QQuickWindow> window;
    QPointer<Machine> machine;

    // Finds a visible and enabled control by its title. Items on top come first
    static QQuickItem *find(QQuickItem *root, const QString &text)
    {
        auto children = root->childItems();
        std::stable_sort(children.begin(), children.end(), [](auto *a, auto *b) { return a->z() < b->z(); });
        for (auto it = children.rbegin(); it != children.rend(); it++) {
            if (!(*it)->isVisible()) continue;
            if (auto *result = find(*it, text)) return result;
        }
        const bool button = root->property("pressed").isValid();
        if (button && root->isEnabled() && root->width() > 0 &&
            (root->property("text").toString() == text || root->property("tip").toString() == text)) return root;
        return nullptr;
    }

    static bool click(QQuickWindow *window, const QString &text)
    {
        QQuickItem *item = nullptr;
        const bool found = QTest::qWaitFor([&] { return (item = find(window->contentItem(), text)) != nullptr; }, 2000);
        if (!found) return false;
        QTest::qWait(30);
        QTest::mouseClick(window, Qt::LeftButton, {}, item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint());
        QTest::qWait(250);
        return true;
    }
    bool click(const QString &text) { return click(window, text); }

    QQuickWindow *settings()
    {
        for (auto *w : QGuiApplication::topLevelWindows()) {
            if (w->isVisible() && w->title().startsWith("Settings")) return qobject_cast<QQuickWindow *>(w);
        }
        return nullptr;
    }
    QVariantMap df(int nr) const { return machine->drives()[nr].toMap(); }
    QVariantMap hd(int nr) const { return machine->hardDrives()[nr].toMap(); }
    static int windows()
    {
        int count = 0;
        for (auto *w : QGuiApplication::topLevelWindows()) count += w->isVisible() && w->title().contains("vAmiga");
        return count;
    }

private Q_SLOTS:

    void initTestCase()
    {
        QQuickStyle::setStyle("Fusion");
        QGuiApplication::setQuitOnLastWindowClosed(false);
    }

    void init()
    {
        home = std::make_unique<QTemporaryDir>();
        for (const char *name : { "XDG_DATA_HOME", "XDG_CONFIG_HOME", "XDG_PICTURES_DIR" }) qputenv(name, home->path().toUtf8());
        Preferences::instance().load();
        app = std::make_unique<App>(false);
        window = app->newWindow();
        machine = window->findChild<Machine *>();
        QVERIFY(QTest::qWaitForWindowActive(window));
        machine->installAros();
        QTRY_VERIFY(machine->running());
        QTest::qWait(100);
    }

    void cleanup()
    {
        QList<QWindow *> mains;
        for (auto *w : QGuiApplication::topLevelWindows()) if (w->findChild<Machine *>()) mains.append(w);
        qDeleteAll(mains);
        app.reset();
    }

    void floppyMenu()
    {
        QVERIFY(click("Df0"));
        QVERIFY(click("New…"));
        QVERIFY(click("Insert"));
        QTRY_VERIFY(df(0)["hasDisk"].toBool());
        QCOMPARE(df(0)["name"].toString(), QString("Empty"));
        machine->core()->df[0]->setFlag(DiskFlags::MODIFIED, true);
        QVERIFY(!machine->unsavedFloppies(0).isEmpty());

        // The user changes their mind ...
        QVERIFY(click("Df0"));
        QVERIFY(click("Eject"));
        QVERIFY(click("Cancel"));
        QVERIFY(df(0)["hasDisk"].toBool());

        // ... twice
        QVERIFY(click("Df0"));
        QVERIFY(click("Eject"));
        QVERIFY(click("Eject"));
        QTRY_VERIFY(!df(0)["hasDisk"].toBool());
    }

    void hardDriveDialogs()
    {
        // Two questions may be asked in a row before the dialog opens
        QMetaObject::invokeMethod(window, "newHardDrive", Q_ARG(QVariant, 0));
        QVERIFY(click("Proceed"));
        QVERIFY(click("Attach"));
        QTRY_VERIFY(hd(0)["hasDisk"].toBool());

        machine->core()->hd[0]->setFlag(DiskFlags::MODIFIED, true);
        QVERIFY(click("Hd0"));
        QVERIFY(click("Detach"));
        QVERIFY(click("Detach"));
        if (machine->powered()) QVERIFY(click("Proceed"));
        QTRY_VERIFY(!hd(0)["connected"].toBool());
        QTRY_VERIFY(!find(window->contentItem(), "Hd0"));
    }

    void shortcutsAndFullscreen()
    {
        QTest::keyClick(window, Qt::Key_P, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_VERIFY(!machine->running());
        QTest::keyClick(window, Qt::Key_P, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_VERIFY(machine->running());

        QTest::keyClick(window, Qt::Key_F, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_COMPARE(window->visibility(), QWindow::FullScreen);
        QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, {}, KEY_ESC + 8, 0, 0);
        QCoreApplication::sendEvent(window, &escape);
        QTRY_VERIFY(window->visibility() != QWindow::FullScreen);
    }

    void toolBar()
    {
        QVERIFY(click("Pause"));
        QTRY_VERIFY(!machine->running());
        QMetaObject::invokeMethod(window, "customizeToolBar");
        QTest::qWait(200);
        QVERIFY(click("Remove"));       // The last item
        QVERIFY(!Preferences::instance().text("View.ToolBarItems").contains("controls"));
        QVERIFY(click("+ Controls"));
        QVERIFY(Preferences::instance().text("View.ToolBarItems").endsWith("controls"));
        QVERIFY(click("Close"));
    }

    void snapshotViewer()
    {
        machine->takeSnapshot();
        QTRY_COMPARE(machine->snapshots().size(), 1);
        QMetaObject::invokeMethod(window, "browseSnapshots");
        QTRY_VERIFY(!machine->running());
        QVERIFY(click("Restore"));
        QTRY_VERIFY(machine->running());
        QMetaObject::invokeMethod(window, "browseSnapshots");
        QVERIFY(click("Delete"));
        QCOMPARE(machine->snapshots().size(), 0);
        QVERIFY(click("Close"));
        QTRY_VERIFY(machine->running());
    }

    void settingsWindow()
    {
        QMetaObject::invokeMethod(window, "showSettings", Q_ARG(QVariant, "general"));
        QTRY_VERIFY(settings());
        auto *dialog = settings();
        QVERIFY(QTest::qWaitForWindowActive(dialog));

        auto &prefs = Preferences::instance();
        QVERIFY(!prefs.flag("General.FullscreenKeepAspectRatio"));
        QVERIFY(click(dialog, "Keep aspect ratio"));
        QVERIFY(prefs.flag("General.FullscreenKeepAspectRatio"));

        // Every page must load
        for (const QString page : { "Captures", "Devices", "Summary", "ROMs", "Hardware", "Memory", "Peripherals", "Performance",
                                    "Compatibility", "Audio", "Video", "Server" }) {
            QVERIFY2(click(dialog, page), qPrintable(page));
            QVERIFY(dialog->title().endsWith(page));
        }

        // Record a key
        QVERIFY(click(dialog, "Controls"));
        QVERIFY(click(dialog, "Space"));
        QKeyEvent press(QEvent::KeyPress, Qt::Key_M, {}, KEY_M + 8, 0, 0, "m");
        QCoreApplication::sendEvent(dialog, &press);
        QTRY_COMPARE(prefs.keyName(1, 4), QString("M"));
        QCOMPARE(prefs.keysetAction(1, KEY_M), 4);

        // Options of the machine are only kept on request
        QVERIFY(click(dialog, "Compatibility"));
        const auto before = machine->option("CIA.TODBUG", 0);
        QVERIFY(click(dialog, "Emulate TOD bug"));
        QVERIFY(machine->option("CIA.TODBUG", 0) != before);
        QVERIFY(click(dialog, "Save as Default"));
        QVERIFY(VAmiga::defaults.get(Opt::CIA_TODBUG, 1) != before);
        QVERIFY(click(dialog, "Revert to…"));
        QVERIFY(click(dialog, "Standard Settings"));
        QCOMPARE(machine->option("CIA.TODBUG", 0), before);

        // Powering off unlocks the options of the hardware
        QVERIFY(click(dialog, "Memory"));
        QVERIFY(click(dialog, "Power Off"));
        QVERIFY(click("Proceed"));
        QTRY_VERIFY(!machine->powered());
    }

    void screenshots()
    {
        if (QGuiApplication::platformName() == "offscreen") QSKIP("Needs a graphics card");

        // DiagROM shows a colorful picture soon
        machine->powerOff();
        machine->installBundledRom("diagrom-13");
        QTest::qWait(4000);

        auto &prefs = Preferences::instance();
        for (int source = 0; source < 3; source++) {

            prefs.set("Cap.ScreenshotSource", source);
            QTest::keyClick(window, Qt::Key_3, Qt::ControlModifier | Qt::ShiftModifier);
            QTRY_COMPARE_WITH_TIMEOUT(app->screenshots().size(), source + 1, 1000);
            const QImage image(QUrl(app->screenshots().last()).toLocalFile());
            QVERIFY(image.width() >= 300 && image.height() >= 200);

            QSet<QRgb> colors;
            for (int y = 0; y < image.height(); y += 2) {
                for (int x = 0; x < image.width(); x++) colors.insert(image.pixel(x, y));
            }
            qInfo() << "source" << source << image.size() << "colors" << colors.size();
            QVERIFY(colors.size() > 3);
            if (qEnvironmentVariableIsSet("KEEP")) image.save(qEnvironmentVariable("KEEP") + QString("/source%1.png").arg(source));
        }

        // Cut out a part
        prefs.set("Cap.ScreenshotSource", 0);
        prefs.set("Cap.ScreenshotCutout", 3);
        prefs.set("Cap.ScreenshotWidth", 320);
        prefs.set("Cap.ScreenshotHeight", 200);
        QTest::keyClick(window, Qt::Key_3, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_COMPARE(app->screenshots().size(), 4);
        QCOMPARE(QImage(QUrl(app->screenshots().last()).toLocalFile()).size(), QSize(320, 200));
    }

    void redrawingStopsInPauseMode()
    {
        if (QGuiApplication::platformName() == "offscreen") QSKIP("Needs a graphics card");

        auto *display = window->findChild<AmigaScreen *>();
        machine->toggleRun();
        QTest::qWait(1000);
        display->measureFps();
        QTest::qWait(1000);
        QVERIFY(display->measureFps() < 2);

        // Screenshots must work nevertheless
        QTest::keyClick(window, Qt::Key_3, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_COMPARE_WITH_TIMEOUT(app->screenshots().size(), 1, 1500);

        machine->toggleRun();
        QTest::qWait(500);
        display->measureFps();
        QTest::qWait(1000);
        QVERIFY(display->measureFps() > 30);
    }

    void severalWindows()
    {
        QCOMPARE(windows(), 1);
        QTest::keyClick(window, Qt::Key_N, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_COMPARE(windows(), 2);

        // The second machine is not affected
        machine->newDisk(0, 1, 0, "Work");
        QTRY_VERIFY(df(0)["hasDisk"].toBool());
        machine->core()->df[0]->setFlag(DiskFlags::MODIFIED, true);

        // Closing must not lose a disk
        window->close();
        QTest::qWait(200);
        QCOMPARE(windows(), 2);
        QVERIFY(click("Cancel"));
        window->close();
        QVERIFY(click("Close"));
        QTRY_COMPARE(windows(), 1);
    }
};

int main(int argc, char *argv[])
{
    // Desktop integration must not influence the look of the controls
    qputenv("QT_QPA_PLATFORMTHEME", "");
    QGuiApplication application(argc, argv);
    if (QGuiApplication::platformName() != "offscreen") QQuickWindow::setGraphicsApi(QSGRendererInterface::Vulkan);
    UiTest test;
    const int result = QTest::qExec(&test, argc, argv);
    GamePads::instance().shutDown();
    return result;
}
#include "UiTest.moc"
