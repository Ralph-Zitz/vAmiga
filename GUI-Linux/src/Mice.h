// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#pragma once

#include <QFileSystemWatcher>
#include <QList>
#include <QObject>
#include <QSocketNotifier>
#include <QTimer>
#include <QVariantList>
#include <array>
#include <memory>

/* Reads single mice, which makes it possible to play with two of them.
 *
 * The desktop merges all mice into a single pointer. A mouse that has been assigned
 * to a port on its own is taken away from the desktop while the pointer is captured
 * by the emulator. At all other times, it behaves as usual and isn't even opened.
 */
class Mice : public QObject {

    Q_OBJECT

    // All connected mice: slot, name
    Q_PROPERTY(QVariantList devices READ devices NOTIFY devicesChanged)

    // Indicates that there are mice that this user isn't allowed to read
    Q_PROPERTY(bool blocked READ blocked NOTIFY devicesChanged)

    struct Device {
        QString node, name;
        int fd = -1;
        bool grabbed = false;
        int dx = 0, dy = 0;
        std::unique_ptr<QSocketNotifier> notifier;
    };

public:

    static constexpr int firstSlot = 7, slots = 8;
    static bool isMouse(int slot) { return slot >= firstSlot && slot < firstSlot + slots; }

    static Mice &instance();

    QVariantList devices() const;
    bool blocked() const { return m_blocked; }

    // Takes over the mice in certain slots and releases all others
    void capture(const QList<int> &list);
    bool isCaptured(int slot) const { return isMouse(slot) && mice[size_t(slot - firstSlot)].grabbed; }

    void scan();

Q_SIGNALS:

    void devicesChanged();
    void moved(int slot, qreal dx, qreal dy);
    void button(int slot, Qt::MouseButton button, bool down);

private:

    Mice();

    bool open(Device &device);
    void close(Device &device);
    void grab();
    void read(int index);

    std::array<Device, slots> mice;
    QFileSystemWatcher watcher;
    QTimer scanTimer, grabTimer;
    bool m_blocked = false;
};
