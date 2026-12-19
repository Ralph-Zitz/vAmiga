// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#pragma once

#include <QJsonObject>
#include <QString>

class QWindow;

/* Switches a monitor to 50 Hz while the emulator runs in full screen, so that
 * each frame of a PAL machine is shown equally long. Wayland has no protocol for
 * this. Currently, Hyprland is supported (via hyprctl).
 */
namespace DisplayMode {

    // The smoothest mode for a PAL machine, e.g., "1920x1080@50.00". Empty if there is none
    QString findMode(const QJsonObject &monitor);

    // The arguments of hyprctl for switching the mode
    QStringList command(const QJsonObject &monitor, const QString &mode, bool lua);

    // Indicates whether the monitor of a window can be switched
    bool isSupported(const QWindow *window);

    // Switches the monitor of a window, or switches it back
    bool enter(const QWindow *window);
    void leave();
}
