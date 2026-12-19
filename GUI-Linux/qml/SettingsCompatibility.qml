import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

SettingsPage {
    id: page

    required property var machine
    required property var window

    GroupBox {
        title: "Blitter Accuracy"
        Layout.fillWidth: true
        GridLayout {
            columns: 2
            columnSpacing: 12
            Label { text: "Level " + accuracy.value + ":" }
            OptionSlider { id: accuracy; machine: page.machine; option: "BLITTER.ACCURACY"; from: 0; to: 2; snapMode: Slider.SnapAlways }
            Item {}
            Label { text: ["Fast: the whole blit is done at once", "Use up bus cycles", "Move data word by word"][accuracy.value]; opacity: 0.7 }
        }
    }
    GroupBox {
        title: "Chipset Features"
        Layout.fillWidth: true
        GridLayout {
            columns: 1
            columnSpacing: 12
            OptionCheck { text: "Emulate TOD bug"; machine: page.machine; option: "CIA.TODBUG"; ids: [0, 1] }
            OptionCheck { text: "Emulate dropped register writes"; machine: page.machine; option: "AGNUS.PTR_DROPS" }
            OptionCheck { text: "Emulate Slow RAM mirror"; machine: page.machine; option: "MEM.SLOW_RAM_MIRROR" }
        }
    }
    GroupBox {
        title: "Timing"
        Layout.fillWidth: true
        GridLayout {
            columns: 1
            columnSpacing: 12
            OptionCheck { text: "Emulate Slow RAM bus delays"; machine: page.machine; option: "MEM.SLOW_RAM_DELAY" }
            OptionCheck { text: "Sync CIA accesses with E-clock"; machine: page.machine; option: "CIA.ECLOCK_SYNCING"; ids: [0, 1] }
        }
    }
    GroupBox {
        title: "Sprites"
        Layout.fillWidth: true
        GridLayout {
            columns: 1
            columnSpacing: 12
            OptionCheck { text: "Detect sprite-sprite collisions"; machine: page.machine; option: "CLX_SPR_SPR" }
            OptionCheck { text: "Detect sprite-playfield collisions"; machine: page.machine; option: "CLX_SPR_PLF" }
            OptionCheck { text: "Detect playfield-playfield collisions"; machine: page.machine; option: "CLX_PLF_PLF" }
        }
    }
    GroupBox {
        title: "Floppy Drives"
        Layout.fillWidth: true
        GridLayout {
            columns: 2
            columnSpacing: 12
            Label { text: "Speed:" }
            OptionCombo { machine: page.machine; option: "DC.SPEED"; choices: [{ text: "Original", value: 1 }, { text: "Accelerated (2x)", value: 2 }, { text: "Accelerated (4x)", value: 4 }, { text: "Accelerated (8x)", value: 8 }, { text: "Infinite", value: -1 }] }
            OptionCheck { text: "Emulate mechanical delays"; machine: page.machine; option: "DRIVE.MECHANICS"; ids: [0, 1, 2, 3]; Layout.columnSpan: 2 }
            OptionCheck { text: "Ignore writes to DSKSYNC (piracy)"; machine: page.machine; option: "DC.LOCK_DSKSYNC"; Layout.columnSpan: 2 }
            OptionCheck { text: "Always find a SYNC mark (piracy)"; machine: page.machine; option: "DC.AUTO_DSKSYNC"; Layout.columnSpan: 2 }
        }
    }
    GroupBox {
        title: "Keyboard"
        Layout.fillWidth: true
        GridLayout {
            columns: 1
            columnSpacing: 12
            OptionCheck { text: "Transmit keycodes bit by bit"; machine: page.machine; option: "KBD.ACCURACY" }
        }
    }
}
