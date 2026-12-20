// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QIcon>
#include <QFile>
#include <QMap>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQuickStyle>
#include "AmigaScreen.h"
#include "App.h"
#include <cmath>

// CPU time consumed by each thread so far (in milliseconds)
static QMap<QString, double>
threadTimes()
{
    QMap<QString, double> result;
    for (const auto &tid : QDir("/proc/self/task").entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        QFile file("/proc/self/task/" + tid + "/schedstat"), comm("/proc/self/task/" + tid + "/comm");
        if (!file.open(QIODevice::ReadOnly) || !comm.open(QIODevice::ReadOnly)) continue;
        result[QString(comm.readAll()).trimmed()] += file.readAll().split(' ').value(0).toDouble() / 1e6;
    }
    return result;
}

static void
runBenchmark(QQuickWindow *window, int seconds, const QString &screenshot)
{
    auto *display = window->findChild<AmigaScreen *>();
    auto *machine = window->findChild<Machine *>();

    // Skip the startup phase
    QTimer::singleShot(4000, window, [=] {

        display->takeStats();
        const int resyncs = machine->resyncs();
        const auto times = threadTimes();
        const int underflows = machine->property("underflows").toInt();

        QTimer::singleShot(seconds * 1000, window, [=] {

            auto result = QJsonObject::fromVariantMap(display->takeStats());
            QJsonObject cpu;
            const auto now = threadTimes();
            for (auto it = now.begin(); it != now.end(); it++) {
                const double percent = (it.value() - times.value(it.key())) / (10.0 * seconds);
                if (percent >= 0.05) cpu[it.key()] = std::round(100 * percent) / 100;
            }
            result["threadCpuPercent"] = cpu;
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
    // An AppImage cannot load the theme plugins of the system. The desktop portal provides dark
    // mode and the file dialogs instead. Programs started by the app keep the original setting.
    const QByteArray theme = qgetenv("QT_QPA_PLATFORMTHEME");
    const QByteArray appDir = qgetenv("APPDIR");
    const bool bundled = !appDir.isEmpty() && QFile::symLinkTarget("/proc/self/exe").startsWith(QFile::decodeName(appDir) + "/");
    if (bundled) qputenv("QT_QPA_PLATFORMTHEME", "xdgdesktopportal");

    QGuiApplication application(argc, argv);
    if (bundled) theme.isNull() ? qunsetenv("QT_QPA_PLATFORMTHEME") : qputenv("QT_QPA_PLATFORMTHEME", theme);
    QGuiApplication::setApplicationName("vAmiga");
    QGuiApplication::setApplicationVersion("6.0b1");
    QGuiApplication::setDesktopFileName("vamiga");
    QIcon::setThemeSearchPaths(QIcon::themeSearchPaths() << QGuiApplication::applicationDirPath() + "/../share/icons");
    QGuiApplication::setWindowIcon(QIcon::fromTheme("vamiga"));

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
    const QCommandLineOption set("set", "Change an option for this session, e.g., MON.BLOOM=1.", "option=value");
    parser.addOptions({ opengl, benchmark, screenshot, panels, aros, set });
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
        for (const auto &option : parser.values(set)) {
            machine->setOption(option.section('=', 0, 0), option.section('=', 1).toLongLong());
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
