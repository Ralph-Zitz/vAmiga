import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ToolBar {
    id: bar

    required property var machine
    required property var display
    signal driveClicked(int nr)
    signal serverClicked
    signal trackClicked

    property real gpuFps: 0
    property var activity: ({ text: "", level: 0 })
    readonly property bool trouble: machine.servers.indexOf(6) >= 0
    readonly property bool connected: machine.servers.indexOf(4) >= 0
    readonly property bool listening: machine.servers.some(s => s > 0 && s < 4)

    // The drives share four slots, like in the macOS app
    readonly property var slots: machine.drives.filter(d => d.connected).map(d => ({ drive: d, hard: false }))
        .concat(machine.hardDrives.filter(d => d.connected).map(d => ({ drive: d, hard: true }))).slice(0, 4)

    Connections {
        target: bar.machine
        function onMetricsChanged() {
            bar.gpuFps = bar.display.measureFps();
            bar.activity = bar.machine.activity(type.currentValue, bar.gpuFps);
        }
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 8
        anchors.rightMargin: 8
        spacing: 10

        Rectangle {
            implicitWidth: 18; implicitHeight: 6; radius: 2
            color: Qt.rgba(0.25 + 0.75 * bar.machine.powerLed, 0.1, 0.1, 1)
            border.color: "#40000000"
        }
        Repeater {
            model: 4
            delegate: Loader {
                required property int index
                readonly property var slot: bar.slots[index]
                active: slot !== undefined
                visible: active && bar.width > 380 + 110 * index
                sourceComponent: DriveIndicator {
                    drive: slot.drive
                    hard: slot.hard
                    showName: bar.width > 1000 || bar.slots.length === 1
                    onClicked: if (!hard) bar.driveClicked(drive.nr)
                }
            }
        }
        Item { Layout.fillWidth: true }

        Label {
            visible: bar.display.mouseGrabbed && bar.width > 860
            text: "Ctrl+Alt+G releases the mouse"
            opacity: 0.7
        }
        Label {
            visible: bar.display.softwareRendering
            text: "⚠ Software rendering"
            color: "#ff8040"
            font.bold: true
            HoverHandler { id: warning }
            ToolTip.visible: warning.hovered
            ToolTip.text: "No graphics card is used: " + bar.display.gpu + ". Check your graphics driver."
        }
        Row {
            IconButton {
                visible: bar.machine.halted; symbol: "halt"; tint: "#ff5040"
                tip: "The CPU has halted after a double fault"
                implicitWidth: 26; padding: 3; icon.width: 17; icon.height: 17
            }
            IconButton {
                visible: bar.machine.tracking || bar.machine.infoText; symbol: "track"
                tint: bar.machine.infoText ? "#ff8040" : palette.buttonText
                tip: bar.machine.infoText || "Track mode: debugging slows down the emulator"
                implicitWidth: 26; padding: 3; icon.width: 17; icon.height: 17
                onClicked: bar.trackClicked()
            }
            IconButton {
                visible: bar.trouble || bar.connected || bar.listening; symbol: "server"
                tint: bar.trouble ? "#ff5040" : bar.connected ? "#40b050" : "#d0a020"
                tip: bar.trouble ? "A remote server has failed" : bar.connected ? "A client is connected" : "A remote server is running"
                implicitWidth: 26; padding: 3; icon.width: 17; icon.height: 17
                onClicked: bar.serverClicked()
            }
            IconButton {
                visible: !bar.machine.hasAudio || bar.machine.muted || bar.machine.warping; symbol: "mute"
                tip: bar.machine.hasAudio ? "Muted" : "No audio device is available"
                tint: bar.machine.hasAudio ? palette.buttonText : "#ff5040"
                implicitWidth: 26; padding: 3; icon.width: 17; icon.height: 17
            }
            IconButton {
                visible: bar.machine.running
                symbol: bar.machine.warping ? "warpon" : "warp"
                tint: bar.machine.warping ? "#ff8040" : palette.buttonText
                tip: "Warp mode: " + ["during disk activity", "never", "always"][bar.machine.warpMode]
                implicitWidth: 26; padding: 3; icon.width: 17; icon.height: 17
                onClicked: bar.machine.toggleWarp()
            }
        }
        ComboBox {
            id: type
            visible: bar.machine.running && bar.width > 560
            implicitWidth: 92; implicitHeight: 24
            focusPolicy: Qt.NoFocus
            textRole: "text"; valueRole: "value"
            model: [{ text: "CPU", value: 0 }, { text: "Frames", value: 1 }, { text: "Load", value: 2 },
                    { text: "Display", value: 3 }, { text: "Audio", value: 4 }]
            currentIndex: prefs.number("View.Activity")
            onActivated: { prefs.set("View.Activity", currentIndex); bar.display.forceActiveFocus() }
        }
        Column {
            visible: bar.machine.running
            spacing: 2
            Label {
                width: 90
                text: bar.activity.text
                font.pixelSize: 11
                horizontalAlignment: Text.AlignHCenter
            }
            Rectangle {
                width: 90; height: 4; radius: 2
                color: "#50808080"
                Rectangle {
                    readonly property real level: Math.max(0, Math.min(1, bar.activity.level))
                    readonly property var colors: bar.activity.load
                        ? ["#40b050", "#40b050", "#40b050", "#d0a020", "#ff5040"]
                        : ["#ff5040", "#d0a020", "#40b050", "#d0a020", "#ff5040"]
                    width: parent.width * level; height: parent.height; radius: 2
                    color: colors[level < 0.15 ? 0 : level < 0.4 ? 1 : level < 0.6 ? 2 : level < 0.85 ? 3 : 4]
                }
            }
        }
        SpinBox {
            visible: bar.machine.running && bar.width > 640
            implicitWidth: 92; implicitHeight: 24
            focusPolicy: Qt.NoFocus
            from: 50; to: 200; stepSize: 5
            value: bar.machine.speed
            textFromValue: (v) => v + " %"
            onValueModified: { bar.machine.speed = value; bar.display.forceActiveFocus() }
            ToolTip.visible: hovered
            ToolTip.delay: 600
            ToolTip.text: "Speed. Double-click to reset"
            TapHandler { onDoubleTapped: bar.machine.speed = 100 }
        }
        Label { visible: !bar.machine.running; text: bar.machine.powered ? "Paused" : "Off" }
    }
}
