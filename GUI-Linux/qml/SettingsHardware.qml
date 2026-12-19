import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

SettingsPage {
    id: page

    required property var machine
    required property var window

    GroupBox {
        title: "Machine"
        Layout.fillWidth: true
        GridLayout {
            columns: 2
            columnSpacing: 12
            Label { text: "Video format:" }
            OptionCombo { machine: page.machine; option: "AMIGA.VIDEO_FORMAT"; choices: [{ text: "PAL", value: 0 }, { text: "NTSC", value: 1 }] }
            Label { text: "CPU:" }
            OptionCombo { machine: page.machine; option: "CPU.REVISION"; choices: [{ text: "68000", value: 0 }, { text: "68010", value: 1 }, { text: "68EC020", value: 2 }, { text: "68020", value: 3 }, { text: "68EC030", value: 4 }, { text: "68030", value: 5 }, { text: "68EC040", value: 6 }, { text: "68LC040", value: 7 }, { text: "68040", value: 8 }] }
            Label { text: "Clock speed:" }
            OptionCombo { machine: page.machine; option: "CPU.OVERCLOCKING"; choices: [{ text: "7 MHz (original)", value: 0 }, { text: "14 MHz", value: 2 }, { text: "21 MHz", value: 3 }, { text: "28 MHz", value: 4 }, { text: "35 MHz", value: 5 }, { text: "42 MHz", value: 6 }, { text: "84 MHz", value: 12 }] }
            Label { text: "Coprocessor:" }
            OptionCombo { machine: page.machine; option: "CPU.COPROCESSOR"; choices: [{ text: "None", value: 0 }, { text: "68881", value: 1 }, { text: "68882", value: 2 }] }
        }
    }
    GroupBox {
        title: "Chipset"
        Layout.fillWidth: true
        GridLayout {
            columns: 2
            columnSpacing: 12
            Label { text: "Agnus:" }
            OptionCombo { machine: page.machine; option: "AGNUS.REVISION"; choices: [{ text: "Early OCS", value: 0 }, { text: "OCS", value: 1 }, { text: "ECS (1 MB)", value: 2 }, { text: "ECS (2 MB)", value: 3 }, { text: "AGA (Alice)", value: 4 }]; enabled: !page.machine.powered }
            Label { text: "Denise:" }
            OptionCombo { machine: page.machine; option: "DENISE.REVISION"; choices: [{ text: "OCS", value: 0 }, { text: "ECS", value: 1 }, { text: "AGA (Lisa)", value: 2 }]; enabled: !page.machine.powered }
            Label { text: "CIAs:" }
            OptionCombo { machine: page.machine; option: "CIA.REVISION"; ids: [0, 1]; choices: [{ text: "8520 (DIP)", value: 0 }, { text: "8520 (PLCC)", value: 1 }]; enabled: !page.machine.powered }
        }
    }
    GroupBox {
        title: "Board"
        Layout.fillWidth: true
        GridLayout {
            columns: 2
            columnSpacing: 12
            Label { text: "Motherboard:" }
            OptionCombo { machine: page.machine; option: "MOBO.MODEL"; choices: [{ text: "A500", value: 0 }, { text: "A500+", value: 1 }, { text: "A600", value: 2 }, { text: "A1000", value: 3 }, { text: "A2000A", value: 4 }, { text: "A2000B", value: 5 }, { text: "A1200", value: 6 }, { text: "A3000", value: 7 }, { text: "A4000", value: 8 }]; enabled: !page.machine.powered }
            Label { text: "Real-time clock:" }
            OptionCombo { machine: page.machine; option: "RTC.MODEL"; choices: [{ text: "None", value: 0 }, { text: "Oki", value: 1 }, { text: "Ricoh", value: 2 }]; enabled: !page.machine.powered }
        }
    }
    GroupBox {
        title: "Expansion"
        Layout.fillWidth: true
        GridLayout {
            columns: 2
            columnSpacing: 12
            Label { text: "Graphics card:" }
            OptionCombo { id: card; machine: page.machine; option: "RTG.CARD"; choices: [{ text: "None", value: 0 }, { text: "Picasso II+ (2 MB)", value: 1 }, { text: "Virtual (high resolutions)", value: 2 }]; enabled: !page.machine.powered }
            Label { text: "Video memory:"; visible: vram.visible }
            OptionCombo { id: vram; visible: card.currentValue === 2; machine: page.machine; option: "RTG.VRAM"; choices: [{ text: "16 MB", value: 16 }, { text: "32 MB", value: 32 }, { text: "64 MB", value: 64 }, { text: "128 MB", value: 128 }, { text: "256 MB", value: 256 }]; enabled: !page.machine.powered }
            Label {
                Layout.columnSpan: 2
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                opacity: 0.7
                visible: text !== ""
                text: page.machine.cardProblem
            }
        }
    }
}
