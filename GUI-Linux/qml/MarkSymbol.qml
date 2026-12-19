import QtQuick

// Symbol of a breakpoint: 1 = enabled, 2 = disabled, 3 = the reason why the machine has stopped
Item {
    id: symbol
    property int mark: 0
    width: 12; height: 12

    Rectangle {
        anchors.fill: parent
        visible: symbol.mark === 1 || symbol.mark === 2
        radius: 6
        color: symbol.mark === 1 ? "#e0392d" : "#b8b8b8"
        Rectangle { anchors.centerIn: parent; visible: symbol.mark === 1; width: 7; height: 2; color: "white" }
    }
    Rectangle {
        anchors.fill: parent
        visible: symbol.mark === 3
        radius: 2
        color: "#f5b400"
        Text { anchors.centerIn: parent; text: "!"; font { pixelSize: 10; bold: true } color: "black" }
    }
}
