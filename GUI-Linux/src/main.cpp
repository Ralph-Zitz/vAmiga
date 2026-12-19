// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#include <QCommandLineParser>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQuickStyle>
#include "AmigaScreen.h"
#include "App.h"

static void
runBenchmark(QQuickWindow *window, int seconds, const QString &screenshot)
{
    auto *display = window->findChild<AmigaScreen *>();
    auto *machine = window->findChild<Machine *>();

    // Skip the startup phase
    QTimer::singleShot(4000, window, [=] {

        display->takeStats();
        const int resyncs = machine->resyncs();
        const int underflows = machine->property("underflows").toInt();

        QTimer::singleShot(seconds * 1000, window, [=] {

            auto result = QJsonObject::fromVariantMap(display->takeStats());
            result["emulatedFps"] = machine->fps();
            result["cpuLoad"] = machine->cpuLoad();
            result["resyncs"] = machine->resyncs() - resyncs;
            result["audioUnderflows"] = machine->property("underflows").toInt() - underflows;
            result["audio"] = machine->hasAudio();
            result["rom"] = machine->romTitle();
            result["powered"] = machine->powered();
            std::puts(QJsonDocument(result).toJson().constData());

            // Save all windows of the app: <file>, <file>.1.png, ...
            int nr = 0;
            QList<QWindow *> windows = QGuiApplication::topLevelWindows();
            windows.removeOne(window);
            windows.prepend(window);
            for (auto *w : std::as_const(windows)) {
                auto *quick = qobject_cast<QQuickWindow *>(w);
                if (screenshot.isEmpty() || !quick || !quick->isVisible()) continue;
                const QString path = nr ? QString("%1.%2.png").arg(screenshot).arg(nr) : screenshot;
                if (!quick->grabWindow().save(path)) qWarning("Failed to save %s", qPrintable(path));
                nr++;
            }

            // For comparison, save what the emulator core has produced
            if (!screenshot.isEmpty()) machine->saveTexture(screenshot + ".core.png");
            QCoreApplication::quit();
        });
    });
}

int
main(int argc, char *argv[])
{
    QGuiApplication application(argc, argv);
    QGuiApplication::setApplicationName("vAmiga");
    QGuiApplication::setApplicationVersion("6.0b1");
    QGuiApplication::setDesktopFileName("vamiga");

    QCommandLineParser parser;
    parser.setApplicationDescription("vAmiga - Amiga emulator");
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument("files", "ROMs or disk images to open", "[files...]");
    const QCommandLineOption opengl("opengl", "Render with OpenGL instead of Vulkan.");
    const QCommandLineOption benchmark("benchmark", "Measure for some seconds, print the result, and quit.", "seconds");
    const QCommandLineOption screenshot("screenshot", "Save a picture of the window after the benchmark.", "file");
    const QCommandLineOption panels("panels", "Open a page of the settings and the inspector, or a dialog, at startup.", "page");
    const QCommandLineOption aros("aros", "Install the free AROS ROM at startup.");
    parser.addOptions({ opengl, benchmark, screenshot, panels, aros });
    parser.process(application);

    // Everything is drawn by the GPU, including the controls
    QQuickWindow::setGraphicsApi(parser.isSet(opengl) ? QSGRendererInterface::OpenGL
                                                      : QSGRendererInterface::Vulkan);
    QQuickStyle::setStyle("Fusion");

    App app(parser.isSet(benchmark));
    auto *window = app.newWindow();

    // Let the machine start up first
    QTimer::singleShot(50, window, [&, window] {

        auto *machine = window->findChild<Machine *>();
        if (parser.isSet(aros)) machine->installAros();
        for (const auto &file : parser.positionalArguments()) {
            machine->openFile(QUrl::fromUserInput(file, QDir::currentPath(), QUrl::AssumeLocalFile));
        }
        if (parser.isSet(panels)) {
            QMetaObject::invokeMethod(window, "openPanels", Q_ARG(QVariant, parser.value(panels)));
        }
    });
    if (parser.isSet(benchmark)) {
        runBenchmark(window, std::max(1, parser.value(benchmark).toInt()), parser.value(screenshot));
    }
    const int result = application.exec();

    // Put everything back before the libraries are shut down
    DisplayMode::leave();
    GamePads::instance().shutDown();
    return result;
}
