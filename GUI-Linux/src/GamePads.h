// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#pragma once

#include <QObject>
#include <QTimer>
#include <QVariant>
#include <array>

struct SDL_Gamepad;
struct SDL_Joystick;

/* Gamepads and joysticks, accessed via SDL. There are four slots, which carry
 * the same numbers as in the macOS app (3 to 6). All windows share one instance,
 * which is available as "gamepads" in QML.
 */
class GamePads : public QObject {

    Q_OBJECT
    Q_PROPERTY(QVariantList devices READ devices NOTIFY devicesChanged)

public:

    static constexpr int firstSlot = 3, slots = 4;

    static GamePads &instance();

    // Describes the devices in all slots
    QVariantList devices() const;

    // Releases all devices. Must be called before SDL is shut down
    void shutDown();

    // Replaces the mapping of a device (in the format of gamecontrollerdb.txt)
    Q_INVOKABLE bool setMapping(int slot, const QString &mapping);
    Q_INVOKABLE void resetMappings();

    // Reads all pending events
    void poll();

Q_SIGNALS:

    void devicesChanged();

    // An action (type GamePadAction) to be passed on to the Amiga
    void action(int slot, int action);

    // What happened on the device, for the settings window
    void activity(int slot, const QString &event);

private:

    struct Device {
        quint32 id = 0;
        SDL_Gamepad *pad = nullptr;         // Device with a known mapping
        SDL_Joystick *stick = nullptr;      // Set for all devices
        int dpadX = 0, dpadY = 0;           // Digital directions
        std::array<int, 8> axes {};         // Analog axes: -1, 0, or 1
        int x = 0, y = 0;                   // Reported direction
        bool known() const { return pad != nullptr; }
    };

    GamePads();
    void loadDatabase();
    void add(quint32 id);
    void remove(quint32 id);
    void close(Device &device);
    int find(quint32 id) const;
    void axis(int index, int nr, int value);
    void updateDirection(int index);

    bool initialized = false;
    std::array<Device, slots> pads;
    QTimer timer;
};
