import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

RowLayout {
    id: root

    required property var inspector
    required property var machine
    readonly property var info: inspector.info
    spacing: 8

    component List: GroupBox {
        id: list
        property int nr
        property alias model: table.model
        property bool symbolic
        signal formatted(bool symbolic)
        title: "Copper List " + (nr + 1)
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.preferredWidth: 100
        Layout.minimumWidth: 244
        ColumnLayout {
            anchors.fill: parent
            DataTable {
                id: table
                implicitWidth: 236
                Layout.fillWidth: true
                Layout.fillHeight: true
                marks: true
                columns: [{ title: "Address", width: 46 }, { title: "Instruction", width: 0 }]
                onMarkClicked: (row, addr) => root.inspector.cycleGuard(2, addr)
                onRowDoubleClicked: (row, addr) => root.inspector.switchGuard(2, addr)
            }
            RowLayout {
                ComboBox {
                    model: ["Binary", "Symbolic"]
                    implicitWidth: 100
                    currentIndex: list.symbolic ? 1 : 0
                    onActivated: (index) => list.formatted(index === 1)
                }
                Item { Layout.fillWidth: true }
                ToolButton { text: "−"; onClicked: root.inspector.resizeCopperList(list.nr, -1) }
                ToolButton { text: "+"; onClicked: root.inspector.resizeCopperList(list.nr, 1) }
            }
        }
    }

    List { nr: 0; model: root.inspector.copperList1; symbolic: root.inspector.symbolic1; onFormatted: (s) => root.inspector.symbolic1 = s }
    List { nr: 1; model: root.inspector.copperList2; symbolic: root.inspector.symbolic2; onFormatted: (s) => root.inspector.symbolic2 = s }
    ColumnLayout {
        Layout.maximumWidth: 158
        spacing: 8
        GroupBox {
            title: "Registers"
            Layout.fillWidth: true
            Column {
                spacing: 4
                Reg { name: "COP1LC"; nameWidth: 50; chars: 8; value: root.info.COP1LC }
                Reg { name: "COP2LC"; nameWidth: 50; chars: 8; value: root.info.COP2LC }
                Reg { name: "COP1INS"; nameWidth: 50; chars: 8; value: root.info.COP1INS }
                Reg { name: "COP2INS"; nameWidth: 50; chars: 8; value: root.info.COP2INS }
                Row {
                    Reg { name: "COPPC"; nameWidth: 50; chars: 8; value: root.info.COPPC }
                    IconButton {
                        symbol: "find"; tip: "Find in the lists"
                        implicitWidth: 22; implicitHeight: 20; padding: 2
                        onClicked: root.inspector.findCopper()
                    }
                }
                Flag { text: "CDANG"; on: !!root.info.cdang }
            }
        }
        GroupBox {
            title: "Breakpoints"
            Layout.fillWidth: true
            Layout.fillHeight: true
            GuardList { anchors.fill: parent; inspector: root.inspector; kind: 2; model: root.inspector.copperBreakpoints }
        }
    }
}
