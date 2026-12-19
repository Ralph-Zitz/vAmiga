import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import vAmiga

// Preview of the inspector: live CPU state and memory (see PARITY.md)
ApplicationWindow {
    id: window

    required property Machine machine
    property var cpu: ({})

    title: "Inspector"
    width: 760
    height: 680

    function refresh() {
        cpu = machine.cpuState(14);
        memory.refresh(Math.max(0, table.topRow), table.bottomRow);
    }

    // The macOS app refreshes the inspector every five frames
    Timer {
        interval: 83
        repeat: true
        triggeredOnStart: true
        running: window.visible
        onTriggered: window.refresh()
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 12
        spacing: 8

        RowLayout {
            spacing: 24
            Repeater {
                model: [{ name: "D", values: window.cpu.d }, { name: "A", values: window.cpu.a }]
                delegate: Column {
                    id: registers
                    required property var modelData
                    Repeater {
                        model: 8
                        delegate: Label {
                            required property int index
                            text: registers.modelData.name + index + "  " + (registers.modelData.values ? registers.modelData.values[index] : "")
                            font.family: "monospace"
                        }
                    }
                }
            }
            Column {
                Layout.alignment: Qt.AlignTop
                Repeater {
                    model: ["pc", "sr", "usp", "isp"]
                    delegate: Label {
                        required property string modelData
                        text: modelData.toUpperCase().padEnd(4) + (window.cpu[modelData] ?? "")
                        font.family: "monospace"
                    }
                }
            }
        }
        Label {
            Layout.fillWidth: true
            text: (window.cpu.program ?? []).join("\n")
            textFormat: Text.PlainText
            font.family: "monospace"
        }
        RowLayout {
            Label { text: "Memory at $" }
            TextField {
                id: address
                text: "000000"
                font.family: "monospace"
                validator: RegularExpressionValidator { regularExpression: /[0-9a-fA-F]{1,6}/ }
                onAccepted: table.positionViewAtRow(Math.floor(parseInt(text, 16) / 16), TableView.AlignTop)
            }
        }
        TableView {
            id: table
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: MemoryModel { id: memory; machine: window.machine }
            columnWidthProvider: (column) => [80, 400, 180][column]
            rowHeightProvider: () => 20
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AlwaysOn }
            delegate: Label {
                required property string display
                text: display
                textFormat: Text.PlainText
                font.family: "monospace"
                verticalAlignment: Text.AlignVCenter
            }
        }
    }
}
