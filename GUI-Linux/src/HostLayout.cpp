// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#include "HostLayout.h"
#include "KeyMap.h"
#include <QGuiApplication>
#include <linux/input-event-codes.h>
#include <sys/mman.h>
#include <unistd.h>
#include <wayland-client.h>
#include <xkbcommon/xkbcommon.h>

static void
keymapChanged(void *data, wl_keyboard *, uint32_t format, int32_t fd, uint32_t size)
{
    if (format == WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1) {

        void *text = mmap(nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0);
        if (text != MAP_FAILED) {
            static_cast<HostLayout *>(data)->setKeymap(static_cast<const char *>(text));
            munmap(text, size);
        }
    }
    close(fd);
}

static void
modifiersChanged(void *data, wl_keyboard *, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t group)
{
    static_cast<HostLayout *>(data)->setGroup(group);
}

static const wl_keyboard_listener listener = {
    .keymap = keymapChanged,
    .enter = [](void *, wl_keyboard *, uint32_t, wl_surface *, wl_array *) { },
    .leave = [](void *, wl_keyboard *, uint32_t, wl_surface *) { },
    .key = [](void *, wl_keyboard *, uint32_t, uint32_t, uint32_t, uint32_t) { },
    .modifiers = modifiersChanged,
    .repeat_info = [](void *, wl_keyboard *, int32_t, int32_t) { }
};

HostLayout &
HostLayout::instance()
{
    static auto *layout = new HostLayout();
    return *layout;
}

HostLayout::HostLayout() : QObject(qApp), context(xkb_context_new(XKB_CONTEXT_NO_FLAGS))
{
    // Start with the default layout of the system. Wayland tells us the real one
    setLayout(nullptr);

    if (auto *app = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>(); app && app->seat()) {

        // Events of the default queue are dispatched by Qt on the GUI thread
        if ((keyboard = wl_seat_get_keyboard(app->seat()))) {
            wl_keyboard_add_listener(keyboard, &listener, this);
            wl_display_flush(app->display());
        }
    }
}

void
HostLayout::setLayout(const char *name)
{
    const xkb_rule_names names { .rules = nullptr, .model = nullptr, .layout = name, .variant = nullptr, .options = nullptr };
    auto *map = context ? xkb_keymap_new_from_names(context, &names, XKB_KEYMAP_COMPILE_NO_FLAGS) : nullptr;
    if (!map) return;
    if (keymap) xkb_keymap_unref(keymap);
    keymap = map;
    group = 0;
    keys.clear();
}

void
HostLayout::setKeymap(const char *text)
{
    auto *map = context ? xkb_keymap_new_from_string(context, text, XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_COMPILE_NO_FLAGS)
                        : nullptr;
    if (!map) return;
    if (keymap) xkb_keymap_unref(keymap);
    keymap = map;
    keys.clear();
}

void
HostLayout::setGroup(quint32 value)
{
    if (group == value) return;
    group = value;
    keys.clear();
}

std::optional<HostLayout::Key>
HostLayout::find(char32_t character)
{
    if (keys.isEmpty() && keymap) {

        auto *state = xkb_state_new(keymap);
        const auto shiftIndex = xkb_keymap_mod_get_index(keymap, XKB_MOD_NAME_SHIFT);
        const xkb_mod_mask_t shiftMask = shiftIndex == XKB_MOD_INVALID ? 0 : 1u << shiftIndex;

        for (const bool shift : { false, true }) {

            xkb_state_update_mask(state, shift ? shiftMask : 0, 0, 0, 0, 0, group);

            // The codes in this range belong to the main part of the keyboard
            for (xkb_keycode_t code = KEY_1 + 8; code <= KEY_102ND + 8; code++) {

                const bool keypad = code >= KEY_KP7 + 8 && code <= KEY_KPDOT + 8;
                if (keypad || code == KEY_KPASTERISK + 8 || amigaKeyCode(code) < 0) continue;
                const char32_t c = xkb_state_key_get_utf32(state, code);
                if (c > 32 && c != 127 && !keys.contains(c)) keys.insert(c, { code, shift });
            }
        }
        xkb_state_unref(state);
        keys.insert(U' ', { KEY_SPACE + 8, false });
        keys.insert(U'\n', { KEY_ENTER + 8, false });
        keys.insert(U'\t', { KEY_TAB + 8, false });
    }
    const auto it = keys.constFind(character);
    return it == keys.constEnd() ? std::nullopt : std::optional(*it);
}
