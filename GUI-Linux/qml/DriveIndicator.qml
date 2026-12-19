import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Shows the state of a floppy drive or hard drive in the status bar
RowLayout {
    id: indicator

    required property var drive
    required property bool hard
    property bool showName: true
    signal clicked

    readonly property color dark: "#205020"
    spacing: 4

    Rectangle {
        implicitWidth: 12; implicitHeight: 6; radius: 2
        color: indicator.drive.writing ? "#ff4030"
             : (indicator.drive.motor || indicator.drive.reading) ? "#30e040" : indicator.dark
        border.color: "#40000000"
    }
    Label { text: String(indicator.drive.cylinder).padStart(2, "0"); font.family: "monospace" }
    IconButton {
        implicitWidth: 24; implicitHeight: 24; padding: 2
        icon.width: 16; icon.height: 16
        symbol: indicator.hard ? "hdd" : "disk"
        opacity: indicator.drive.hasDisk ? 1 : 0.35
        tint: indicator.drive.modified ? "#e08020" : palette.buttonText
        tip: (indicator.hard ? "Hd" : "Df") + indicator.drive.nr + ": "
             + (indicator.drive.hasDisk ? (indicator.drive.name || "Unnamed disk")
                + (indicator.drive.writeProtected ? ", write-protected" : "")
                + (indicator.drive.modified ? ", modified" : "") : "empty")
        onClicked: indicator.clicked()
    }
    IconButton {
        visible: indicator.drive.hasDisk && indicator.drive.writeProtected
        implicitWidth: 16; implicitHeight: 20; padding: 0
        icon.width: 11; icon.height: 11
        symbol: "lock"
        enabled: false
    }
    Label {
        visible: indicator.showName && indicator.drive.hasDisk && text
        text: indicator.drive.name
        elide: Text.ElideMiddle
        Layout.maximumWidth: 130
    }
}
