import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

SettingsPage {
    id: page

    required property var machine
    required property var window
    readonly property var device: gamepads.devices[tabs.currentIndex] ?? ({})
    property string event
    property string action
    readonly property var actions: ["Pull Up", "Pull Down", "Pull Left", "Pull Right", "Press Fire", "Press Fire 2", "Press Fire 3",
        "Press Left", "Press Middle", "Press Right", "Release X Axis", "Release Y Axis", "Release Axis", "Release Fire", "Release Fire 2",
        "Release Fire 3", "Release Left", "Release Middle", "Release Right"]

    Connections {
        target: gamepads
        function onActivity(slot, event) { if (slot === page.device.slot) page.event = event }
        function onAction(slot, action) { if (slot === page.device.slot) page.action = page.actions[action] ?? "" }
    }

    TabBar {
        id: tabs
        Layout.fillWidth: true
        Repeater {
            model: gamepads.devices
            delegate: TabButton { required property var modelData; text: modelData.connected ? modelData.name : "Gamepad " + (modelData.slot - 2) }
        }
    }
    Label {
        visible: !page.device.connected || !page.device.known
        text: page.device.connected ? "⚠ This device is not known to the emulator. It may or may not work." : "Not connected"
        color: page.device.connected ? "#ff8040" : palette.windowText
    }
    GroupBox {
        visible: page.device.connected
        title: "Properties"
        Layout.fillWidth: true
        GridLayout {
            columns: 4
            columnSpacing: 12
            Repeater {
                model: page.device.connected ? [["Product:", page.device.name], ["Transport:", page.device.transport],
                    ["Vendor ID:", page.device.vendor], ["Product ID:", page.device.product], ["Version:", page.device.version],
                    ["Serial:", page.device.serial || "–"], ["Location:", page.device.path || "–"], ["GUID:", page.device.guid]].reduce((list, entry) => list.concat(entry), []) : []
                delegate: Label { required property string modelData; required property int index; text: modelData; opacity: index % 2 ? 1 : 0.7 }
            }
        }
    }
    GroupBox {
        visible: page.device.connected
        title: "Activity"
        Layout.fillWidth: true
        RowLayout {
            spacing: 24
            Label { text: page.event || "Press a button or move the stick"; font.family: "monospace" }
            Label { text: page.action }
        }
    }
    GroupBox {
        visible: page.device.connected
        title: "Mapping"
        Layout.fillWidth: true
        ColumnLayout {
            width: parent.width
            TextArea {
                id: mapping
                Layout.fillWidth: true
                wrapMode: TextEdit.Wrap
                font.family: "monospace"
                textFormat: TextEdit.PlainText
                text: (page.device.mapping ?? "").split(",").filter(s => s).join(",\n")
            }
            RowLayout {
                Button { text: "Apply"; onClicked: result.text = gamepads.setMapping(page.device.slot, mapping.text) ? "Applied" : "⚠ This is not a valid mapping" }
                Label { id: result }
            }
        }
    }
}
