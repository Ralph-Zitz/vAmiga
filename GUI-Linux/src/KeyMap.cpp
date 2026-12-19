// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#include "KeyMap.h"
#include <linux/input-event-codes.h>
#include <unordered_map>

int
amigaKeyCode(quint32 nativeScanCode)
{
    static const std::unordered_map<quint32, int> map = {

        { KEY_GRAVE, 0x00 }, { KEY_1, 0x01 }, { KEY_2, 0x02 }, { KEY_3, 0x03 },
        { KEY_4, 0x04 }, { KEY_5, 0x05 }, { KEY_6, 0x06 }, { KEY_7, 0x07 },
        { KEY_8, 0x08 }, { KEY_9, 0x09 }, { KEY_0, 0x0A }, { KEY_MINUS, 0x0B },
        { KEY_EQUAL, 0x0C }, { KEY_BACKSLASH, 0x0D }, { KEY_KP0, 0x0F },

        { KEY_Q, 0x10 }, { KEY_W, 0x11 }, { KEY_E, 0x12 }, { KEY_R, 0x13 },
        { KEY_T, 0x14 }, { KEY_Y, 0x15 }, { KEY_U, 0x16 }, { KEY_I, 0x17 },
        { KEY_O, 0x18 }, { KEY_P, 0x19 }, { KEY_LEFTBRACE, 0x1A }, { KEY_RIGHTBRACE, 0x1B },
        { KEY_KP1, 0x1D }, { KEY_KP2, 0x1E }, { KEY_KP3, 0x1F },

        { KEY_A, 0x20 }, { KEY_S, 0x21 }, { KEY_D, 0x22 }, { KEY_F, 0x23 },
        { KEY_G, 0x24 }, { KEY_H, 0x25 }, { KEY_J, 0x26 }, { KEY_K, 0x27 },
        { KEY_L, 0x28 }, { KEY_SEMICOLON, 0x29 }, { KEY_APOSTROPHE, 0x2A },
        { KEY_KP4, 0x2D }, { KEY_KP5, 0x2E }, { KEY_KP6, 0x2F },

        { KEY_102ND, 0x30 }, { KEY_Z, 0x31 }, { KEY_X, 0x32 }, { KEY_C, 0x33 },
        { KEY_V, 0x34 }, { KEY_B, 0x35 }, { KEY_N, 0x36 }, { KEY_M, 0x37 },
        { KEY_COMMA, 0x38 }, { KEY_DOT, 0x39 }, { KEY_SLASH, 0x3A },
        { KEY_KPDOT, 0x3C }, { KEY_KP7, 0x3D }, { KEY_KP8, 0x3E }, { KEY_KP9, 0x3F },

        { KEY_SPACE, 0x40 }, { KEY_BACKSPACE, 0x41 }, { KEY_TAB, 0x42 },
        { KEY_KPENTER, 0x43 }, { KEY_ENTER, 0x44 }, { KEY_ESC, 0x45 },
        { KEY_DELETE, 0x46 }, { KEY_KPMINUS, 0x4A },
        { KEY_UP, 0x4C }, { KEY_DOWN, 0x4D }, { KEY_RIGHT, 0x4E }, { KEY_LEFT, 0x4F },

        { KEY_F1, 0x50 }, { KEY_F2, 0x51 }, { KEY_F3, 0x52 }, { KEY_F4, 0x53 },
        { KEY_F5, 0x54 }, { KEY_F6, 0x55 }, { KEY_F7, 0x56 }, { KEY_F8, 0x57 },
        { KEY_F9, 0x58 }, { KEY_F10, 0x59 }, { KEY_F11, 0x5F },

        // PC keyboards have Num Lock where the Amiga has its left bracket
        { KEY_NUMLOCK, 0x5A }, { KEY_KPEQUAL, 0x5B }, { KEY_KPSLASH, 0x5C },
        { KEY_KPASTERISK, 0x5D }, { KEY_KPPLUS, 0x5E },

        { KEY_LEFTSHIFT, 0x60 }, { KEY_RIGHTSHIFT, 0x61 },
        { KEY_LEFTCTRL, 0x63 }, { KEY_LEFTALT, 0x64 }, { KEY_RIGHTALT, 0x65 },
        { KEY_LEFTMETA, 0x66 }, { KEY_RIGHTMETA, 0x67 },

        // Many PC keyboards lack a right Super key
        { KEY_COMPOSE, 0x67 }, { KEY_RIGHTCTRL, 0x67 }
    };

    if (nativeScanCode < 8) return -1;
    const auto it = map.find(nativeScanCode - 8);
    return it == map.end() ? -1 : it->second;
}
