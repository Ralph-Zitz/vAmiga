// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#include "PointerLock.h"
#include <QCursor>
#include <QGuiApplication>
#include <qpa/qplatformnativeinterface.h>
#include <cstring>
#include <wayland-client.h>
#include "pointer-constraints-unstable-v1-client.h"
#include "relative-pointer-unstable-v1-client.h"
#include "keyboard-shortcuts-inhibit-unstable-v1-client.h"

static void
globalAdded(void *data, wl_registry *registry, uint32_t name, const char *interface, uint32_t)
{
    auto *self = static_cast<PointerLock *>(data);

    auto bind = [&](auto *&target, const wl_interface &type) {
        if (!target && std::strcmp(interface, type.name) == 0) {
            target = static_cast<std::remove_reference_t<decltype(target)>>
            (wl_registry_bind(registry, name, &type, 1));
        }
    };
    bind(self->constraints, zwp_pointer_constraints_v1_interface);
    bind(self->relativeManager, zwp_relative_pointer_manager_v1_interface);
    bind(self->inhibitManager, zwp_keyboard_shortcuts_inhibit_manager_v1_interface);
}

static void globalRemoved(void *, wl_registry *, uint32_t) { }

static void
relativeMotion(void *data, zwp_relative_pointer_v1 *, uint32_t, uint32_t,
               wl_fixed_t dx, wl_fixed_t dy, wl_fixed_t, wl_fixed_t)
{
    Q_EMIT static_cast<PointerLock *>(data)->moved(wl_fixed_to_double(dx), wl_fixed_to_double(dy));
}

static const wl_registry_listener registryListener = { globalAdded, globalRemoved };
static const zwp_relative_pointer_v1_listener relativeListener = { relativeMotion };

PointerLock &
PointerLock::instance()
{
    static auto *lock = new PointerLock();
    return *lock;
}

PointerLock::PointerLock() : QObject(qApp)
{
    if (auto *app = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>()) {

        // Events of the default queue are dispatched by Qt on the GUI thread
        wayland = true;
        registry = wl_display_get_registry(app->display());
        wl_registry_add_listener(registry, &registryListener, this);
        wl_display_flush(app->display());
    }

    // Never keep the mouse if the user switches to another window
    connect(qGuiApp, &QGuiApplication::focusWindowChanged, this, [this](QWindow *w) {
        if (window && w != window) unlock();
    });
}

bool
PointerLock::lock(QQuickWindow *w)
{
    if (!w) return false;
    if (isLockedTo(w)) return true;
    unlock();

    if (wayland) {

        auto *app = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
        auto *surface = static_cast<wl_surface *>
        (QGuiApplication::platformNativeInterface()->nativeResourceForWindow("surface", w));

        if (!app || !surface || !app->pointer() || !constraints || !relativeManager) {
            qWarning("The Wayland compositor does not support locking the mouse pointer");
            return false;
        }

        locked = zwp_pointer_constraints_v1_lock_pointer
        (constraints, surface, app->pointer(), nullptr, ZWP_POINTER_CONSTRAINTS_V1_LIFETIME_PERSISTENT);

        relative = zwp_relative_pointer_manager_v1_get_relative_pointer(relativeManager, app->pointer());
        zwp_relative_pointer_v1_add_listener(relative, &relativeListener, this);

        if (inhibitManager && app->seat()) {
            inhibitor = zwp_keyboard_shortcuts_inhibit_manager_v1_inhibit_shortcuts
            (inhibitManager, surface, app->seat());
        }
        wl_display_flush(app->display());

    } else {

        QCursor::setPos(w->mapToGlobal(QPoint(w->width() / 2, w->height() / 2)));
    }

    window = w;
    return true;
}

void
PointerLock::unlock()
{
    if (inhibitor) zwp_keyboard_shortcuts_inhibitor_v1_destroy(inhibitor);
    if (relative) zwp_relative_pointer_v1_destroy(relative);
    if (locked) zwp_locked_pointer_v1_destroy(locked);
    inhibitor = nullptr;
    relative = nullptr;
    locked = nullptr;

    if (window) {
        window = nullptr;
        Q_EMIT unlocked();
    }
}

void
PointerLock::handleMove(const QPointF &globalPos)
{
    if (wayland || !window) return;

    const QPoint center = window->mapToGlobal(QPoint(window->width() / 2, window->height() / 2));
    const QPointF delta = globalPos - center;
    if (delta.manhattanLength() < 1.0) return;

    QCursor::setPos(center);
    Q_EMIT moved(delta.x(), delta.y());
}
