// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#include <QClipboard>
#include <QMimeData>
#include <QQuickItem>
#include <QQuickStyle>
#include <QTemporaryDir>
#include <QtTest>
#include <array>
#include <cmath>
#include <linux/input-event-codes.h>
#include "VAmiga.h"
#include "AmigaScreen.h"
#include "App.h"
#include "Chart.h"
#include "RtgPicture.h"
#include <QVulkanInstance>
#include <QOffscreenSurface>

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
    static QQuickWindow *titled(const QString &title)
    {
        for (auto *w : QGuiApplication::topLevelWindows()) {
            if (w->isVisible() && w->title().startsWith(title)) return qobject_cast<QQuickWindow *>(w);
        }
        return nullptr;
    }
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

        // The MIDI menus are only shown if they are needed
        QVERIFY(click(dialog, "Peripherals"));
        const auto midiMenus = [&] {
            int count = 0;
            std::function<void(QQuickItem *)> visit = [&](QQuickItem *item) {
                if (QString(item->metaObject()->className()).startsWith("MidiCombo") && item->isVisible()) count++;
                for (auto *child : item->childItems()) visit(child);
            };
            visit(dialog->contentItem());
            return count;
        };
        QCOMPARE(midiMenus(), 0);
        machine->setOption("SER.DEVICE", 5);
        QTRY_COMPARE(midiMenus(), 2);
        machine->setOption("SER.DEVICE", 0);
        QTRY_COMPARE(midiMenus(), 0);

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

    // Compares the output of the GPU with the expected colors in all formats
    void cardFormats()
    {
        QRhiGles2InitParams params;
        params.format.setVersion(4, 3);
        params.format.setProfile(QSurfaceFormat::CoreProfile);
        const std::unique_ptr<QOffscreenSurface> surface(QRhiGles2InitParams::newFallbackSurface(params.format));
        params.fallbackSurface = surface.get();
        const std::unique_ptr<QRhi> rhi(QRhi::create(QRhi::OpenGLES2, &params));
        if (!rhi || !rhi->isFeatureSupported(QRhi::Compute)) QSKIP("OpenGL 4.3 is not available");
        QVERIFY(rhi);

        const std::unique_ptr<QRhiTexture> texture(rhi->newTexture(QRhiTexture::RGBA8, { 333, 222 }, 1,
                                                                   QRhiTexture::RenderTarget | QRhiTexture::UsedAsTransferSource));
        QVERIFY(texture->create());
        const std::unique_ptr<QRhiTextureRenderTarget> target(rhi->newTextureRenderTarget({ texture.get() }));
        const std::unique_ptr<QRhiRenderPassDescriptor> pass(target->newCompatibleRenderPassDescriptor());
        target->setRenderPassDescriptor(pass.get());
        QVERIFY(target->create());

        RtgPicture picture;
        picture.build(rhi.get(), target.get());

        for (long format = long(RtgFormat::PLANAR4); format <= RtgFormatEnum::maxVal; format++) {

            RtgFrame frame;
            frame.nr = 1;
            frame.mode.width = 136;
            frame.mode.height = 100;
            frame.mode.repeat = 2;
            frame.mode.format = RtgFormat(format);
            frame.rowBytes = rtgBytes(frame.mode.format, frame.mode.width);
            frame.data.resize(size_t(frame.rowBytes * frame.mode.rows()));
            for (size_t i = 0; i < frame.data.size(); i++) frame.data[i] = u8(i * 2654435761u >> 13);
            for (u32 i = 0; i < 256; i++) frame.palette[i] = 0xFF000000 | (i * 40503u & 0xFFFFFF);

            // The rows are passed on in two parts
            frame.changes = { { 0, 20 }, { 20, 30 } };

            // The mouse pointer sticks out of the picture on the right
            frame.cursor.visible = true;
            frame.cursor.x = 120;
            frame.cursor.y = 33;
            frame.cursor.size = 32;
            frame.cursor.invert = true;
            frame.cursor.color = { 0, 0xFF112233, 0xFFAABBCC };
            for (size_t i = 0; i < 4096; i++) frame.cursor.pixels[i] = u8((i % 64 + i / 64) % 4);

            QRhiCommandBuffer *cb = nullptr;
            QRhiReadbackResult result;
            QCOMPARE(rhi->beginOffscreenFrame(&cb), QRhi::FrameOpSuccess);
            picture.convert(cb, frame);
            auto *batch = rhi->nextResourceUpdateBatch();
            batch->readBackTexture(QRhiReadbackDescription(picture.texture()), &result);
            cb->resourceUpdate(batch);
            picture.draw(cb, target.get(), false);
            rhi->endOffscreenFrame();
            QCOMPARE(result.pixelSize, QSize(136, 100));
            QCOMPARE(picture.squareSize(), QSize(272, 100));

            for (int y = 0; y < 100; y++) {
                for (int x = 0; x < 136; x++) {

                    const u8 *row = frame.data.data() + y / 2 * frame.rowBytes;
                    const auto rgb = [](int r, int g, int b) { return std::array<double, 3> { double(r), double(g), double(b) }; };
                    const auto entry = [&](u32 c) { return rgb(int(c & 255), int(c >> 8 & 255), int(c >> 16 & 255)); };
                    const auto bits = [&](int v, int r, int g) {
                        return std::array<double, 3> { (v >> r & 31) * 255 / 31.0, (v >> 5 & ((1 << g) - 1)) * 255.0 / ((1 << g) - 1), (v & 31) * 255 / 31.0 };
                    };
                    const int le = row[2 * x] | row[2 * x + 1] << 8, be = row[2 * x] << 8 | row[2 * x + 1];
                    std::array<double, 3> color;
                    switch (frame.mode.format) {
                        case RtgFormat::PLANAR4: {
                            u32 index = 0;
                            for (int i = 0; i < 4; i++) index |= u32(row[x / 8 * 4 + i] >> (7 - x % 8) & 1) << i;
                            color = entry(frame.palette[index]);
                            break;
                        }
                        case RtgFormat::CLUT8:    color = entry(frame.palette[row[x]]); break;
                        case RtgFormat::RGB15_LE: color = bits(le, 10, 5); break;
                        case RtgFormat::RGB16_LE: color = bits(le, 11, 6); break;
                        case RtgFormat::RGB15_BE: color = bits(be, 10, 5); break;
                        case RtgFormat::RGB16_BE: color = bits(be, 11, 6); break;
                        case RtgFormat::BGR24:    color = rgb(row[3 * x + 2], row[3 * x + 1], row[3 * x]); break;
                        case RtgFormat::RGB24:    color = rgb(row[3 * x], row[3 * x + 1], row[3 * x + 2]); break;
                        case RtgFormat::BGRA32:   color = rgb(row[4 * x + 2], row[4 * x + 1], row[4 * x]); break;
                        default:                  color = rgb(row[4 * x + 1], row[4 * x + 2], row[4 * x + 3]); break;
                    }
                    if (x >= 120 && y >= 33 && y < 65) {
                        const int value = (x - 120 + y - 33) % 4;
                        if (value == 1) for (auto &c : color) c = 255 - c;
                        if (value > 1) color = entry(frame.cursor.color[size_t(value - 1)]);
                    }
                    for (int c = 0; c < 3; c++) {
                        const double value = u8(result.data[(y * 136 + x) * 4 + c]);
                        if (std::abs(value - color[size_t(c)]) > 1.01) {
                            QFAIL(qPrintable(QString("Format %1, pixel (%2,%3), channel %4: %5 instead of %6")
                                             .arg(format).arg(x).arg(y).arg(c).arg(value).arg(color[size_t(c)])));
                        }
                    }
                }
            }
        }
    }

    // Configures the virtual card and reads the Rom of its driver
    void virtualCard()
    {
        auto *core = machine->core().get();
        const auto cpu = core->get(Opt::CPU_REVISION), fast = core->get(Opt::MEM_FAST_RAM);

        machine->powerOff();
        QTRY_VERIFY(!machine->powered());
        machine->setOption("MEM.FAST_RAM", 8192);
        machine->setOption("RTG.CARD", 2);
        machine->setOption("RTG.VRAM", 128);
        machine->setOption("CPU.REVISION", 2);
        QTRY_VERIFY(!machine->property("cardProblem").toString().isEmpty());
        machine->setOption("CPU.REVISION", 3);
        QTRY_VERIFY(machine->property("cardProblem").toString().isEmpty());

        machine->togglePower();
        machine->setOption("AMIGA.WARP_MODE", 2);
        QTRY_VERIFY_WITH_TIMEOUT(core->rtgCard.getInfo().mapped && core->rtgCard.getInfo().regAddr, 60000);
        machine->setOption("AMIGA.WARP_MODE", 1);

        const auto info = core->rtgCard.getInfo();
        QCOMPARE(info.vramSize, 128 * 1024 * 1024);
        QVERIFY(info.memAddr >= 0x1000000 && !info.active);

        machine->powerOff();
        QTRY_VERIFY(!machine->powered());
        machine->setOption("RTG.CARD", 0);
        machine->setOption("RTG.VRAM", 64);
        machine->setOption("CPU.REVISION", int(cpu));
        machine->setOption("MEM.FAST_RAM", int(fast));
        machine->togglePower();
        QTRY_VERIFY(machine->powered());
    }

    // Adds the memory of an accelerator card to an A1200
    void acceleratorRam()
    {
        auto *core = machine->core().get();
        const auto cpu = core->get(Opt::CPU_REVISION), model = core->get(Opt::MOBO_MODEL);
        const auto problem = [&] { return machine->property("z3RamProblem").toString(); };

        machine->powerOff();
        QTRY_VERIFY(!machine->powered());
        machine->setOption("MOBO.MODEL", int(MotherboardModel::A500));
        machine->setOption("CPU.REVISION", int(CPURev::M68030));
        QTRY_VERIFY(problem().isEmpty());
        machine->setOption("MEM.Z3_RAM", 16384);
        QTRY_VERIFY(problem().contains("A1200"));
        machine->setOption("MOBO.MODEL", int(MotherboardModel::A1200));
        QTRY_VERIFY(problem().isEmpty());
        QCOMPARE(machine->property("z3RamName").toString(), "Accelerator RAM");
        machine->setOption("CPU.REVISION", int(CPURev::M68EC020));
        QTRY_VERIFY(problem().contains("processor"));
        machine->setOption("CPU.REVISION", int(CPURev::M68030));
        QTRY_VERIFY(problem().isEmpty());

        // The Rom must find the RAM
        const auto source = [&] { return core->mem.debugger.getMemSrc(Accessor::CPU, 0x40000000); };
        machine->togglePower();
        machine->setOption("AMIGA.WARP_MODE", 2);
        QTRY_VERIFY_WITH_TIMEOUT(source() == MemSrc::ZOR3, 60000);
        machine->setOption("AMIGA.WARP_MODE", 1);
        machine->powerOff();
        QTRY_VERIFY(!machine->powered());

        machine->setOption("MEM.Z3_RAM", 0);
        machine->setOption("MOBO.MODEL", int(model));
        machine->setOption("CPU.REVISION", int(cpu));
        machine->togglePower();
        QTRY_VERIFY(machine->powered());
    }

    // Checks that converting the modified areas yields the same picture as starting over
    void cardChanges()
    {
        QRhiGles2InitParams params;
        params.format.setVersion(4, 3);
        params.format.setProfile(QSurfaceFormat::CoreProfile);
        const std::unique_ptr<QOffscreenSurface> surface(QRhiGles2InitParams::newFallbackSurface(params.format));
        params.fallbackSurface = surface.get();
        const std::unique_ptr<QRhi> gl(QRhi::create(QRhi::OpenGLES2, &params));

        QVulkanInstance instance;
        std::unique_ptr<QRhi> vulkan;
        if (QGuiApplication::platformName() != "offscreen") {
            instance.setExtensions(QRhiVulkanInitParams::preferredInstanceExtensions());
            QRhiVulkanInitParams vkParams;
            vkParams.inst = &instance;
            if (instance.create()) vulkan.reset(QRhi::create(QRhi::Vulkan, &vkParams));
        }
        auto *rhi = vulkan ? vulkan.get() : gl.get();
        if (!rhi || !rhi->isFeatureSupported(QRhi::Compute)) QSKIP("The GPU is not available");

        const std::unique_ptr<QRhiTexture> texture(rhi->newTexture(QRhiTexture::RGBA8, { 333, 222 }, 1,
                                                                   QRhiTexture::RenderTarget));
        QVERIFY(texture->create());
        const std::unique_ptr<QRhiTextureRenderTarget> target(rhi->newTextureRenderTarget({ texture.get() }));
        const std::unique_ptr<QRhiRenderPassDescriptor> pass(target->newCompatibleRenderPassDescriptor());
        target->setRenderPassDescriptor(pass.get());
        QVERIFY(target->create());

        u32 seed = 1;
        const auto random = [&](int n) { seed = seed * 1664525 + 1013904223; return int((seed >> 8) % u32(n)); };
        RtgPicture partial, complete;
        partial.build(rhi, target.get());
        complete.build(rhi, target.get());
        RtgFrame frame;
        int reduced = 0;

        for (int round = 0; round < 400; round++) {

            frame.nr++;
            frame.changes.clear();
            const bool restart = round % 25 == 0;
            if (restart) {
                frame.mode.format = RtgFormat(1 + random(int(RtgFormatEnum::maxVal)));
                frame.mode.width = 8 * (1 + random(40));
                frame.mode.height = 1 + random(600);
                frame.mode.repeat = 1 + random(2);
                frame.rowBytes = rtgBytes(frame.mode.format, frame.mode.width);
                frame.data.assign(size_t(frame.rowBytes * frame.mode.rows()), 0);
                frame.changes = { { 0, frame.mode.rows() } };
            } else if (random(3)) {
                for (int row = random(60), i = random(40); i > 0 && row < frame.mode.rows(); i--, row += 1 + random(80)) {
                    const int count = std::min(1 + random(5), frame.mode.rows() - row);
                    frame.changes.push_back({ row, count });
                    row += count;
                }
            }
            for (const auto &[first, count, addr] : frame.changes) {
                for (isize i = first * frame.rowBytes; i < (first + count) * frame.rowBytes; i++) frame.data[size_t(i)] = u8(random(256));
            }
            if (restart || random(10) == 0) for (auto &color : frame.palette) color = 0xFF000000 | u32(random(1 << 24));
            if (random(2)) {
                auto &cursor = frame.cursor;
                cursor.visible = random(4);
                cursor.size = random(2) ? 32 : 64;
                cursor.x = random(frame.mode.width + 80) - 60;
                cursor.y = random(frame.mode.height + 80) - 60;
                cursor.invert = random(2);
                for (auto &color : cursor.color) color = u32(random(1 << 24));
                if (random(4) == 0) for (auto &pixel : cursor.pixels) pixel = u8(random(4));
            }

            // The second picture is created from scratch
            auto all = frame;
            all.fresh = true;
            all.changes = { { 0, frame.mode.rows() } };
            QRhiCommandBuffer *cb = nullptr;
            QRhiReadbackResult result[2];
            QCOMPARE(rhi->beginOffscreenFrame(&cb), QRhi::FrameOpSuccess);
            partial.convert(cb, frame);
            complete.convert(cb, all);
            auto *batch = rhi->nextResourceUpdateBatch();
            batch->readBackTexture(QRhiReadbackDescription(partial.texture()), &result[0]);
            batch->readBackTexture(QRhiReadbackDescription(complete.texture()), &result[1]);
            cb->resourceUpdate(batch);
            rhi->endOffscreenFrame();
            QVERIFY(!result[0].data.isEmpty());
            QVERIFY2(result[0].data == result[1].data, qPrintable(QString("Round %1").arg(round)));
            QVERIFY(partial.convertedAreas().size() <= 16);
            reduced += partial.convertedAreas() != complete.convertedAreas();
        }
        QVERIFY(reduced > 200);
    }

    // Lets the GPU fetch rows from the video memory on its own
    void cardUpload()
    {
        if (QGuiApplication::platformName() == "offscreen") QSKIP("Vulkan needs a window system");
        QVulkanInstance instance;
        instance.setExtensions(QRhiVulkanInitParams::preferredInstanceExtensions());
        if (!instance.create()) QSKIP("Vulkan is not available");
        QRhiVulkanInitParams params;
        params.inst = &instance;
        const std::unique_ptr<QRhi> rhi(QRhi::create(QRhi::Vulkan, &params));
        if (!rhi) QSKIP("Vulkan is not available");

        constexpr int width = 100, height = 60, size = 1 << 20;
        const auto storage = RtgUpload::create(rhi.get(), size);
        QVERIFY(storage && storage->ptr && storage->size == size && !storage->busy());
        for (int i = 0; i < size; i++) storage->ptr[i] = u8(u32(i) * 2654435761u >> 13);

        for (const auto &[format, bytes] : { std::pair(QRhiTexture::R8, 1), { QRhiTexture::RG8, 2 }, { QRhiTexture::RGBA8, 4 } }) {

            const std::unique_ptr<QRhiTexture> texture(rhi->newTexture(format, { width, height }, 1, QRhiTexture::UsedAsTransferSource));
            QVERIFY(texture->create());
            std::vector<u8> expected(size_t(width * height * bytes));

            // The first picture has a split screen and misses some rows. The last one has no valid pitch.
            for (int round = 0; round < 4; round++) {

                RtgFrame frame;
                frame.direct = true;
                frame.fresh = round == 0;
                frame.mode.pitch = round == 3 ? 4 * bytes : 128 * bytes;
                frame.rowBytes = width * bytes;
                if (round == 0) frame.changes = { { 0, 20, 4096 }, { 20, 30, 0 } };
                if (round == 1) frame.changes = { { 7, 1, 50000 }, { 50, 10, 300000 } };
                if (round == 2) frame.changes = { { 59, 1, size - frame.rowBytes } };
                if (round == 3) frame.changes = { { 10, 5, 8000 } };
                for (const auto &[first, count, addr] : frame.changes) {
                    for (int i = 0; i < count; i++) {
                        std::copy_n(storage->ptr + addr + i * frame.mode.pitch, frame.rowBytes, expected.begin() + (first + i) * frame.rowBytes);
                    }
                }

                QRhiCommandBuffer *cb = nullptr;
                QRhiReadbackResult result;
                QCOMPARE(rhi->beginOffscreenFrame(&cb), QRhi::FrameOpSuccess);
                storage->claim();
                QVERIFY(storage->busy());
                storage->record(cb, texture.get(), bytes, frame);
                QVERIFY(storage->busy());
                auto *batch = rhi->nextResourceUpdateBatch();
                batch->readBackTexture(QRhiReadbackDescription(texture.get()), &result);
                cb->resourceUpdate(batch);
                rhi->endOffscreenFrame();
                QVERIFY(!storage->busy());
                QCOMPARE(result.data.size(), qsizetype(expected.size()));
                QVERIFY(std::equal(expected.begin(), expected.end(), reinterpret_cast<const u8 *>(result.data.constData())));
            }
        }
    }

    // Lets the Picasso II+ draw a picture
    void graphicsCard()
    {
        if (QGuiApplication::platformName() == "offscreen") QSKIP("Needs a graphics card");

        auto *screen = window->findChild<AmigaScreen *>();
        auto *core = machine->core().get();

        machine->powerOff();
        QTRY_VERIFY(!machine->powered());
        machine->setOption("MEM.FAST_RAM", 8192);
        machine->setOption("RTG.CARD", 1);
        QTRY_VERIFY(!machine->property("cardProblem").toString().isEmpty());
        machine->setOption("MEM.FAST_RAM", 4096);
        QTRY_VERIFY(machine->property("cardProblem").toString().isEmpty());

        // With 4 MB, AROS places the card on top of the Fast RAM, where it is out of reach
        machine->setOption("MEM.FAST_RAM", 2048);
        machine->togglePower();
        machine->setOption("AMIGA.WARP_MODE", 2);
        QTRY_VERIFY_WITH_TIMEOUT(core->amiga.getInfo().frame > 1000, 60000);
        machine->setOption("AMIGA.WARP_MODE", 1);

        const auto info = core->rtgCard.getCachedInfo();
        QVERIFY(info.mapped && !info.active);
        QVERIFY(std::abs(screen->aspect() - 4.0 / 3.0) < 0.001);

        core->retroShell.press("debugger\n");
        const auto write = [&](char size, u32 addr, u32 value) {
            core->retroShell.press(QString("w.%1 $%2 $%3\n").arg(size).arg(value, 0, 16).arg(addr, 0, 16).toStdString());
        };
        const auto port = [&](u32 nr, u32 value) { write('b', info.regAddr + (nr & 1 ? (nr ^ 1) + 0x1000 : nr), value); };
        const auto reg = [&](u32 nr, u32 index, u32 value) { port(nr, index); port(nr + 1, value); };

        // 1280 x 720 pixels, 256 colors
        port(0x3C2, 0x2F);
        for (const auto &[index, value] : { std::pair(6, 0x12), { 15, 0x98 }, { 7, 1 }, { 14, 0x65 }, { 30, 0x3B } }) reg(0x3C4, u32(index), u32(value));
        for (const auto &[index, value] : { std::pair(0x11, 0), { 0, 200 }, { 1, 159 }, { 6, 0xF0 }, { 7, 0xF0 }, { 9, 0x60 },
                                            { 0x10, 0xD8 }, { 0x12, 719 & 255 }, { 0x13, 160 }, { 0x17, 0xE3 }, { 0x18, 0xFF } }) {
            reg(0x3D4, u32(index), u32(value));
        }
        reg(0x3CE, 6, 5);
        reg(0x3CE, 5, 0x40);
        port(0x3C8, 0);
        for (const u32 value : { 0, 0, 63, 63, 0, 0, 0, 63, 0 }) port(0x3C9, value);
        for (u32 y = 0; y < 8; y++) {
            for (u32 x = 0; x < 8; x += 4) write('l', info.memAddr + (100 + y) * 1280 + 200 + x, 0x01020102);
        }
        write('b', info.regAddr + 0xA000, 0);
        QTRY_COMPARE(screen->cardPicture(), QSize(1280, 720));
        QTRY_VERIFY(std::abs(screen->width() / screen->height() - 16.0 / 9.0) < 0.01);

        // The screenshot shows the card
        Preferences::instance().set("Cap.ScreenshotSource", 0);
        Preferences::instance().set("Cap.ScreenshotFormat", 0);
        QSignalSpy saved(screen, &AmigaScreen::screenshotSaved);
        screen->takeScreenshot();
        QTRY_COMPARE(saved.size(), 1);
        const QImage image(saved[0][0].toUrl().toLocalFile());
        QCOMPARE(image.size(), QSize(1280, 720));
        QCOMPARE(image.pixelColor(0, 0), QColor(0, 0, 255));
        QCOMPARE(image.pixelColor(200, 100), QColor(255, 0, 0));
        QCOMPARE(image.pixelColor(201, 100), QColor(0, 255, 0));
        QCOMPARE(image.pixelColor(207, 107), QColor(0, 255, 0));
        QCOMPARE(image.pixelColor(208, 107), QColor(0, 0, 255));

        // So does the window, as soon as the flash of the camera has faded away
        const QPointF spot = screen->mapToScene({ screen->width() / 2, screen->height() / 2 });
        const auto shown = [&] {
            const QImage grab = window->grabWindow();
            return grab.pixelColor((spot * grab.width() / window->width()).toPoint());
        };
        QTRY_COMPARE(shown(), QColor(0, 0, 255));

        // And the preview of a snapshot
        const auto snapshot = core->amiga.takeSnapshot(utl::Compressor::NONE);
        const auto [w, h] = snapshot->previewImageSize();
        QVERIFY(std::abs(double(w) / double(h) - 16.0 / 9.0) < 0.02);
        QCOMPARE(snapshot->previewImageData()[0], 0xFFFF0000);

        // Back to the native video
        write('b', info.regAddr + 0xB000, 0);
        QTRY_VERIFY(screen->cardPicture().isEmpty());
        QTRY_VERIFY(std::abs(screen->width() / screen->height() - 4.0 / 3.0) < 0.01);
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

    // Compares the shaders with the algorithms of the macOS app
    void effects()
    {
        if (QGuiApplication::platformName() == "offscreen") QSKIP("Needs a graphics card");

        machine->powerOff();
        machine->installBundledRom("diagrom-13");
        QTest::qWait(5000);
        machine->toggleRun();
        QTRY_VERIFY(machine->paused());

        auto &prefs = Preferences::instance();
        prefs.set("Cap.ScreenshotCutout", 3);
        prefs.set("Cap.ScreenshotWidth", 5000);
        prefs.set("Cap.ScreenshotHeight", 5000);
        const auto capture = [&](int source) {
            const auto count = app->screenshots().size();
            QTest::qWait(150);
            prefs.set("Cap.ScreenshotSource", source);
            window->findChild<AmigaScreen *>()->takeScreenshot();
            const bool ok = QTest::qWaitFor([&] { return app->screenshots().size() > count; }, 2000);
            return ok ? QImage(QUrl(app->screenshots().last()).toLocalFile()).convertToFormat(QImage::Format_RGB32) : QImage();
        };
        using Image = std::vector<std::array<float, 3>>;
        constexpr int W = int(Tex::width), H = 4 * int(Tex::height);

        // What the emulator has computed
        const auto *texels = machine->core()->videoPort.getTexture();
        Image input(size_t(W * H));
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
            const u32 t = texels[y / 4 * W + x];
            input[size_t(y * W + x)] = { float(t & 0xFF), float(t >> 8 & 0xFF), float(t >> 16 & 0xFF) };
        }

        // Number of pixels that differ
        const auto compare = [&](const Image &expected, const QImage &image) {
            if (image.size() != QSize(W, H)) return W * H;
            int count = 0;
            for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
                const QRgb p = image.pixel(x, y);
                const auto &e = expected[size_t(y * W + x)];
                count += std::abs(e[0] - float(qRed(p))) > 1.01f || std::abs(e[1] - float(qGreen(p))) > 1.01f
                    || std::abs(e[2] - float(qBlue(p))) > 1.01f;
            }
            return count;
        };
        const auto scale = [&](int kind, int size, bool loresOnly) {
            Image out = input;
            const auto at = [&](int x, int y) { return input[size_t(std::clamp(y, 0, H - 1) * W + std::clamp(x, 0, W - 1))]; };
            const auto d = [](auto a, auto b) {
                return 14.352f * std::abs(a[0] - b[0]) + 28.176f * std::abs(a[1] - b[1]) + 5.472f * std::abs(a[2] - b[2]);
            };
            const auto mix = [](auto a, auto b) {
                return std::array { (a[0] + b[0]) / 2, (a[1] + b[1]) / 2, (a[2] + b[2]) / 2 };
            };
            int upscaled = 0;
            for (int y = 0; y < H; y += size) for (int x = 0; x < W; x += size) {

                if (loresOnly && (texels[y / 4 * W] >> 24) == 0xFF) continue;
                const auto m = [&](int i, int j) { return at(x + size * i, y + size * j); };
                const auto P = m(0, 0);
                std::array<std::array<float, 3>, 4> r { P, P, P, P };
                if (kind == 1) {
                    const auto A = m(0, -1), C = m(-1, 0), B = m(1, 0), D = m(0, 1);
                    if (C == A && C != D && A != B) r[0] = A;
                    if (A == B && A != C && B != D) r[1] = B;
                    if (D == C && D != B && C != A) r[2] = C;
                    if (B == D && B != A && D != C) r[3] = D;
                } else {
                    // The four corners are mirrored, except for two details of the original code
                    for (int i = 0; i < 4; i++) {
                        const int h = i & 1 ? 1 : -1, v = i & 2 ? 1 : -1;
                        const auto n = [&](int a, int b) { return m(h * a, v * b); };
                        const float a = d(P, n(-1, 1)) + d(P, n(1, -1)) + d(n(1, 1), n(2, 0)) + d(n(1, 1), n(0, 2)) + 4 * d(n(1, 0), n(0, 1));
                        const float b = d(n(1, 0), n(0, -1)) + d(i == 3 ? n(0, 1) : n(1, 0), n(2, 1)) + d(n(0, 1), n(-1, 0)) + d(n(0, 1), n(1, 2)) + 4 * d(P, n(1, 1));
                        const auto side = n(1, 0), upper = n(0, 1);
                        const bool useSide = i == 1 ? d(P, side) < d(P, upper) : d(P, side) <= d(P, upper);
                        if (a < b) r[size_t(i)] = mix(useSide ? side : upper, P);
                    }
                }
                for (int j = 0; j < size; j++) for (int i = 0; i < size; i++) {
                    out[size_t((y + j) * W + x + i)] = r[size_t(2 * (j >= size / 2) + (i >= size / 2))];
                }
                upscaled++;
            }
            qInfo() << "kind" << kind << "size" << size << "blocks" << upscaled;
            return out;
        };

        machine->setOption("MON.BLUR", 0);
        QCOMPARE(compare(input, capture(0)), 0);
        QCOMPARE(compare(input, capture(1)), 0);
        for (int kind = 1; kind <= 2; kind++) {

            machine->setOption("MON.UPSCALER", kind);
            auto expected = scale(kind, 2, false);
            auto result = capture(1);
            qInfo() << "upscaler" << kind << "wrong pixels" << compare(expected, result) << "changed" << compare(input, result);
            QVERIFY(compare(expected, result) < 200);
            machine->setOption("MON.UPSCALER", 0);

            machine->setOption("MON.ENHANCER", kind);
            expected = scale(kind, 4, true);
            result = capture(1);
            qInfo() << "enhancer" << kind << "wrong pixels" << compare(expected, result) << "changed" << compare(input, result);
            QVERIFY(compare(expected, result) < 200);
            machine->setOption("MON.ENHANCER", 0);
        }

        // Gaussian blur
        machine->setOption("MON.BLUR", 1);
        machine->setOption("MON.BLUR_RADIUS", 400);
        Image source = input, target = input;
        for (int pass = 0; pass < 2; pass++) {
            for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
                std::array<float, 3> sum {};
                float total = 0;
                for (int i = -6; i <= 6; i++) {
                    const float weight = std::exp(-float(i * i) / 8.0f);
                    const auto &c = source[size_t(std::clamp(y + (pass ? i : 0), 0, H - 1) * W + std::clamp(x + (pass ? 0 : i), 0, W - 1))];
                    for (size_t k = 0; k < 3; k++) sum[k] += weight * c[k];
                    total += weight;
                }
                for (size_t k = 0; k < 3; k++) target[size_t(y * W + x)][k] = std::round(sum[k] / total);
            }
            source = target;
        }
        const auto blurred = capture(1);
        qInfo() << "blur: wrong pixels" << compare(target, blurred) << "changed" << compare(input, blurred);
        QVERIFY(compare(target, blurred) < W * H / 100);
        QVERIFY(compare(input, blurred) > 10000);
    }

    void console()
    {
        QTest::keyClick(window, Qt::Key_K, Qt::ControlModifier | Qt::ShiftModifier);
        auto *edit = window->activeFocusItem();
        QVERIFY(edit && QByteArray(edit->metaObject()->className()).contains("TextEdit"));
        const auto text = [&] { return edit->property("text").toString(); };
        const auto shell = [&] { return QString::fromStdString(machine->core()->retroShell.text()); };
        QTRY_VERIFY(!text().isEmpty());

        // Keys go to the shell, but not to the Amiga
        for (const char c : QByteArray("help")) QTest::keyClick(window, c);
        QTRY_VERIFY(text().contains("help"));
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_COMPARE(text(), shell());
        const auto length = text().size();
        QVERIFY(length > 100);

        // The document keeps up when lines are edited and when old ones disappear
        for (int i = 0; i < 25; i++) {
            machine->core()->retroShell.press("help\n");
            if (i % 5 == 0) QTest::qWait(30);
        }
        QTest::keyClick(window, Qt::Key_X);
        QTest::keyClick(window, Qt::Key_Y);
        QTest::keyClick(window, Qt::Key_Left);
        QTest::keyClick(window, Qt::Key_Backspace);
        QTest::qWait(300);
        QTRY_COMPARE(text(), shell());
        QVERIFY(text().size() > length);

        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!edit->isVisible());
        QCOMPARE(window->activeFocusItem(), window->findChild<AmigaScreen *>());

        // The same can be done with a command
        QVERIFY(click("Console"));
        QTRY_VERIFY(edit->isVisible());
        QTest::keyClick(window, Qt::Key_End);
        QTest::keyClick(window, Qt::Key_Backspace);
        for (const char c : QByteArray("close")) QTest::keyClick(window, c);
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_VERIFY(!edit->isVisible());
    }

    void virtualKeyboard()
    {
        QVERIFY(click("Virtual keyboard"));
        QQuickWindow *keyboard = nullptr;
        for (auto *w : QGuiApplication::topLevelWindows()) if (w->title() == "Virtual Keyboard" && w->isVisible()) keyboard = qobject_cast<QQuickWindow *>(w);
        QVERIFY(keyboard);
        const auto press = [&](int code, Qt::MouseButton button) {
            for (auto *item : keyboard->contentItem()->childItems()) {
                if (item->objectName() != QString("key%1").arg(code)) continue;
                QTest::mouseClick(keyboard, button, {}, item->mapToScene({ item->width() / 2, item->height() / 2 }).toPoint());
                return true;
            }
            return false;
        };
        QTest::qWait(100);

        // Hold down Ctrl, then press C. This closes the window and releases both keys
        QVERIFY(press(0x63, Qt::RightButton));
        QTRY_COMPARE(machine->pressedKeys(), QVariantList { 0x63 });
        QVERIFY(press(0x33, Qt::LeftButton));
        QTRY_VERIFY(machine->pressedKeys().contains(0x33));
        QTRY_VERIFY(machine->pressedKeys().isEmpty());
        QTRY_VERIFY(!keyboard->isVisible());
    }

    void dropZones()
    {
        // Take a disk that has been created before
        QVERIFY(machine->newDisk(0, 1, 0, "Dropped"));
        QTRY_VERIFY(df(0)["hasDisk"].toBool());
        const QString path = home->path() + "/dropped.adf";
        machine->exportDiskTo(0, path);
        QVERIFY(QFile::exists(path));
        machine->ejectDisk(0);
        QTRY_VERIFY(!df(0)["hasDisk"].toBool());

        machine->setOption("DRIVE.CONNECT", 1, 1);
        QTRY_VERIFY(df(1)["connected"].toBool());

        QMimeData mime;
        mime.setUrls({ QUrl::fromLocalFile(path) });
        const auto *display = window->findChild<AmigaScreen *>();
        const QRectF area = display->parentItem()->mapRectToScene(QRectF(0, 0, display->parentItem()->width(), display->parentItem()->height()));
        const auto position = [&](int nr) {
            const qreal w = area.width() / 6;
            return QPointF(area.center().x() + (nr - 2) * w + (nr - 1.5) * w / 8 + w / 2, area.top() + 24 + w / 2);
        };
        const auto drop = [&](int nr) {
            QDragEnterEvent enter(area.center(), Qt::CopyAction, &mime, Qt::LeftButton, {});
            QCoreApplication::sendEvent(window, &enter);
            QTest::qWait(400);
            QDragMoveEvent move(position(nr), Qt::CopyAction, &mime, Qt::LeftButton, {});
            QCoreApplication::sendEvent(window, &move);
            QTest::qWait(50);
            if (qEnvironmentVariableIsSet("KEEP")) window->grabWindow().save(qEnvironmentVariable("KEEP") + QString("/drop%1.png").arg(nr));
            QDropEvent event(position(nr), Qt::CopyAction, &mime, Qt::LeftButton, {});
            QCoreApplication::sendEvent(window, &event);
        };
        drop(1);
        QTRY_VERIFY(df(1)["hasDisk"].toBool());
        QVERIFY(!df(0)["hasDisk"].toBool());

        // Drive 3 does not exist
        drop(3);
        QTest::qWait(300);
        QVERIFY(!df(0)["hasDisk"].toBool() && !df(3)["hasDisk"].toBool());
        drop(0);
        QTRY_VERIFY(df(0)["hasDisk"].toBool());

        // Text is typed on the keyboard
        mime.clear();
        mime.setText("a");
        if (!machine->running()) machine->toggleRun();
        QTRY_VERIFY(machine->running());

        // Let the Amiga start up, because nobody reads the keyboard before
        machine->setOption("AMIGA.WARP_MODE", 2);
        QTRY_VERIFY_WITH_TIMEOUT(machine->core()->amiga.getInfo().frame > 1000, 60000);
        machine->setOption("AMIGA.WARP_MODE", 1);
        // Each key is down for a fiftieth of a second
        const auto typed = [&](int code) {
            for (int i = 0; i < 3000; i++) {
                if (machine->core()->keyboard.isPressed(vamiga::KeyCode(code))) return true;
                QCoreApplication::processEvents();
                QThread::usleep(500);
            }
            return false;
        };
        drop(0);
        QVERIFY(typed(0x20));
        QTRY_VERIFY(machine->pressedKeys().isEmpty());

        QGuiApplication::clipboard()->setText("b");
        QVERIFY(QMetaObject::invokeMethod(window, "paste"));
        QVERIFY(typed(0x35));
        QTRY_VERIFY(machine->pressedKeys().isEmpty());
    }

    void animations()
    {
        // The splash screen disappears
        auto *display = window->findChild<AmigaScreen *>();
        QTRY_COMPARE(display->opacity(), 1.0);

        // Switching on the X-ray overlay zooms out
        const auto rect = [&] { return machine->property("textureRect").toRectF(); };
        const QRectF normal = rect();
        QSignalSpy spy(machine, &Machine::textureRectChanged);
        machine->setOption("XRAY.MODE", 1);
        QTRY_VERIFY(spy.count() > 5);
        QVERIFY(rect() != normal);
        QTRY_VERIFY(rect().x() == 0 && rect().y() == 0);
        machine->setOption("XRAY.MODE", 0);
        QTRY_COMPARE(rect(), normal);
    }

    void inspector()
    {
        QTest::failOnWarning(QRegularExpression("qml"));
        QVERIFY(click("Inspector"));
        QQuickWindow *inspector = nullptr;
        QTRY_VERIFY((inspector = titled("Inspector")) != nullptr);
        for (const char *panel : { "Memory", "Bus", "CIA", "Agnus", "Copper", "Blitter", "Denise", "Paula", "Ports", "Events", "CPU" }) {
            QVERIFY2(click(inspector, panel), panel);
            QTRY_COMPARE(inspector->title(), QString("Inspector – ") + panel);
        }
        QVERIFY(click(inspector, "Trace") && click(inspector, "Debug") && click(inspector, "Program"));

        // Controlling the machine
        QVERIFY(click(inspector, "Pause"));
        QTRY_VERIFY(!machine->running());
        const auto pc = [&] { return machine->core()->cpu.getInfo().pc0; };
        const auto before = pc();
        QVERIFY(click(inspector, "Step into"));
        QTRY_VERIFY(pc() != before);
        const auto frame = [&] { return machine->core()->agnus.getInfo().frame; };
        const auto number = frame();
        QVERIFY(click(inspector, "Finish the frame"));
        QTRY_VERIFY(frame() > number && !machine->running());

        // Further windows
        QVERIFY(click(inspector, "Open another inspector"));
        QQuickWindow *second = nullptr;
        QTRY_VERIFY((second = titled("Inspector 2")) != nullptr);
        second->close();
        QTRY_VERIFY(!titled("Inspector 2"));
        QVERIFY(click(inspector, "Run"));
        QTRY_VERIFY(machine->running());
        inspector->close();
        QTRY_VERIFY(!titled("Inspector"));
        QTRY_VERIFY(!machine->core()->isTracking());
    }

    void dashboard()
    {
        QTest::failOnWarning(QRegularExpression("qml"));
        QVERIFY(click("Dashboard"));
        QQuickWindow *dashboard = nullptr;
        QTRY_VERIFY((dashboard = titled("Dashboard")) != nullptr);
        QTest::qWait(500);

        // The scale of the CPU frequency grows with the acceleration
        const auto scales = [&](double maximum) {
            std::function<bool(QQuickItem *)> find = [&](QQuickItem *item) {
                if (auto *chart = qobject_cast<Chart *>(item); chart && chart->property("maximum").toDouble() == maximum) return true;
                const auto children = item->childItems();
                return std::any_of(children.begin(), children.end(), find);
            };
            return find(dashboard->contentItem());
        };
        QVERIFY(scales(14) && !scales(168));
        QVERIFY(machine->setOption("CPU.OVERCLOCKING", 12));
        QTRY_VERIFY(scales(168) && !scales(14));
        QVERIFY(machine->setOption("CPU.OVERCLOCKING", 0));
        QTRY_VERIFY(scales(14));

        QVERIFY(click(dashboard, "Open another dashboard"));
        QTRY_VERIFY(titled("Dashboard – Chip RAM"));
        dashboard->close();

        // The windows of a machine disappear together with it
        QTest::qWait(100);
        window->close();
        QTRY_VERIFY(!titled("Dashboard"));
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
