import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Edits the breakpoints or the watchpoints
ColumnLayout {
    id: guards

    required property var inspector
    required property int kind          // See Inspector::GuardKind
    required property var model

    signal picked(var addr)
    spacing: 4

    Rectangle {
        implicitWidth: 120
        implicitHeight: 100
        Layout.fillWidth: true
        Layout.fillHeight: true
        color: palette.base
        border { width: 1; color: Qt.alpha(palette.text, 0.18) }

        ListView {
            id: list
            anchors { fill: parent; margins: 1 }
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: guards.model
            ScrollBar.vertical: ScrollBar {}

            delegate: Item {
                id: line
                required property int index
                required property var cells
                required property int mark
                required property int tone
                required property var addr
                width: list.width
                height: 24

                MarkSymbol {
                    x: 6; anchors.verticalCenter: parent.verticalCenter; mark: line.mark
                    MouseArea {
                        anchors { fill: parent; margins: -6 }
                        onClicked: { guards.inspector.toggleGuard(guards.kind, line.index); guards.picked(line.addr) }
                    }
                }
                TextInput {
                    id: address
                    x: 28
                    width: parent.width - 60
                    anchors.verticalCenter: parent.verticalCenter
                    text: line.cells[0]
                    readOnly: true
                    selectByMouse: true
                    color: line.tone === 1 && readOnly ? Qt.alpha(palette.text, 0.5) : palette.text
                    selectionColor: palette.highlight
                    selectedTextColor: palette.highlightedText
                    font { family: "monospace"; pixelSize: 12 }
                    function restore() { readOnly = true; text = Qt.binding(() => line.cells[0]); deselect() }
                    onAccepted: { if (text !== line.cells[0]) guards.inspector.moveGuard(guards.kind, line.index, text); restore() }
                    onActiveFocusChanged: if (!activeFocus) restore()
                    Keys.onEscapePressed: restore()
                    MouseArea {
                        anchors.fill: parent
                        enabled: address.readOnly
                        onClicked: guards.picked(line.addr)
                        // Addresses are always entered as hexadecimal numbers
                        onDoubleClicked: {
                            address.readOnly = false;
                            address.text = line.addr.toString(16).toUpperCase();
                            address.forceActiveFocus();
                            address.selectAll();
                        }
                    }
                }
                IconButton {
                    anchors { right: parent.right; rightMargin: 4; verticalCenter: parent.verticalCenter }
                    symbol: "trash"; tip: "Remove"
                    implicitWidth: 22; implicitHeight: 22; padding: 3
                    onClicked: guards.inspector.removeGuard(guards.kind, line.index)
                }
            }
        }
    }
    TextField {
        Layout.fillWidth: true
        placeholderText: "Add address"
        font.family: "monospace"
        validator: RegularExpressionValidator { regularExpression: /\$?[0-9a-fA-F]{0,6}/ }
        onAccepted: if (guards.inspector.moveGuard(guards.kind, -1, text)) clear(); else selectAll()
    }
}
