// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#include <QCommandLineParser>
#include <QDir>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickGraphicsConfiguration>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <cstdio>
#include <cstdlib>
#include <unistd.h>
#include <vector>
#include "AmigaScreen.h"
#include "Machine.h"

// Application-wide services for QML (context property "app")
class App : public QObject {

    Q_OBJECT

    QQmlEngine engine;
    bool measureGpu = false;

public:

    explicit App(bool measureGpu) : measureGpu(measureGpu)
    {
        engine.rootContext()->setContextProperty("app", this);
        connect(&engine, &QQmlEngine::quit, qApp, &QCoreApplication::quit, Qt::QueuedConnection);
    }

    // Each window runs its own virtual machine
    Q_INVOKABLE QQuickWindow *newWindow()
    {
        QQmlComponent component(&engine, "vAmiga", "Main");
        auto *window = qobject_cast<QQuickWindow *>(component.create());
        if (!window) qFatal("%s", qPrintable(component.errorString()));

        QQmlEngine::setObjectOwnership(window, QQmlEngine::CppOwnership);
        if (measureGpu) {
            QQuickGraphicsConfiguration config = window->graphicsConfiguration();
            config.setTimestamps(true);
            window->setGraphicsConfiguration(config);
        }
        connect(window, &QQuickWindow::sceneGraphError, this,
                [](QQuickWindow::SceneGraphError, const QString &message) {

            std::fprintf(stderr, "vAmiga: %s\n", qPrintable(message));
            if (QQuickWindow::graphicsApi() != QSGRendererInterface::Vulkan) std::exit(1);

            // The graphics API cannot be changed anymore, so start over with OpenGL
            std::fprintf(stderr, "vAmiga: Vulkan is not available. Trying OpenGL.\n");
            QList<QByteArray> args;
            for (const auto &arg : QCoreApplication::arguments()) args.append(arg.toLocal8Bit());
            args.insert(1, "--opengl");
            std::vector<char *> argv;
            for (auto &arg : args) argv.push_back(arg.data());
            argv.push_back(nullptr);
            execv("/proc/self/exe", argv.data());
            std::exit(1);
        }, Qt::DirectConnection);
        window->show();
        return window;
    }

    Q_INVOKABLE void closeWindow(QObject *window) { window->deleteLater(); }
};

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
    const QCommandLineOption panels("panels", "Open the settings and the inspector at startup.");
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
        if (parser.isSet(panels)) QMetaObject::invokeMethod(window, "openPanels");
    });
    if (parser.isSet(benchmark)) {
        runBenchmark(window, std::max(1, parser.value(benchmark).toInt()), parser.value(screenshot));
    }
    return application.exec();
}

#include "main.moc"
