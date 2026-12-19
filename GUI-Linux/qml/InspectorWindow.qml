import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import vAmiga

// Shows the state of all components of the Amiga
ApplicationWindow {
    id: window

    required property Machine machine
    property int nr: 0
    property alias panel: inspector.panel
    property bool disposable: true                  // Destroy the window when it is closed
    readonly property alias provider: inspector
    signal another

    readonly property var panels: ["CPU", "Memory", "Bus", "CIA", "Agnus", "Copper", "Blitter", "Denise", "Paula", "Ports", "Events"]

    title: (nr ? "Inspector " + (nr + 1) : "Inspector") + " – " + panel
    width: 860
    height: 600
    minimumWidth: 480
    minimumHeight: 300
    font.pixelSize: 12

    Inspector {
        id: inspector
        machine: window.machine
        active: window.visible
    }

    header: ToolBar {
        RowLayout {
            anchors.fill: parent
            spacing: 2

            component Step: IconButton { enabled: window.machine.powered && !window.machine.running }
            IconButton {
                symbol: window.machine.running ? "pause" : "play"
                tip: window.machine.running ? "Pause" : "Run"
                enabled: window.machine.powered
                onClicked: window.machine.toggleRun()
            }
            Step { symbol: "stepover"; tip: "Step over"; onClicked: window.machine.stepOver() }
            Step { symbol: "stepinto"; tip: "Step into"; onClicked: window.machine.stepInto() }
            Step { symbol: "endline"; tip: "Finish the line"; onClicked: window.machine.finishLine() }
            Step { symbol: "endframe"; tip: "Finish the frame"; onClicked: window.machine.finishFrame() }
            ToolSeparator {}
            Label {
                text: inspector.timeStamp
                font { family: "monospace"; pixelSize: 12 }
                ToolTip.visible: hover.hovered
                ToolTip.delay: 600
                ToolTip.text: "Frame, line, and cycle"
                HoverHandler { id: hover }
            }
            Item { Layout.fillWidth: true }
            ComboBox {
                model: ["Hexadecimal", "Hexadecimal, zero padded", "Decimal", "Decimal, zero padded"]
                implicitWidth: 200
                currentIndex: inspector.format
                onActivated: (index) => inspector.format = index
            }
            IconButton { symbol: "plus"; tip: "Open another inspector"; onClicked: window.another() }
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        ListView {
            Layout.preferredWidth: 92
            Layout.fillHeight: true
            topMargin: 6
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: window.panels
            delegate: ItemDelegate {
                required property string modelData
                width: ListView.view.width
                implicitHeight: 28
                text: modelData
                highlighted: window.panel === modelData
                onClicked: window.panel = modelData
            }
        }
        ToolSeparator { Layout.fillHeight: true }
        // Scrolls if the window is too small for the panel
        Flickable {
            id: area
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: 8
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            contentWidth: Math.max(width, content.item?.implicitWidth ?? 0)
            contentHeight: Math.max(height, content.item?.implicitHeight ?? 0)
            ScrollBar.vertical: ScrollBar {}
            ScrollBar.horizontal: ScrollBar {}

            Loader {
                id: content
                width: area.contentWidth
                height: area.contentHeight
                property string file: "Inspector" + window.panel + ".qml"
                function load() { setSource(file, { inspector: inspector, machine: window.machine }) }
                onFileChanged: load()
                Component.onCompleted: load()
            }
        }
    }

    Shortcut { sequence: "Ctrl+Shift+P"; onActivated: window.machine.toggleRun() }
    Shortcut { sequences: ["F10", "Ctrl+Shift+F10"]; onActivated: if (!window.machine.running) window.machine.stepOver() }
    Shortcut { sequences: ["F11", "Ctrl+Shift+F11"]; onActivated: if (!window.machine.running) window.machine.stepInto() }
}
