// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#pragma once

#include <QObject>
#include <QPointer>
#include <QQuickWindow>

struct wl_registry;
struct zwp_pointer_constraints_v1;
struct zwp_relative_pointer_manager_v1;
struct zwp_keyboard_shortcuts_inhibit_manager_v1;
struct zwp_locked_pointer_v1;
struct zwp_relative_pointer_v1;
struct zwp_keyboard_shortcuts_inhibitor_v1;

/* Locks the mouse pointer to a window and reports relative movements.
 *
 * Wayland does not let applications move the pointer, so Qt's usual trick of
 * warping the cursor back to the center has no effect. The pointer is locked by
 * the compositor instead. While it is locked, the compositor is also asked to
 * pass on its own shortcut keys, because the Super keys act as Amiga keys. On
 * X11, the cursor is warped.
 */
class PointerLock : public QObject {

    Q_OBJECT

public:

    static PointerLock &instance();

    bool isLocked() const { return window != nullptr; }
    bool isLockedTo(const QQuickWindow *w) const { return w && window == w; }

    bool lock(QQuickWindow *w);
    void unlock();

    // X11 only: converts an absolute mouse position into a relative movement
    void handleMove(const QPointF &globalPos);

Q_SIGNALS:

    void moved(qreal dx, qreal dy);
    void unlocked();

public:

    // Wayland globals (public for the C callbacks)
    zwp_pointer_constraints_v1 *constraints = nullptr;
    zwp_relative_pointer_manager_v1 *relativeManager = nullptr;
    zwp_keyboard_shortcuts_inhibit_manager_v1 *inhibitManager = nullptr;

private:

    PointerLock();

    bool wayland = false;
    QPointer<QQuickWindow> window;
    wl_registry *registry = nullptr;
    zwp_locked_pointer_v1 *locked = nullptr;
    zwp_relative_pointer_v1 *relative = nullptr;
    zwp_keyboard_shortcuts_inhibitor_v1 *inhibitor = nullptr;
};
