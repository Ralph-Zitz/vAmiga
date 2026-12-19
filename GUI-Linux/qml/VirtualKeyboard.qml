import QtQuick
import QtQuick.Controls
import QtQuick.Shapes
import vAmiga
import "KeyboardLayouts.js" as Layouts

// The keyboard of the Amiga 1000 or the Amiga 500. A left click presses a key, a
// right click holds it down
Window {
    id: window

    required property Machine machine
    property bool autoClose: false              // Close after pressing a key
    property bool narrow: false
    property var pressed: []

    readonly property string language: ({ de: "german", it: "italian" })[Qt.locale().name.substring(0, 2)] ?? "us"
    readonly property var keys: Layouts[(narrow ? "A1000" : "A500") + (language === "us" ? "ANSI" : "ISO")]

    function present(closing) {
        narrow = machine.hasBootRom();
        autoClose = closing;
        refresh();
        show();
        raise();
        requestActivate();
    }
    function refresh() { pressed = machine.pressedKeys() }
    function isDark(code) {
        if (code === 0x45 || (code >= 0x50 && code <= 0x59) || code === 0x46) return true;
        return !narrow && (code >= 0x40 && code !== 0x40 && (code < 0x4C || code > 0x4F) || code === 0x00);
    }

    title: "Virtual Keyboard"
    width: narrow ? 758 : 883
    height: narrow ? 256 : 270
    minimumWidth: width; maximumWidth: width
    minimumHeight: height; maximumHeight: height
    flags: Qt.Dialog
    color: "#c9c5b9"

    Connections {
        target: window.machine
        enabled: window.visible
        function onKeyboardChanged() { window.refresh() }
    }

    // Like in the macOS app, a click next to the keys closes a temporary keyboard
    MouseArea { anchors.fill: parent; onClicked: if (window.autoClose) window.close() }
    Shortcut { sequence: "Escape"; onActivated: window.close() }

    Label {
        anchors { right: parent.right; top: parent.top; rightMargin: 20; topMargin: 16 }
        horizontalAlignment: Text.AlignRight
        text: "Left click: press\nRight click: hold"
        font.pixelSize: 11
        color: "#706c62"
    }

    Repeater {
        model: window.keys
        delegate: Item {
            id: key

            required property var modelData
            readonly property int code: modelData[0]
            readonly property bool down: window.pressed.indexOf(code) >= 0
            readonly property bool dark: window.isDark(code)
            readonly property var label: Layouts.labels[code] ?? { generic: "" }
            readonly property var parts: (label[window.language] ?? label.generic).split(" ").filter(p => p)

            // The Return key consists of two parts (except on the keypad)
            readonly property bool bent: code === 0x44
            readonly property bool wideFoot: bent && (window.language === "us" || window.narrow)
            readonly property real notch: wideFoot ? (window.narrow ? 27 : 26) : 9

            readonly property color face: down ? "#e07060" : dark ? "#b4b2ad" : "#eceae4"
            readonly property color side: down ? "#a04034" : dark ? "#87857f" : "#b5b2a9"
            readonly property color ink: dark ? "#2c2c2c" : "#404044"

            x: modelData[1]; y: modelData[2]; width: modelData[3]; height: modelData[4]
            Accessible.role: Accessible.Button
            Accessible.name: parts.length ? parts.join(" ") : "Key " + code
            objectName: "key" + code

            component Cap: Item {
                Rectangle { anchors.fill: parent; anchors.margins: 0.5; radius: 4; color: key.side }
                Rectangle {
                    anchors { fill: parent; leftMargin: 0.5; topMargin: 0.5; rightMargin: 3; bottomMargin: 3 }
                    radius: 4
                    gradient: Gradient {
                        GradientStop { position: 0; color: Qt.darker(key.face, 1.06) }
                        GradientStop { position: 1; color: key.face }
                    }
                }
            }
            Cap { anchors.fill: parent; visible: !key.bent }

            Shape {
                anchors.fill: parent
                visible: key.bent
                preferredRendererType: Shape.CurveRenderer

                // Upper part, lower part, for both the side and the face of the key
                ShapePath {
                    strokeWidth: -1; fillColor: key.side
                    PathRectangle { x: key.wideFoot ? key.notch : 0.5; y: 0.5; width: key.width - x - 0.5; height: key.wideFoot ? key.height - 1 : key.height / 2 + 0.5; radius: 4 }
                }
                ShapePath {
                    strokeWidth: -1; fillColor: key.side
                    PathRectangle { x: key.wideFoot ? 0.5 : key.notch; y: key.wideFoot ? key.height / 2 : 0.5; width: key.width - x - 0.5; height: key.height - y - 0.5; radius: 4 }
                }
                ShapePath {
                    strokeWidth: -1; fillColor: key.face
                    PathRectangle { x: key.wideFoot ? key.notch : 0.5; y: 0.5; width: key.width - x - 3; height: key.wideFoot ? key.height - 3.5 : key.height / 2 - 2; radius: 4 }
                }
                ShapePath {
                    strokeWidth: -1; fillColor: key.face
                    PathRectangle { x: key.wideFoot ? 0.5 : key.notch; y: key.wideFoot ? key.height / 2 : 0.5; width: key.width - x - 3; height: key.height - y - 3; radius: 4 }
                }

                // The arrow
                ShapePath {
                    strokeWidth: 2; strokeColor: key.ink; fillColor: "transparent"
                    startX: key.width * 0.66; startY: 18
                    PathLine { relativeX: 0; y: key.height - 22 }
                    PathLine { x: key.width * 0.66 - 14; relativeY: 0 }
                    PathMove { relativeX: 4; relativeY: -3 }
                    PathLine { relativeX: -4; relativeY: 3 }
                    PathLine { relativeX: 4; relativeY: 3 }
                }
            }

            // The Amiga keys
            Text {
                visible: key.code === 0x66 || key.code === 0x67
                x: 10; y: 2
                text: "A"
                font { family: "serif"; italic: true; bold: true; pixelSize: 18 }
                color: key.ink
            }
            Text {
                visible: key.parts.length === 1
                x: 8; y: key.parts[0]?.length === 1 ? 4 : 5
                text: key.parts[0] ?? ""
                font.pixelSize: text.length === 1 ? 15 : 10
                color: key.ink
            }
            Repeater {
                model: key.parts.length === 2 ? key.parts : []
                delegate: Text {
                    required property string modelData
                    required property int index
                    x: 7; y: 3 + 13 * index
                    text: modelData
                    font.pixelSize: key.parts[0].length === 1 ? 11 : 9
                    color: key.ink
                }
            }

            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                onPressed: (mouse) => {
                    if (mouse.button === Qt.RightButton) { window.machine.toggleKey(key.code); return; }
                    window.machine.tapKey(key.code);
                    if (window.autoClose) window.close();
                }
            }
        }
    }
}
