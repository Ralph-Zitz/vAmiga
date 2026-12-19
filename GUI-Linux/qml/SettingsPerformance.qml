import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

SettingsPage {
    id: page

    required property var machine
    required property var window

    GroupBox {
        title: "Warp Mode"
        Layout.fillWidth: true
        GridLayout {
            columns: 2
            columnSpacing: 12
            Label { text: "Activation:" }
            OptionCombo { machine: page.machine; option: "AMIGA.WARP_MODE"; choices: [{ text: "During disk activity", value: 0 }, { text: "Never", value: 1 }, { text: "Always", value: 2 }] }
            Label { text: "Boot in warp mode for" }
            RowLayout {
                OptionSpin { machine: page.machine; option: "AMIGA.WARP_BOOT"; from: 0; to: 99 }
                Label { text: "seconds" }
            }
        }
    }
    GroupBox {
        title: "Timing"
        Layout.fillWidth: true
        GridLayout {
            columns: 2
            columnSpacing: 12
            OptionCheck { text: "Synchronize with the display (VSYNC)"; machine: page.machine; option: "AMIGA.VSYNC"; Layout.columnSpan: 2; id: vsync }
            Label { text: "Speed: " + speed.value + " %" }
            OptionSlider { id: speed; machine: page.machine; option: "AMIGA.SPEED_BOOST"; from: 50; to: 200; stepSize: 5; enabled: !vsync.checked }
            Label { text: (ahead.value < 0 ? "Run behind: " : "Run ahead: ") + Math.abs(ahead.value) + (Math.abs(ahead.value) === 1 ? " frame" : " frames") }
            OptionSlider { id: ahead; machine: page.machine; option: "AMIGA.RUN_AHEAD"; from: -6; to: 7; snapMode: Slider.SnapAlways }
        }
    }
    GroupBox {
        title: "Speed Boosters"
        Layout.fillWidth: true
        GridLayout {
            columns: 1
            columnSpacing: 12
            OptionCheck { text: "Put idle CIAs to sleep"; machine: page.machine; option: "CIA.IDLE_SLEEP"; ids: [0, 1] }
            OptionCheck { text: "Reduce frame rate in warp mode"; machine: page.machine; option: "DENISE.FRAME_SKIPPING"; onValue: 16 }
            OptionCheck { text: "Put idle audio backend to sleep"; machine: page.machine; option: "AUD.FASTPATH" }
        }
    }
}
