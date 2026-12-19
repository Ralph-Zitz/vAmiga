// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#pragma once

#include <QtTypes>

/* Translates a physical key into an Amiga key code (-1 if there is none). The
 * mapping is positional, like on the Amiga itself, so it does not depend on
 * the keyboard layout of the host. Scan codes are XKB codes (evdev + 8).
 */
int amigaKeyCode(quint32 nativeScanCode);
