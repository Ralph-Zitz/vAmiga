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
    GroupBox {
        title: "Amiga Keys"
        Layout.fillWidth: true
        GridLayout {
            columns: 2
            columnSpacing: 12
            Label { text: "Use as Amiga keys:" }
            PrefCombo {
                key: "Controls.AmigaKeys"
                entries: [["Left and right Super", 0], ["Super + left or right Alt", 1], ["None of them", 2]]
            }
            Label { text: "When pressed:" }
            PrefCombo { key: "Controls.AmigaKeysLock"; entries: [["Hold while pressed", 0], ["Stay down until the next key", 1]] }
            Label {
                Layout.columnSpan: 2
                Layout.preferredWidth: 420
                wrapMode: Text.WordWrap
                opacity: 0.7
                text: "Right Ctrl and Menu always act as the right Amiga key. While the mouse is grabbed, the shortcuts of the desktop don’t interfere."
            }
        }
    }
    Label { text: "Click a field and press a key. ESC cancels."; opacity: 0.7 }
    PrefCheck { text: "Disconnect keys from keyboard"; key: "Controls.DisconnectKeys" }
}
