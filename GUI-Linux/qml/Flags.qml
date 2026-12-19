import QtQuick
import QtQuick.Controls

// Shows the bits of a register side by side, with their names above them
Row {
    id: flags

    property var names: []              // Starting with the highest bit. Empty names are skipped
    property var bits: 0                // The value
    property int low: 0                 // Position of the last bit

    spacing: 3
    Repeater {
        model: flags.names.length
        delegate: Column {
            required property int index
            readonly property string name: flags.names[index]
            visible: name
            spacing: 1
            Label {
                anchors.horizontalCenter: parent.horizontalCenter
                text: parent.name
                font.pixelSize: 9
            }
            Flag {
                anchors.horizontalCenter: parent.horizontalCenter
                on: (flags.bits >> (flags.low + flags.names.length - 1 - parent.index)) & 1
            }
        }
    }
}
