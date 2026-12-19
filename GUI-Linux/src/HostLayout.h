// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#pragma once

#include <QHash>
#include <QObject>
#include <optional>

struct wl_keyboard;
struct xkb_context;
struct xkb_keymap;

/* Knows which keys produce which characters on the keyboard of the host. This is
 * only needed for typing text, as all keys are passed to the Amiga by position.
 */
class HostLayout : public QObject {

    Q_OBJECT

public:

    struct Key { quint32 scanCode; bool shift; };

    static HostLayout &instance();

    // Finds the key for a character (if it needs no modifiers other than shift)
    std::optional<Key> find(char32_t character);

    // Used by the event handlers
    void setKeymap(const char *text);
    void setGroup(quint32 value);

    // Selects a layout by name (for testing)
    void setLayout(const char *name);

private:

    HostLayout();

    xkb_context *context = nullptr;
    xkb_keymap *keymap = nullptr;
    wl_keyboard *keyboard = nullptr;
    quint32 group = 0;

    // Created on demand
    QHash<char32_t, Key> keys;
};
