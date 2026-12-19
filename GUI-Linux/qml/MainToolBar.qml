import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The toolbar. Its contents are defined in the preferences ("View.ToolBarItems")
ToolBar {
    id: toolbar

    required property var machine
    required property var window
    readonly property var groups: (prefs.revision, prefs.text("View.ToolBarItems").split(",").filter(g => g))

    Component {
        id: settings
        IconButton { symbol: "gear"; tip: "Settings"; onClicked: toolbar.window.showSettings() }
    }
    Component {
        id: inspectors
        Row {
            IconButton { symbol: "inspect"; tip: "Inspector"; onClicked: toolbar.window.showInspector() }
            IconButton { symbol: "gauge"; tip: "Dashboard"; onClicked: toolbar.window.showDashboard() }
            IconButton { symbol: "console"; tip: "Console"; onClicked: toolbar.window.toggleConsole() }
        }
    }
    Component {
        id: snapshots
        Row {
            IconButton {
                symbol: "take"; tip: "Take a snapshot"; enabled: toolbar.machine.powered
                onClicked: toolbar.machine.takeSnapshot()
            }
            IconButton {
                symbol: "restore"; tip: "Restore the latest snapshot"; enabled: toolbar.machine.snapshots.length > 0
                onClicked: toolbar.machine.restoreSnapshot()
            }
            IconButton { symbol: "history"; tip: "Browse snapshots"; onClicked: toolbar.window.browseSnapshots() }
        }
    }
    Component {
        id: ports
        Row {
            PortMenu { port: 1; device: toolbar.machine.gameDevice1; onSelected: (d) => toolbar.machine.gameDevice1 = d }
            PortMenu { port: 2; device: toolbar.machine.gameDevice2; onSelected: (d) => toolbar.machine.gameDevice2 = d }
        }
    }
    Component {
        id: keyboard
        IconButton { symbol: "keyboard"; tip: "Virtual keyboard"; onClicked: toolbar.window.showKeyboard(true) }
    }
    Component {
        id: controls
        Row {
            IconButton {
                symbol: toolbar.machine.running ? "pause" : "play"
                tip: toolbar.machine.running ? "Pause" : "Run"
                enabled: toolbar.machine.powered
                onClicked: toolbar.machine.toggleRun()
            }
            IconButton {
                symbol: "reset"; tip: "Reset"; enabled: toolbar.machine.powered
                onClicked: toolbar.machine.reset()
            }
            IconButton {
                symbol: "power"
                tip: toolbar.machine.powered ? "Power off" : "Power on"
                tint: toolbar.machine.powered ? "#40b050" : palette.buttonText
                enabled: toolbar.machine.hasRom
                onClicked: toolbar.machine.togglePower()
            }
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        Repeater {
            model: toolbar.groups
            delegate: Loader {
                required property string modelData
                Layout.fillWidth: modelData === "-"
                sourceComponent: ({ settings, inspectors, snapshots, ports, keyboard, controls })[modelData] ?? null
            }
        }
    }
    TapHandler {
        acceptedButtons: Qt.RightButton
        onTapped: toolbar.window.customizeToolBar()
    }
}
