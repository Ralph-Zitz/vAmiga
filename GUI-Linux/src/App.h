// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#pragma once

#include <QClipboard>
#include <QDesktopServices>
#include <QFileInfo>
#include <QGuiApplication>
#include <QKeySequence>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickGraphicsConfiguration>
#include <QQuickWindow>
#include <QScreen>
#include <QTimer>
#include <cstdio>
#include <cstdlib>
#include <unistd.h>
#include <vector>
#include "DisplayMode.h"
#include "GamePads.h"
#include "ImageFile.h"
#include "ImageStore.h"
#include "Machine.h"
#include "HostLayout.h"
#include "Mice.h"
#include "Preferences.h"

// Application-wide services for QML (context property "app")
class App : public QObject {

    Q_OBJECT

    QQmlEngine engine;
    bool measureGpu = false;

public:

    explicit App(bool measureGpu) : measureGpu(measureGpu)
    {
        engine.rootContext()->setContextProperty("app", this);
        engine.rootContext()->setContextProperty("prefs", &Preferences::instance());
        engine.rootContext()->setContextProperty("gamepads", &GamePads::instance());
        engine.rootContext()->setContextProperty("mice", &Mice::instance());
        HostLayout::instance();
        engine.addImageProvider("store", new ImageStore);
        connect(&engine, &QQmlEngine::quit, qApp, &QCoreApplication::quit, Qt::QueuedConnection);
    }

    // Each window runs its own virtual machine
    Q_INVOKABLE QQuickWindow *newWindow()
    {
        QQmlComponent component(&engine, "vAmiga", "Main");
        auto *window = qobject_cast<QQuickWindow *>(component.create());
        if (!window) qFatal("%s", qPrintable(component.errorString()));

        QQmlEngine::setObjectOwnership(window, QQmlEngine::CppOwnership);
        followScreen(window, window->findChild<Machine *>());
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

    // Opens a window with a certain file
    Q_INVOKABLE void openInNewWindow(const QUrl &url)
    {
        auto *window = newWindow();
        QTimer::singleShot(50, window, [window, url] { window->findChild<Machine *>()->openFile(url); });
    }

    // Keeps the machine informed about the refresh rate of the monitor it is shown on
    void followScreen(QQuickWindow *window, Machine *machine)
    {
        const auto update = [window, machine](QScreen *screen) {
            if (!screen) return;
            machine->setRefreshRate(screen->refreshRate());
            connect(screen, &QScreen::refreshRateChanged, machine, [window, machine, screen](qreal hz) {
                if (window->screen() == screen) machine->setRefreshRate(hz);
            });
        };
        connect(window, &QWindow::screenChanged, machine, update);
        update(window->screen());
    }

    // Screenshots
    Q_INVOKABLE QStringList screenshots() const
    {
        QStringList result;
        for (const auto &file : ::screenshots()) result.append(QUrl::fromLocalFile(file).toString());
        return result;
    }
    Q_INVOKABLE void deleteScreenshot(const QUrl &url)
    {
        // Never touch anything else
        if (::screenshots().contains(url.toLocalFile())) QFile::remove(url.toLocalFile());
    }
    Q_INVOKABLE QUrl screenshotFolder() const { return QUrl::fromLocalFile(::screenshotFolder()); }

    // Full screen with 50 Hz
    Q_INVOKABLE bool canSwitchDisplay(QWindow *window) const { return DisplayMode::isSupported(window); }
    Q_INVOKABLE bool enterPalMode(QWindow *window) { return DisplayMode::enter(window); }
    Q_INVOKABLE void leavePalMode() { DisplayMode::leave(); }

    // Closes all emulator windows. Each of them may ask about unsaved disks
    Q_INVOKABLE void quitAll()
    {
        for (auto *window : QGuiApplication::topLevelWindows()) {
            if (window->findChild<Machine *>()) window->close();
        }
    }

    Q_INVOKABLE QString keyName(int key, const QString &text) const
    {
        const QString name = QKeySequence(key).toString();
        return name.isEmpty() ? text : name;
    }

    Q_INVOKABLE QString clipboardText() const { return QGuiApplication::clipboard()->text(); }
    Q_INVOKABLE void show(const QUrl &url) { QDesktopServices::openUrl(url); }
    Q_INVOKABLE QString version() const { return QCoreApplication::applicationVersion(); }
    Q_INVOKABLE QString fileName(const QString &path) const { return QFileInfo(path).fileName(); }
    Q_INVOKABLE QUrl fileUrl(const QString &path) const { return QUrl::fromLocalFile(path); }
    Q_INVOKABLE QString filePath(const QUrl &url) const { return url.toLocalFile(); }

    // Tells the drop zones about a disk: "floppy", "floppy525", "hd", or nothing
    Q_INVOKABLE QString diskKind(const QUrl &url) const
    {
        const QFileInfo file(url.toLocalFile());
        const QString kind = Machine::fileKind(file.filePath());
        static const QStringList suffixes { "adf", "adz", "dms", "exe", "img", "ima", "st", "gz", "zip" };
        if (kind == "hd") return kind;
        if (file.suffix().toLower() == "d64") return "floppy525";
        return kind == "floppy" && (file.isDir() || suffixes.contains(file.suffix().toLower())) ? kind : QString();
    }
    Q_INVOKABLE QString fileKind(const QUrl &url) const { return Machine::fileKind(url.toLocalFile()); }
};
