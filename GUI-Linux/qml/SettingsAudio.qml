import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

SettingsPage {
    id: page

    required property var machine
    required property var window

    GroupBox {
        title: "Channels"
        Layout.fillWidth: true
        GridLayout {
            columns: 3
            columnSpacing: 12
            Label { text: "" } Label { text: "Volume" } Label { text: "Left – right" }
            Label { text: "Channel 0:" }
            OptionSlider { machine: page.machine; option: "AUD.VOL0"; from: 0; to: 100 }
            PanSlider { machine: page.machine; option: "AUD.PAN0" }
            Label { text: "Channel 1:" }
            OptionSlider { machine: page.machine; option: "AUD.VOL1"; from: 0; to: 100 }
            PanSlider { machine: page.machine; option: "AUD.PAN1" }
            Label { text: "Channel 2:" }
            OptionSlider { machine: page.machine; option: "AUD.VOL2"; from: 0; to: 100 }
            PanSlider { machine: page.machine; option: "AUD.PAN2" }
            Label { text: "Channel 3:" }
            OptionSlider { machine: page.machine; option: "AUD.VOL3"; from: 0; to: 100 }
            PanSlider { machine: page.machine; option: "AUD.PAN3" }
        }
    }
    GroupBox {
        title: "Master Volume"
        Layout.fillWidth: true
        GridLayout {
            columns: 2
            columnSpacing: 12
            Label { text: "Left:" }
            OptionSlider { machine: page.machine; option: "AUD.VOLL"; from: 0; to: 100 }
            Label { text: "Right:" }
            OptionSlider { machine: page.machine; option: "AUD.VOLR"; from: 0; to: 100 }
        }
    }
    GroupBox {
        title: "Drive Sounds"
        Layout.fillWidth: true
        GridLayout {
            columns: 2
            columnSpacing: 12
            Label { text: "Insert disk:" }
            OptionSlider { machine: page.machine; option: "DRIVE.INSERT_VOLUME"; ids: [0, 1, 2, 3]; from: 0; to: 100 }
            Label { text: "Eject disk:" }
            OptionSlider { machine: page.machine; option: "DRIVE.EJECT_VOLUME"; ids: [0, 1, 2, 3]; from: 0; to: 100 }
            Label { text: "Head step:" }
            OptionSlider { machine: page.machine; option: "DRIVE.STEP_VOLUME"; ids: [0, 1, 2, 3]; from: 0; to: 100 }
            Label { text: "Poll disk:" }
            OptionSlider { machine: page.machine; option: "DRIVE.POLL_VOLUME"; ids: [0, 1, 2, 3]; from: 0; to: 100 }
            Label { text: "Hard drive:" }
            OptionSlider { machine: page.machine; option: "HDR.STEP_VOLUME"; ids: [0, 1, 2, 3]; from: 0; to: 100 }
        }
    }
    GroupBox {
        title: "Position of the Drives (left – right)"
        Layout.fillWidth: true
        GridLayout {
            columns: 4
            columnSpacing: 12
            Label { text: "Df0:" }
            PanSlider { machine: page.machine; option: "DRIVE.PAN"; ids: [0] }
            Label { text: "Hd0:" }
            PanSlider { machine: page.machine; option: "HDR.PAN"; ids: [0] }
            Label { text: "Df1:" }
            PanSlider { machine: page.machine; option: "DRIVE.PAN"; ids: [1] }
            Label { text: "Hd1:" }
            PanSlider { machine: page.machine; option: "HDR.PAN"; ids: [1] }
            Label { text: "Df2:" }
            PanSlider { machine: page.machine; option: "DRIVE.PAN"; ids: [2] }
            Label { text: "Hd2:" }
            PanSlider { machine: page.machine; option: "HDR.PAN"; ids: [2] }
            Label { text: "Df3:" }
            PanSlider { machine: page.machine; option: "DRIVE.PAN"; ids: [3] }
            Label { text: "Hd3:" }
            PanSlider { machine: page.machine; option: "HDR.PAN"; ids: [3] }
        }
    }
    GroupBox {
        title: "Output"
        Layout.fillWidth: true
        GridLayout {
            columns: 2
            columnSpacing: 12
            Label { text: "Interpolation:" }
            OptionCombo { machine: page.machine; option: "AUD.SAMPLING_METHOD"; choices: [{ text: "Off", value: 0 }, { text: "Nearest", value: 1 }, { text: "Linear", value: 2 }] }
            Label { text: "Sample rate:" }
            OptionCombo { machine: page.machine; option: "AUD.ASR"; choices: [{ text: "Fixed", value: 0 }, { text: "Adaptive", value: 1 }] }
            Label { text: "Buffer: " + buffer.value + " samples" }
            OptionSlider { id: buffer; machine: page.machine; option: "AUD.BUFFER_SIZE"; from: 1024; to: 16384; stepSize: 1024 }
            Label { text: "Filter:" }
            OptionCombo { machine: page.machine; option: "AUD.FILTER_TYPE"; choices: [{ text: "None", value: 0 }, { text: "A500", value: 1 }, { text: "A1000", value: 2 }, { text: "A1200", value: 3 }, { text: "Low-pass only", value: 4 }, { text: "LED only", value: 5 }, { text: "High-pass only", value: 6 }] }
        }
    }
}
