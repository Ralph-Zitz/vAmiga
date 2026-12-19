import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

SettingsPage {
    id: page

    required property var machine
    required property var window
    property var summary: machine.summary()

    Connections {
        target: page.machine
        function onOptionsChanged() { page.summary = page.machine.summary() }
        function onRomChanged() { page.summary = page.machine.summary() }
    }

    RowLayout {
        Label { text: page.summary.title; font.pixelSize: 24; font.bold: true; Layout.fillWidth: true }
        Button {
            text: page.summary.pal ? "PAL" : "NTSC"
            enabled: !page.machine.powered
            onClicked: page.machine.setOption("AMIGA.VIDEO_FORMAT", page.summary.pal ? 1 : 0)
            ToolTip.visible: hovered; ToolTip.delay: 600; ToolTip.text: "Switch between PAL and NTSC"
        }
    }
    Repeater {
        model: [
            { title: "Computer", kind: "model", features: page.summary.model, preset: page.summary.modelPreset,
              names: page.machine.presets("hardware").slice(1) },
            { title: "Monitor", kind: "monitor", features: page.summary.monitor, preset: page.summary.monitorPreset, names: ["TFT", "CRT"] },
            { title: "Profile", kind: "profile", features: page.summary.profile, preset: page.summary.profilePreset,
              names: ["Default", "Gaming", "Productivity"] }
        ]
        delegate: GroupBox {
            id: section
            required property var modelData
            title: modelData.title
            Layout.fillWidth: true
            RowLayout {
                width: parent.width
                Column {
                    Layout.fillWidth: true
                    spacing: 4
                    Repeater {
                        model: section.modelData.features
                        delegate: Label {
                            required property var modelData
                            text: "•  " + modelData.text
                            color: modelData.warning ? "#ff8040" : palette.windowText
                        }
                    }
                }
                ComboBox {
                    Layout.alignment: Qt.AlignTop
                    implicitWidth: 170
                    enabled: !page.machine.powered
                    model: section.modelData.names
                    displayText: section.modelData.preset || "Custom"
                    currentIndex: section.modelData.names.indexOf(section.modelData.preset)
                    onActivated: (index) => page.machine.applyPreset(section.modelData.kind, section.modelData.names[index])
                }
            }
        }
    }
}
