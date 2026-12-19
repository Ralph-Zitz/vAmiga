import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Shows the state of a floppy drive in the status bar
RowLayout {
    required property var modelData
    spacing: 4

    Rectangle {
        implicitWidth: 12; implicitHeight: 6; radius: 2
        color: modelData.writing ? "#ff4030" : modelData.motor ? "#30e040" : "#205020"
        border.color: "#40000000"
    }
    Label { text: "Df" + modelData.nr + " " + String(modelData.cylinder).padStart(2, "0"); font.family: "monospace" }
    Label {
        visible: modelData.hasDisk
        text: modelData.name || "Disk"
        elide: Text.ElideMiddle
        Layout.maximumWidth: 160
    }
}
