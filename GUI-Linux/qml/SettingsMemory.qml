import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

SettingsPage {
    id: page

    required property var machine
    required property var window

    GroupBox {
        title: "RAM"
        Layout.fillWidth: true
        GridLayout {
            columns: 2
            columnSpacing: 12
            Label { text: "Chip RAM:" }
            OptionCombo { machine: page.machine; option: "MEM.CHIP_RAM"; choices: [{ text: "256 KB", value: 256 }, { text: "512 KB", value: 512 }, { text: "1 MB", value: 1024 }, { text: "2 MB", value: 2048 }]; enabled: !page.machine.powered }
            Label { text: "Slow RAM:" }
            OptionCombo { machine: page.machine; option: "MEM.SLOW_RAM"; choices: [{ text: "None", value: 0 }, { text: "512 KB", value: 512 }, { text: "1 MB", value: 1024 }, { text: "1536 KB", value: 1536 }]; enabled: !page.machine.powered }
            Label { text: "Fast RAM:" }
            OptionCombo { machine: page.machine; option: "MEM.FAST_RAM"; choices: [{ text: "None", value: 0 }, { text: "64 KB", value: 64 }, { text: "128 KB", value: 128 }, { text: "256 KB", value: 256 }, { text: "512 KB", value: 512 }, { text: "1 MB", value: 1024 }, { text: "2 MB", value: 2048 }, { text: "4 MB", value: 4096 }, { text: "8 MB", value: 8192 }]; enabled: !page.machine.powered }
            Label { text: "Motherboard RAM:" }
            OptionCombo { machine: page.machine; option: "MEM.MOBO_RAM"; choices: [{ text: "None", value: 0 }, { text: "1 MB", value: 1024 }, { text: "2 MB", value: 2048 }, { text: "4 MB", value: 4096 }, { text: "8 MB", value: 8192 }, { text: "16 MB", value: 16384 }]; enabled: !page.machine.powered }
            Label { text: page.machine.z3RamName + ":" }
            OptionCombo { machine: page.machine; option: "MEM.Z3_RAM"; choices: [{ text: "None", value: 0 }, { text: "16 MB", value: 16384 }, { text: "32 MB", value: 32768 }, { text: "64 MB", value: 65536 }, { text: "128 MB", value: 131072 }, { text: "256 MB", value: 262144 }]; enabled: !page.machine.powered }
            Label {
                Layout.columnSpan: 2
                Layout.fillWidth: true
                visible: text !== ""
                wrapMode: Text.WordWrap
                opacity: 0.7
                text: page.machine.z3RamProblem || (page.machine.z3RamName === "Accelerator RAM"
                    ? "Represents the memory of an accelerator card, which isn't part of the original A1200. It needs a 68020 or better." : "")
            }
        }
    }
    GroupBox {
        title: "Properties"
        Layout.fillWidth: true
        GridLayout {
            columns: 2
            columnSpacing: 12
            Label { text: "Init pattern:" }
            OptionCombo { machine: page.machine; option: "MEM.RAM_INIT_PATTERN"; choices: [{ text: "All zeroes", value: 0 }, { text: "All ones", value: 1 }, { text: "Random", value: 2 }]; enabled: !page.machine.powered }
            Label { text: "Unmapped area:" }
            OptionCombo { machine: page.machine; option: "MEM.UNMAPPING_TYPE"; choices: [{ text: "Floating", value: 0 }, { text: "All zeroes", value: 1 }, { text: "All ones", value: 2 }]; enabled: !page.machine.powered }
        }
    }
}
