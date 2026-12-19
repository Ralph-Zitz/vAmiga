import QtQuick
import QtQuick.Controls

// Shows the value of a register, optionally with a name in front of it
Row {
    id: reg

    property string name
    property var value: ""
    property int chars: 5               // Number of characters to reserve space for
    property int nameWidth: 0           // Aligns the values of several registers
    property color tint: palette.text

    spacing: 6
    Label {
        visible: text
        anchors.verticalCenter: parent.verticalCenter
        width: reg.nameWidth || implicitWidth
        text: reg.name
        font.pixelSize: 11
    }
    Rectangle {
        width: Math.max(metrics.advanceWidth, content.implicitWidth) + 10
        height: 19
        radius: 2
        color: palette.base
        border { width: 1; color: Qt.alpha(palette.text, 0.18) }
        TextMetrics { id: metrics; font: content.font; text: "0".repeat(reg.chars) }
        Label {
            id: content
            anchors { right: parent.right; rightMargin: 5; verticalCenter: parent.verticalCenter }
            text: reg.value ?? ""
            textFormat: Text.PlainText
            color: reg.tint
            font { family: "monospace"; pixelSize: 11 }
        }
    }
}
