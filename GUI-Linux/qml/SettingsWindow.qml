import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Preview of the settings with a few options of each kind (see PARITY.md)
ApplicationWindow {
    id: window

    required property var machine

    title: "Settings"
    width: 480
    height: 520

    ScrollView {
        anchors.fill: parent
        anchors.margins: 16
        contentWidth: availableWidth

        ColumnLayout {
            width: parent.width
            spacing: 16

            GroupBox {
                title: "Memory (switch the machine off to change it)"
                Layout.fillWidth: true
                GridLayout {
                    columns: 2
                    enabled: !window.machine.powered
                    Label { text: "Chip RAM:" }
                    OptionCombo {
                        machine: window.machine; option: "MEM.CHIP_RAM"
                        choices: [256, 512, 1024, 2048].map(v => ({ text: v + " KB", value: v }))
                    }
                    Label { text: "Slow RAM:" }
                    OptionCombo {
                        machine: window.machine; option: "MEM.SLOW_RAM"
                        choices: [0, 256, 512, 1024, 1536].map(v => ({ text: v ? v + " KB" : "None", value: v }))
                    }
                    Label { text: "Fast RAM:" }
                    OptionCombo {
                        machine: window.machine; option: "MEM.FAST_RAM"
                        choices: [0, 512, 1024, 2048, 4096, 8192].map(v => ({ text: v ? v + " KB" : "None", value: v }))
                    }
                }
            }
            GroupBox {
                title: "Video"
                Layout.fillWidth: true
                GridLayout {
                    columns: 2
                    Label { text: "Palette:" }
                    OptionCombo { machine: window.machine; option: "MON.PALETTE" }
                    Label { text: "Zoom:" }
                    OptionCombo { machine: window.machine; option: "MON.ZOOM" }
                    Label { text: "Center:" }
                    OptionCombo { machine: window.machine; option: "MON.CENTER" }
                    Label { text: "Brightness:" }
                    OptionSlider { machine: window.machine; option: "MON.BRIGHTNESS"; from: 0; to: 100 }
                    Label { text: "Contrast:" }
                    OptionSlider { machine: window.machine; option: "MON.CONTRAST"; from: 0; to: 100 }
                }
            }
            GroupBox {
                title: "Performance"
                Layout.fillWidth: true
                GridLayout {
                    columns: 2
                    Label { text: "Warp mode:" }
                    OptionCombo { machine: window.machine; option: "AMIGA.WARP_MODE" }
                }
            }
        }
    }
}
