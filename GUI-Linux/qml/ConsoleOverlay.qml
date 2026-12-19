import QtQuick
import QtQuick.Controls
import vAmiga

// RetroShell, shown on top of the picture
Rectangle {
    id: overlay

    required property Machine machine
    property bool shown: false
    readonly property bool animating: fade.running

    signal closed()

    function open() { if (!shown) { shown = true; edit.forceActiveFocus() } }
    function close() { if (shown) { shown = false; closed() } }
    function grabFocus() { edit.forceActiveFocus() }
    function toggle() { if (shown) close(); else open() }

    color: "#cc606060"
    opacity: shown ? 1 : 0
    visible: opacity > 0
    Behavior on opacity { NumberAnimation { id: fade; duration: 250 } }

    Console {
        id: shell
        machine: overlay.machine
        document: edit.textDocument
        active: overlay.visible

        // Follow the output
        onUpdated: Qt.callLater(() => flick.contentY = Math.max(0, flick.contentHeight - flick.height))
    }
    Flickable {
        id: flick
        anchors.fill: parent
        contentWidth: width
        contentHeight: edit.height
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        interactive: false                      // Leave dragging to the text selection
        onHeightChanged: contentY = Math.max(0, contentHeight - height)
        ScrollBar.vertical: ScrollBar {}

        TextEdit {
            id: edit
            width: flick.width
            padding: 5
            readOnly: true
            selectByMouse: true
            persistentSelection: true
            wrapMode: TextEdit.Wrap
            textFormat: TextEdit.PlainText
            font { family: "monospace"; pixelSize: 14; weight: Font.Medium }
            color: ["#cfcfff", "#ffdfdf", "#dfffdf", "#dfffdf"][shell.shell] ?? "#cfcfff"
            selectionColor: "#8090c0"

            Keys.onPressed: (event) => {
                const menu = (event.modifiers & Qt.ControlModifier) && (event.modifiers & (Qt.ShiftModifier | Qt.AltModifier));
                if (event.key === Qt.Key_Escape) overlay.close();
                else if (menu && event.key === Qt.Key_C) edit.copy();
                else if (menu && event.key === Qt.Key_V) shell.paste();
                else if (menu) return;
                else shell.press(event.key, event.modifiers, event.text);
                event.accepted = true;
            }
        }
    }
    WheelHandler {
        onWheel: (event) => {
            const step = event.pixelDelta.y || event.angleDelta.y / 2;
            flick.contentY = Math.max(0, Math.min(flick.contentHeight - flick.height, flick.contentY - step));
        }
    }
}
