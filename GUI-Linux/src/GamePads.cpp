// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#include "GamePads.h"
#include <QFile>
#include <SDL3/SDL.h>
#include "VAmiga.h"
#include "Preferences.h"

using vamiga::GamePadAction;

GamePads &
GamePads::instance()
{
    static GamePads result;
    return result;
}

GamePads::GamePads()
{
    // The app has no SDL window, so SDL always considers it to be in the background
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");

    if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
        qWarning("Gamepads are unavailable: %s", SDL_GetError());
        return;
    }
    initialized = true;
    loadDatabase();

    connect(&timer, &QTimer::timeout, this, &GamePads::poll);
    timer.setTimerType(Qt::PreciseTimer);
    timer.start(250);
}

void
GamePads::shutDown()
{
    if (!initialized) return;
    initialized = false;
    timer.stop();
    for (auto &device : pads) close(device);
    SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
}

void
GamePads::loadDatabase()
{
    if (QFile file(":/gamecontrollerdb.txt"); file.open(QIODevice::ReadOnly)) {
        const auto data = file.readAll();
        SDL_AddGamepadMappingsFromIO(SDL_IOFromConstMem(data.constData(), size_t(data.size())), true);
    }

    // Mappings edited by the user
    for (const auto &line : Preferences::instance().text("Devices.Schemes").split('|', Qt::SkipEmptyParts)) {
        SDL_AddGamepadMapping(line.toUtf8().constData());
    }
}

QVariantList
GamePads::devices() const
{
    QVariantList result;

    for (int i = 0; i < slots; i++) {

        const auto &device = pads[size_t(i)];
        QVariantMap map { { "slot", firstSlot + i }, { "connected", device.stick != nullptr } };
        if (device.stick) {

            const auto hex = [](int value) { return QString("0x%1").arg(value, 4, 16, QChar('0')); };
            const auto state = SDL_GetJoystickConnectionState(device.stick);
            char guid[33];
            SDL_GUIDToString(SDL_GetJoystickGUID(device.stick), guid, sizeof(guid));
            char *mapping = device.pad ? SDL_GetGamepadMapping(device.pad) : nullptr;

            map.insert({
                { "name", QString::fromUtf8(SDL_GetJoystickName(device.stick)) },
                { "known", device.known() },
                { "vendor", hex(SDL_GetJoystickVendor(device.stick)) },
                { "product", hex(SDL_GetJoystickProduct(device.stick)) },
                { "version", hex(SDL_GetJoystickProductVersion(device.stick)) },
                { "serial", QString::fromUtf8(SDL_GetJoystickSerial(device.stick)) },
                { "path", QString::fromUtf8(SDL_GetJoystickPath(device.stick)) },
                { "transport", state == SDL_JOYSTICK_CONNECTION_WIRELESS ? tr("Wireless")
                             : state == SDL_JOYSTICK_CONNECTION_WIRED ? tr("Wired") : tr("Unknown") },
                { "guid", QString::fromLatin1(guid) },
                { "mapping", mapping ? QString::fromUtf8(mapping)
                                     : QString("%1,Generic,a:b0,b:b1,leftx:a0,lefty:a1").arg(guid) }
            });
            SDL_free(mapping);
        }
        result.append(map);
    }
    return result;
}

bool
GamePads::setMapping(int slot, const QString &text)
{
    const int i = slot - firstSlot;
    if (i < 0 || i >= slots || !pads[size_t(i)].stick) return false;

    // The text may be spread over multiple lines
    QString mapping = text.simplified().remove('|').remove('=');
    mapping.replace(", ", ",");
    if (SDL_AddGamepadMapping(mapping.toUtf8().constData()) < 0) return false;

    const QString guid = mapping.section(',', 0, 0);
    auto lines = Preferences::instance().text("Devices.Schemes").split('|', Qt::SkipEmptyParts);
    lines.removeIf([&](const QString &line) { return line.startsWith(guid); });
    lines.append(mapping);
    Preferences::instance().set("Devices.Schemes", lines.join('|'));

    // Reopen the device, as it may have been unknown before
    const auto id = pads[size_t(i)].id;
    close(pads[size_t(i)]);
    add(id);
    return true;
}

void
GamePads::resetMappings()
{
    Preferences::instance().set("Devices.Schemes", "");
    if (!initialized) return;
    SDL_ReloadGamepadMappings();
    loadDatabase();
    Q_EMIT devicesChanged();
}

int
GamePads::find(quint32 id) const
{
    for (int i = 0; i < slots; i++) {
        if (pads[size_t(i)].stick && pads[size_t(i)].id == id) return i;
    }
    return -1;
}

void
GamePads::add(quint32 id)
{
    if (find(id) >= 0) return;

    /* Some keyboards and mice claim to be joysticks, too. Skip what SDL doesn't
     * know if it has no stick.
     */
    if (!SDL_IsGamepad(id)) {

        auto *stick = SDL_OpenJoystick(id);
        const bool usable = stick && SDL_GetNumJoystickAxes(stick) >= 2;
        if (stick) SDL_CloseJoystick(stick);
        if (!usable) return;
    }

    for (auto &device : pads) {

        if (device.stick) continue;
        device = {};
        device.id = id;
        if (SDL_IsGamepad(id)) device.pad = SDL_OpenGamepad(id);
        device.stick = SDL_OpenJoystick(id);
        if (!device.stick) {
            qWarning("Failed to open a game controller: %s", SDL_GetError());
            close(device);
            return;
        }
        timer.start(4);
        Q_EMIT devicesChanged();
        return;
    }
}

void
GamePads::close(Device &device)
{
    if (device.pad) SDL_CloseGamepad(device.pad);
    if (device.stick) SDL_CloseJoystick(device.stick);
    device = {};
}

void
GamePads::remove(quint32 id)
{
    const int i = find(id);
    if (i < 0) return;

    // Don't leave the emulated joystick pulled
    Q_EMIT action(firstSlot + i, int(GamePadAction::RELEASE_XY));
    Q_EMIT action(firstSlot + i, int(GamePadAction::RELEASE_FIRE));
    close(pads[size_t(i)]);

    bool any = false;
    for (const auto &device : pads) any |= device.stick != nullptr;
    if (!any) timer.start(250);
    Q_EMIT devicesChanged();
}

void
GamePads::poll()
{
    if (!initialized) return;

    SDL_UpdateJoysticks();
    SDL_Event event;

    while (SDL_PollEvent(&event)) {

        switch (event.type) {

            case SDL_EVENT_JOYSTICK_ADDED:   add(event.jdevice.which); break;
            case SDL_EVENT_JOYSTICK_REMOVED: remove(event.jdevice.which); break;

            case SDL_EVENT_GAMEPAD_AXIS_MOTION:

                // Both sticks work, like in the macOS app. Triggers are ignored
                if (const int i = find(event.gaxis.which); i >= 0 && event.gaxis.axis <= SDL_GAMEPAD_AXIS_RIGHTY) {
                    axis(i, event.gaxis.axis, event.gaxis.value);
                }
                break;

            case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
            case SDL_EVENT_GAMEPAD_BUTTON_UP:

                if (const int i = find(event.gbutton.which); i >= 0) {

                    auto &device = pads[size_t(i)];
                    const bool down = event.gbutton.down;
                    switch (event.gbutton.button) {

                        case SDL_GAMEPAD_BUTTON_DPAD_UP:    device.dpadY = down ? -1 : 0; updateDirection(i); break;
                        case SDL_GAMEPAD_BUTTON_DPAD_DOWN:  device.dpadY = down ? 1 : 0; updateDirection(i); break;
                        case SDL_GAMEPAD_BUTTON_DPAD_LEFT:  device.dpadX = down ? -1 : 0; updateDirection(i); break;
                        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: device.dpadX = down ? 1 : 0; updateDirection(i); break;

                        case SDL_GAMEPAD_BUTTON_SOUTH: case SDL_GAMEPAD_BUTTON_EAST:
                        case SDL_GAMEPAD_BUTTON_WEST: case SDL_GAMEPAD_BUTTON_NORTH:
                        case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:
                            Q_EMIT action(firstSlot + i, int(down ? GamePadAction::PRESS_FIRE : GamePadAction::RELEASE_FIRE));
                            break;

                        default: break;
                    }
                }
                break;

            // Raw events of devices without a mapping
            case SDL_EVENT_JOYSTICK_AXIS_MOTION:

                if (const int i = find(event.jaxis.which); i >= 0) {
                    if (!pads[size_t(i)].known() && event.jaxis.axis < 2) axis(i, event.jaxis.axis, event.jaxis.value);
                    if (std::abs(int(event.jaxis.value)) > 8000) {
                        Q_EMIT activity(firstSlot + i, QString("a%1 = %2").arg(event.jaxis.axis).arg(event.jaxis.value));
                    }
                }
                break;

            case SDL_EVENT_JOYSTICK_HAT_MOTION:

                if (const int i = find(event.jhat.which); i >= 0) {
                    auto &device = pads[size_t(i)];
                    if (!device.known()) {
                        const auto hat = event.jhat.value;
                        device.dpadX = hat & SDL_HAT_LEFT ? -1 : hat & SDL_HAT_RIGHT ? 1 : 0;
                        device.dpadY = hat & SDL_HAT_UP ? -1 : hat & SDL_HAT_DOWN ? 1 : 0;
                        updateDirection(i);
                    }
                    Q_EMIT activity(firstSlot + i, QString("h%1.%2").arg(event.jhat.hat).arg(event.jhat.value));
                }
                break;

            case SDL_EVENT_JOYSTICK_BUTTON_DOWN:
            case SDL_EVENT_JOYSTICK_BUTTON_UP:

                if (const int i = find(event.jbutton.which); i >= 0) {
                    const bool down = event.jbutton.down;
                    if (!pads[size_t(i)].known() && event.jbutton.button < 2) {
                        Q_EMIT action(firstSlot + i, int(down ? GamePadAction::PRESS_FIRE : GamePadAction::RELEASE_FIRE));
                    }
                    Q_EMIT activity(firstSlot + i, QString("b%1 = %2").arg(event.jbutton.button).arg(int(down)));
                }
                break;

            default: break;
        }
    }
}

void
GamePads::axis(int index, int nr, int value)
{
    // A dead zone between the two thresholds keeps the direction from flickering
    const double v = value / 32767.0;
    auto &state = pads[size_t(index)].axes[size_t(nr)];

    if (v < -0.45) state = -1;
    else if (v > 0.45) state = 1;
    else if (std::abs(v) < 0.35) state = 0;

    updateDirection(index);
}

void
GamePads::updateDirection(int index)
{
    auto &device = pads[size_t(index)];
    const auto first = [](int a, int b, int c) { return a ? a : b ? b : c; };
    const int x = first(device.dpadX, device.axes[0], device.axes[2]);
    const int y = first(device.dpadY, device.axes[1], device.axes[3]);

    if (x != device.x) {
        device.x = x;
        Q_EMIT action(firstSlot + index, int(x < 0 ? GamePadAction::PULL_LEFT :
                                             x > 0 ? GamePadAction::PULL_RIGHT : GamePadAction::RELEASE_X));
    }
    if (y != device.y) {
        device.y = y;
        Q_EMIT action(firstSlot + index, int(y < 0 ? GamePadAction::PULL_UP :
                                             y > 0 ? GamePadAction::PULL_DOWN : GamePadAction::RELEASE_Y));
    }
}
