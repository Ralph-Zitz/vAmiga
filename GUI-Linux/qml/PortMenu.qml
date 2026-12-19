import QtQuick
import QtQuick.Controls

// Lets the user connect a device to a control port
IconButton {
    id: button

    property int port: 1
    property int device: -1
    signal selected(int device)

    readonly property var entries: {
        const list = [["No device", -1, "none"], ["Mouse (all)", 0, "mouse"], ["Keyset 1", 1, "keys"], ["Keyset 2", 2, "keys"]];
        for (const pad of gamepads.devices) {
            if (pad.connected) list.push([pad.name || "Gamepad " + (pad.slot - 2), pad.slot, "gamepad"]);
            else if (pad.slot === device) list.push(["Gamepad " + (pad.slot - 2) + " (not connected)", pad.slot, "gamepad"]);
        }
        for (const mouse of mice.devices) list.push([mouse.name, mouse.slot, "mouse"]);
        if (device > 6 && !list.some(e => e[1] === device)) list.push(["Second mouse (not connected)", device, "mouse"]);
        return list;
    }
    symbol: (entries.find(e => e[1] === device) ?? entries[0])[2]
    tip: "Port " + port + ": " + (entries.find(e => e[1] === device) ?? entries[0])[0]
    text: String(port)
    display: AbstractButton.TextBesideIcon
    onClicked: menu.popup(button, 0, button.height)

    Menu {
        id: menu
        Instantiator {
            model: button.entries
            delegate: MenuItem {
                required property var modelData
                text: modelData[0]
                checkable: true
                checked: modelData[1] === button.device
                onTriggered: button.selected(modelData[1])
            }
            onObjectAdded: (index, item) => menu.insertItem(index, item)
            onObjectRemoved: (index, item) => menu.removeItem(item)
        }
    }
}
