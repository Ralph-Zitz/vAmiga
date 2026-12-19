import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

SettingsPage {
    id: page

    required property var machine
    required property var window

    GroupBox {
        title: "Joystick Emulation: Keyset 1"
        Layout.fillWidth: true
        KeysetEditor { keyset: 1; actions: [["Up", 0], ["Down", 1], ["Left", 2], ["Right", 3], ["Fire", 4]] }
    }
    GroupBox {
        title: "Joystick Emulation: Keyset 2"
        Layout.fillWidth: true
        KeysetEditor { keyset: 2; actions: [["Up", 0], ["Down", 1], ["Left", 2], ["Right", 3], ["Fire", 4]] }
    }
    GroupBox {
        title: "Mouse Emulation"
        Layout.fillWidth: true
        KeysetEditor { keyset: 0; actions: [["Left", 7], ["Middle", 8], ["Right", 9]] }
    }
    Label { text: "Click a field and press a key. ESC cancels."; opacity: 0.7 }
    PrefCheck { text: "Disconnect keys from keyboard"; key: "Controls.DisconnectKeys" }
}
