import QtQuick
import QtQuick.Controls

// Shows whether a bit is set. It cannot be changed
Row {
    id: flag

    property string text
    property bool on
    property bool above: false          // Put the text above the symbol

    spacing: 5
    opacity: enabled ? 1 : 0.4
    Accessible.role: Accessible.CheckBox
    Accessible.name: text
    Accessible.checked: on

    Rectangle {
        anchors.verticalCenter: parent.verticalCenter
        width: 13; height: 13; radius: 3
        color: flag.on ? palette.highlight : palette.base
        border { width: 1; color: flag.on ? palette.highlight : Qt.alpha(palette.text, 0.3) }
        Text {
            anchors.centerIn: parent
            visible: flag.on
            text: "✓"
            font { pixelSize: 10; bold: true }
            color: palette.highlightedText
        }
    }
    Label { anchors.verticalCenter: parent.verticalCenter; visible: text; text: flag.text; font.pixelSize: 11 }
}
