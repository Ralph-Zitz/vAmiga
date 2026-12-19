import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

SettingsPage {
    id: page

    required property var machine
    required property var window
    readonly property var drives: machine.drives

    GroupBox {
        title: "Floppy Drives"
        Layout.fillWidth: true
        GridLayout {
            columns: 4
            columnSpacing: 12
            Repeater {
                model: 4
                delegate: OptionCheck {
                    required property int index
                    Layout.row: index; Layout.column: 0
                    text: "Df" + index
                    machine: page.machine; option: "DRIVE.CONNECT"; ids: [index]

                    // Each drive is plugged into the previous one, and Df0 is built in
                    enabled: !page.machine.powered && index > 0 && (index === 1 || page.drives[index - 1].connected)
                        && !(index < 3 && page.drives[index + 1].connected && index > 1)
                }
            }
            Repeater {
                model: 4
                delegate: OptionCombo {
                    required property int index
                    Layout.row: index; Layout.column: 1
                    enabled: !page.machine.powered && page.drives[index].connected
                    machine: page.machine; option: "DRIVE.TYPE"; ids: [index]
                    choices: [{ text: "3.5″ DD", value: 0 }, { text: "3.5″ HD", value: 1 }, { text: "5.25″ DD", value: 2 }]
                }
            }
            Repeater {
                model: 4
                delegate: OptionSpin {
                    required property int index
                    Layout.row: index; Layout.column: 2
                    enabled: !page.machine.powered && page.drives[index].connected
                    from: 280; to: 320
                    machine: page.machine; option: "DRIVE.RPM"; ids: [index]
                }
            }
            Repeater { model: 4; delegate: Label { required property int index; Layout.row: index; Layout.column: 3; text: "RPM" } }
        }
    }
    GroupBox {
        title: "Hard Drives"
        Layout.fillWidth: true
        GridLayout {
            columns: 2
            columnSpacing: 12
            Repeater {
                model: 4
                delegate: OptionCheck {
                    required property int index
                    Layout.row: index; Layout.column: 0
                    text: "Hd" + index; enabled: !page.machine.powered
                    machine: page.machine; option: "HDC.CONNECT"; ids: [index]
                }
            }
            Repeater {
                model: 4
                delegate: OptionCombo {
                    required property int index
                    Layout.row: index; Layout.column: 1
                    enabled: !page.machine.powered && page.machine.hardDrives[index].connected
                    machine: page.machine; option: "HDR.TYPE"; ids: [index]; choices: [{ text: "Generic", value: 0 }]
                }
            }
        }
    }
    GroupBox {
        title: "Game Ports"
        Layout.fillWidth: true
        ColumnLayout {
        RowLayout {
            Label { text: "Port 1:" }
            PortMenu { port: 1; device: page.machine.gameDevice1; onSelected: (d) => page.machine.gameDevice1 = d }
            Label { text: "Port 2:" }
            PortMenu { port: 2; device: page.machine.gameDevice2; onSelected: (d) => page.machine.gameDevice2 = d }
        }
        Label {
            Layout.preferredWidth: 420
            wrapMode: Text.WordWrap
            opacity: 0.7
            text: mice.blocked
                ? "To play with two mice, your user account must belong to the group “input” (see README)."
                : "To play with two mice, select the second one by its name. It is separated from the first one while the mouse is grabbed."
        }
        }
    }
    GroupBox {
        title: "Joystick"
        Layout.fillWidth: true
        GridLayout {
            columns: 2
            columnSpacing: 12
            OptionCheck { text: "Auto-fire"; machine: page.machine; option: "JOY.AUTOFIRE"; ids: [0, 1] }
            Label { text: "Slow – fast" }
            OptionSlider { machine: page.machine; option: "JOY.AUTOFIRE_DELAY"; ids: [0, 1]; from: 50; to: 1 }
            OptionCheck { text: "Burst mode"; machine: page.machine; option: "JOY.AUTOFIRE_BURSTS"; ids: [0, 1] }
            Item {}
            Label { text: "Bullets per burst:" }
            OptionSpin { machine: page.machine; option: "JOY.AUTOFIRE_BULLETS"; ids: [0, 1]; from: 1; to: 99 }
        }
    }
    GroupBox {
        title: "Serial Port"
        Layout.fillWidth: true
        GridLayout {
            columns: 2
            columnSpacing: 12
            Label { text: "Device:" }
            OptionCombo { id: serialDevice; readonly property bool midi: currentValue === 5; machine: page.machine; option: "SER.DEVICE"; choices: [{ text: "None", value: 0 }, { text: "Null modem cable", value: 1 }, { text: "Loopback adapter", value: 2 }, { text: "RetroShell", value: 3 }, { text: "Commander", value: 4 }, { text: "MIDI", value: 5 }] }
            Label { text: "MIDI output:"; visible: serialDevice.midi }
            MidiCombo { machine: page.machine; output: true; visible: serialDevice.midi }
            Label { text: "MIDI input:"; visible: serialDevice.midi }
            MidiCombo { machine: page.machine; output: false; visible: serialDevice.midi }
            Label { text: "TCP port (null modem):" }
            OptionSpin { machine: page.machine; option: "SRV.PORT"; ids: [4]; from: 0; to: 65535 }
        }
    }
}
