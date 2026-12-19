import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root

    required property var inspector
    required property var machine
    readonly property var info: inspector.info
    readonly property bool first: inspector.cia === 0
    spacing: 8

    TabBar {
        currentIndex: root.inspector.cia
        onCurrentIndexChanged: root.inspector.cia = currentIndex
        TabButton { text: "CIA A"; width: 100 }
        TabButton { text: "CIA B"; width: 100 }
    }

    component Port: GroupBox {
        id: port
        property string letter
        property var pins: []
        Layout.fillWidth: true
        Layout.fillHeight: true
        title: "Data port " + letter
        ColumnLayout {
            Row {
                spacing: 6
                Reg { name: "Register"; nameWidth: 60; chars: 3; value: root.info["PR" + port.letter] }
                Reg { chars: 8; value: root.info["PR" + port.letter + "b"] }
            }
            Row {
                spacing: 6
                Reg { name: "Direction"; nameWidth: 60; chars: 3; value: root.info["DDR" + port.letter] }
                Reg { chars: 8; value: root.info["DDR" + port.letter + "b"] }
            }
            Grid {
                columns: 2
                flow: Grid.TopToBottom
                rows: 4
                columnSpacing: 18; rowSpacing: 4
                Repeater {
                    model: 8
                    delegate: Flag {
                        required property int index
                        text: "P" + port.letter + (7 - index) + ": " + port.pins[index]
                        on: ((port.letter === "A" ? root.info.pa : root.info.pb) >> (7 - index)) & 1
                    }
                }
            }
        }
    }
    component TimerBox: GroupBox {
        id: timer
        property string letter
        readonly property string key: "T" + letter
        Layout.fillWidth: true
        Layout.fillHeight: true
        title: "Timer " + letter
        ColumnLayout {
            Row {
                spacing: 12
                Reg { name: "Counter"; value: root.info[timer.key] }
                Reg { name: "Latch"; value: root.info[timer.key + "latch"] }
            }
            Flag { text: "Running"; on: !!root.info[timer.key + "running"] }
            Flag { text: "One Shot Mode"; on: !!root.info[timer.key + "oneShot"] }
            Flag { text: "Toggle output"; on: !!root.info[timer.key + "toggle"] }
            Flag { text: "Output on " + (timer.letter === "A" ? "PB6" : "PB7"); on: !!root.info[timer.key + "pbout"] }
        }
    }

    GridLayout {
        columns: 2
        columnSpacing: 8; rowSpacing: 8
        Port {
            letter: "A"
            pins: root.first ? ["GAME1", "GAME0", "/RDY", "/TK0", "/WPRO", "/CHNG", "LED", "OVL"]
                             : ["/DTR", "/RTS", "/CD", "/CTS", "/DSR", "SEL", "POUT", "BUSY"]
        }
        Port {
            letter: "B"
            pins: root.first ? ["DATA7", "DATA6", "DATA5", "DATA4", "DATA3", "DATA2", "DATA1", "DATA0"]
                             : ["/MTR", "/SEL3", "/SEL2", "/SEL1", "/SEL0", "/SIDE", "DIR", "/STEP"]
        }
        TimerBox { letter: "A" }
        TimerBox { letter: "B" }
        GroupBox {
            title: "Interrupts"
            Layout.fillWidth: true
            Layout.fillHeight: true
            ColumnLayout {
                Row {
                    spacing: 6
                    Reg { name: "Mask Register"; nameWidth: 90; chars: 3; value: root.info.IMR }
                    Reg { chars: 8; value: root.info.IMRb }
                }
                Row {
                    spacing: 6
                    Reg { name: "Control Register"; nameWidth: 90; chars: 3; value: root.info.ICR }
                    Reg { chars: 8; value: root.info.ICRb }
                }
                Flag { text: "IRQ line grounded"; on: root.info.irq === false }
            }
        }
        GroupBox {
            title: "Counter and serial shift register"
            Layout.fillWidth: true
            Layout.fillHeight: true
            ColumnLayout {
                Reg { name: "24-bit counter"; nameWidth: 90; chars: 12; value: root.info.TOD }
                Reg { name: "Interrupts at"; nameWidth: 90; chars: 12; value: root.info.ALARM }
                Flag { text: "Interrupts enabled"; on: !!root.info.todIrq }
                Row {
                    spacing: 6
                    Reg { name: "Serial shift"; nameWidth: 90; chars: 3; value: root.info.SDR }
                    Label { text: "↔"; anchors.verticalCenter: parent.verticalCenter }
                    Reg { chars: 8; value: root.info.SSR }
                }
            }
        }
    }
}
