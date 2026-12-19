import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

SettingsPage {
    id: page

    required property var machine
    required property var window

    Repeater {
        model: [
            { nr: 0, title: "Remote Shell Server", info: "Gives access to RetroShell, the command console of the emulator." },
            { nr: 1, title: "JSON RPC Server", info: "Executes RetroShell commands that are sent in the JSON RPC format." },
            { nr: 3, title: "Prometheus Server", info: "Provides performance data for monitoring tools." },
            { nr: 4, title: "Serial Port Server", info: "Connects the serial port of the Amiga with a network port." }
        ]
        delegate: GroupBox {
            id: server
            required property var modelData
            readonly property int state: page.machine.servers[modelData.nr]
            title: modelData.title
            Layout.fillWidth: true
            GridLayout {
                columns: 4
                columnSpacing: 12
                OptionCheck { text: "Enabled"; machine: page.machine; option: "SRV.ENABLE"; ids: [server.modelData.nr] }
                Label { text: "Port:" }
                OptionSpin { machine: page.machine; option: "SRV.PORT"; ids: [server.modelData.nr]; from: 0; to: 65535 }
                Label {
                    text: "●  " + ["Disconnected", "Waiting", "Starting", "Listening", "Connected", "Stopping", "Invalid"][server.state]
                    color: server.state === 4 ? "#40b050" : server.state === 0 || server.state === 6 ? "#ff6050" : "#d0a020"
                }
                Label { Layout.columnSpan: 4; text: server.modelData.info; opacity: 0.7 }
            }
        }
    }
}
