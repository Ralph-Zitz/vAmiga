// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#include "Mice.h"
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <algorithm>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <unistd.h>

Mice &
Mice::instance()
{
    static auto *result = new Mice();
    return *result;
}

Mice::Mice() : QObject(qApp)
{
    scanTimer.setSingleShot(true);
    scanTimer.setInterval(300);
    grabTimer.setInterval(20);
    connect(&scanTimer, &QTimer::timeout, this, &Mice::scan);
    connect(&grabTimer, &QTimer::timeout, this, &Mice::grab);

    // Device files show up before their access rights are set
    connect(&watcher, &QFileSystemWatcher::directoryChanged, this, [this] { scanTimer.start(); });
    watcher.addPath("/dev/input");
    scan();
}

static QString
readLine(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()).trimmed() : QString();
}

// Checks a bit in a list of hexadecimal words. The most significant word comes first
static bool
testBit(const QString &words, int bit)
{
    constexpr int size = 8 * sizeof(long);
    const auto list = words.split(' ', Qt::SkipEmptyParts);
    const auto index = list.size() - 1 - bit / size;
    return index >= 0 && (list[index].toULongLong(nullptr, 16) >> (bit % size) & 1);
}

void
Mice::scan()
{
    struct Entry { QString node, name; };
    QList<Entry> found;
    bool blocked = false;

    QDir dir("/sys/class/input");
    auto nodes = dir.entryList({ "event*" }, QDir::Dirs | QDir::NoDotAndDotDot);
    std::sort(nodes.begin(), nodes.end(), [](const QString &a, const QString &b) {
        return a.mid(5).toInt() < b.mid(5).toInt();
    });
    for (const auto &name : std::as_const(nodes)) {

        const QString base = dir.filePath(name) + "/device/";
        const auto axes = readLine(base + "capabilities/rel");
        if (!testBit(axes, REL_X) || !testBit(axes, REL_Y)) continue;
        if (!testBit(readLine(base + "capabilities/key"), BTN_LEFT)) continue;

        const QString node = "/dev/input/" + name;
        if (access(qPrintable(node), R_OK) == 0) found.append({ node, readLine(base + "name") });
        else if (errno == EACCES) blocked = true;
    }

    // A mouse keeps its slot as long as it is connected
    bool changed = blocked != m_blocked;
    m_blocked = blocked;
    for (auto &mouse : mice) {

        if (mouse.node.isEmpty()) continue;
        const auto it = std::find_if(found.begin(), found.end(), [&](const Entry &e) {
            return e.node == mouse.node && e.name == mouse.name;
        });
        if (it != found.end()) { found.erase(it); continue; }
        close(mouse);
        mouse = {};
        changed = true;
    }
    for (const auto &entry : std::as_const(found)) {

        const auto it = std::find_if(mice.begin(), mice.end(), [](const Device &d) { return d.node.isEmpty(); });
        if (it == mice.end()) break;
        it->node = entry.node;
        it->name = entry.name;
        changed = true;
    }
    if (changed) Q_EMIT devicesChanged();
}

QVariantList
Mice::devices() const
{
    QVariantList result;
    for (int i = 0; i < slots; i++) {
        const auto &mouse = mice[size_t(i)];
        if (!mouse.node.isEmpty()) result.append(QVariantMap { { "slot", firstSlot + i }, { "name", mouse.name } });
    }
    return result;
}

void
Mice::capture(const QList<int> &list)
{
    bool waiting = false;
    for (int i = 0; i < slots; i++) {

        auto &mouse = mice[size_t(i)];
        if (!list.contains(firstSlot + i) || mouse.node.isEmpty()) close(mouse);
        else if (mouse.fd >= 0 || open(mouse)) waiting |= !mouse.grabbed;
    }
    if (waiting) { grabTimer.start(); grab(); } else grabTimer.stop();
}

bool
Mice::open(Device &mouse)
{
    mouse.fd = ::open(qPrintable(mouse.node), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (mouse.fd < 0) qWarning("Failed to open %s: %s", qPrintable(mouse.name), std::strerror(errno));
    return mouse.fd >= 0;
}

void
Mice::close(Device &mouse)
{
    if (mouse.fd < 0) return;

    // The handler of the notifier may still be running
    if (auto *notifier = mouse.notifier.release()) { notifier->setEnabled(false); notifier->deleteLater(); }
    ::close(mouse.fd);
    mouse.fd = -1;
    mouse.grabbed = false;
    mouse.dx = mouse.dy = 0;
}

void
Mice::grab()
{
    bool waiting = false;

    for (int i = 0; i < slots; i++) {

        auto &mouse = mice[size_t(i)];
        if (mouse.fd < 0 || mouse.grabbed) continue;

        /* The click that captures the pointer may come from this mouse. Wait until
         * the button is up, because the desktop wouldn't notice it afterwards.
         */
        unsigned char keys[KEY_MAX / 8 + 1] = {};
        if (ioctl(mouse.fd, EVIOCGKEY(sizeof(keys)), keys) < 0) { close(mouse); continue; }
        if (std::any_of(std::begin(keys), std::end(keys), [](unsigned char c) { return c != 0; })) {
            waiting = true;
            continue;
        }
        if (ioctl(mouse.fd, EVIOCGRAB, 1) < 0) {
            qWarning("%s is in use by another program", qPrintable(mouse.name));
            close(mouse);
            continue;
        }

        // Skip old events
        input_event events[64];
        while (::read(mouse.fd, events, sizeof(events)) > 0) { }

        mouse.grabbed = true;
        mouse.notifier = std::make_unique<QSocketNotifier>(mouse.fd, QSocketNotifier::Read);
        connect(mouse.notifier.get(), &QSocketNotifier::activated, this, [this, i] { read(i); });
    }
    if (!waiting) grabTimer.stop();
}

void
Mice::read(int index)
{
    auto &mouse = mice[size_t(index)];
    const int slot = firstSlot + index;

    // The receiver of a signal may release the mouse
    while (mouse.fd >= 0) {

        input_event events[64];
        const auto size = ::read(mouse.fd, events, sizeof(events));
        if (size < 0 && (errno == EAGAIN || errno == EINTR)) return;
        if (size <= 0) { close(mouse); return; }

        for (size_t i = 0; i < size_t(size) / sizeof(input_event) && mouse.fd >= 0; i++) {

            const auto &event = events[i];
            if (event.type == EV_REL) {

                if (event.code == REL_X) mouse.dx += event.value;
                if (event.code == REL_Y) mouse.dy += event.value;

            } else if (event.type == EV_KEY && event.value < 2) {

                const auto button = event.code == BTN_LEFT ? Qt::LeftButton : event.code == BTN_RIGHT ? Qt::RightButton
                                  : event.code == BTN_MIDDLE ? Qt::MiddleButton : Qt::NoButton;
                if (button != Qt::NoButton) Q_EMIT this->button(slot, button, event.value != 0);

            } else if (event.type == EV_SYN && (mouse.dx || mouse.dy)) {

                const int dx = std::exchange(mouse.dx, 0), dy = std::exchange(mouse.dy, 0);
                Q_EMIT moved(slot, dx, dy);
            }
        }
    }
}
