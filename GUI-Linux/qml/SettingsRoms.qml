import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

SettingsPage {
    id: page

    required property var machine
    required property var window
    readonly property var bundled: [
        ["AROS (2026-08-20)", "aros-20260820"], ["AROS (2025-02-19)", "aros-20250219"],
        ["AROS (SVN 55696)", "aros-svn55696"], ["AROS (SVN 54705)", "aros-svn54705"],
        ["DiagROM 2.0", "diagrom-20"], ["DiagROM 1.3", "diagrom-13"], ["DiagROM 1.2.1", "diagrom-121"],
        ["EmuTOS 1.3", "emutos-13"], ["Kickslopstart 0.2.72", "kickslopstart-00-02-72"]
    ]

    RomSlot { title: "Kickstart ROM"; extension: false; machine: page.machine; Layout.fillWidth: true }
    RomSlot { title: "Extension ROM"; extension: true; machine: page.machine; Layout.fillWidth: true }
    GroupBox {
        title: "Free ROMs"
        Layout.fillWidth: true
        GridLayout {
            columns: 2
            columnSpacing: 12
            enabled: !page.machine.powered
            Repeater {
                model: page.bundled
                delegate: RowLayout {
                    required property var modelData
                    Button { text: "Install"; onClicked: page.machine.installBundledRom(modelData[1]) }
                    Label { text: modelData[0] }
                }
            }
        }
    }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        opacity: 0.7
        text: "To add a ROM, load it above or drag it into the emulator window. All known ROMs in the ROM folder show up in the menus. "
            + "Original ROMs are protected by copyright. Please obey legal regulations."
    }
    Button { text: "Show ROM Folder"; onClicked: app.show(page.machine.romFolder()) }
}
