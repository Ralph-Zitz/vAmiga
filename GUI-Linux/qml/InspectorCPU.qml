import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

RowLayout {
    id: root

    required property var inspector
    required property var machine
    readonly property var info: inspector.info
    readonly property bool has10: info.revision > 0         // At least a 68010
    readonly property bool has20: info.revision > 1         // At least a 68EC020

    spacing: 8

    component Syntax: RowLayout {
        Label { text: "Syntax:" }
        OptionCombo {
            machine: root.machine; option: "CPU.DASM_REVISION"; implicitWidth: 100
        }
        OptionCombo {
            machine: root.machine; option: "CPU.DASM_SYNTAX"; implicitWidth: 120
            choices: [{ text: "Motorola", value: 0 }, { text: "MIT", value: 1 }, { text: "GNU", value: 2 }, { text: "GNU MIT", value: 3 }, { text: "Musashi", value: 4 }]
        }
    }

    GroupBox {
        title: "Registers"
        Layout.fillHeight: true
        Column {
            spacing: 3
            Row {
                spacing: 8
                Repeater {
                    model: ["D", "A"]
                    delegate: Column {
                        id: bank
                        required property string modelData
                        spacing: 3
                        Repeater {
                            model: 8
                            delegate: Reg {
                                required property int index
                                name: bank.modelData + index; nameWidth: 18; chars: 9
                                value: root.info[bank.modelData]?.[index]
                            }
                        }
                    }
                }
            }
            Item { width: 1; height: 4 }
            Grid {
                columns: 2
                columnSpacing: 8; rowSpacing: 3
                Reg { name: "PC"; nameWidth: 32; chars: 9; value: root.info.PC }
                Reg { name: "IRD"; nameWidth: 32; value: root.info.IRD }
                Reg { name: "ISP"; nameWidth: 32; chars: 9; value: root.info.ISP }
                Reg { name: "IRC"; nameWidth: 32; value: root.info.IRC }
                Reg { name: "USP"; nameWidth: 32; chars: 9; value: root.info.USP }
                Reg { name: "SFC"; nameWidth: 32; chars: 2; value: root.info.SFC; opacity: root.has10 ? 1 : 0 }
                Reg { name: "VBR"; nameWidth: 32; chars: 9; value: root.info.VBR; opacity: root.has10 ? 1 : 0 }
                Reg { name: "DFC"; nameWidth: 32; chars: 2; value: root.info.DFC; opacity: root.has10 ? 1 : 0 }
                Reg { name: "MSP"; nameWidth: 32; chars: 9; value: root.info.MSP; visible: root.has20 }
                Reg { name: "CACR"; nameWidth: 32; chars: 9; value: root.info.CACR; visible: root.has20 }
                Reg { name: "CAAR"; nameWidth: 32; chars: 9; value: root.info.CAAR; visible: root.has20 }
            }
            Item { width: 1; height: 4 }
            Flags {
                names: root.has20 ? ["T1", "T0", "S", "M", "", "I2", "I1", "I0"] : ["T", "", "S", "", "", "I2", "I1", "I0"]
                bits: root.info.sr ?? 0; low: 8
            }
            Flags { names: ["X", "N", "Z", "V", "C"]; bits: root.info.sr ?? 0 }
            Row {
                spacing: 10
                Flags { names: ["IPL2", "IPL1", "IPL0"]; bits: root.info.ipl ?? 0 }
                Flags { names: ["FC2", "FC1", "FC0"]; bits: root.info.fc ?? 0 }
                Flags { names: ["HLT"]; bits: root.info.halt ? 1 : 0 }
            }
        }
    }
    ColumnLayout {
        spacing: 4
        TabBar {
            id: tabs
            Layout.fillWidth: true
            currentIndex: root.inspector.cpuTab
            onCurrentIndexChanged: root.inspector.cpuTab = currentIndex
            TabButton { text: "Program" }
            TabButton { text: "Trace" }
            TabButton { text: "Debug" }
        }
        StackLayout {
            currentIndex: tabs.currentIndex

            ColumnLayout {
                DataTable {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    model: root.inspector.program
                    marks: true
                    columns: [{ title: "Address", width: 60 }, { title: "Data", width: 130 }, { title: "Instruction", width: 0 }]
                    onMarkClicked: (row, addr) => root.inspector.cycleGuard(0, addr)
                    onRowDoubleClicked: (row, addr) => root.inspector.switchGuard(0, addr)
                }
                RowLayout {
                    Syntax {}
                    Item { Layout.fillWidth: true }
                    TextField {
                        placeholderText: "Go to address"
                        font.family: "monospace"
                        implicitWidth: 120
                        validator: RegularExpressionValidator { regularExpression: /\$?[0-9a-fA-F]{0,6}/ }
                        onAccepted: root.inspector.goTo(text)
                    }
                }
            }
            ColumnLayout {
                DataTable {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    model: root.inspector.trace
                    columns: [{ title: "PC", width: 60 }, { title: "Flags", width: 120 }, { title: "Instruction", width: 0 }]
                }
                RowLayout {
                    Syntax {}
                    Item { Layout.fillWidth: true }
                    Button { text: "Clear"; onClicked: root.inspector.clearTrace() }
                }
            }
            RowLayout {
                spacing: 8
                GroupBox {
                    title: "Breakpoints"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    GuardList {
                        anchors.fill: parent
                        inspector: root.inspector; kind: 0; model: root.inspector.breakpoints
                        onPicked: (addr) => root.inspector.goTo(addr.toString(16))
                    }
                }
                GroupBox {
                    title: "Watchpoints"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    GuardList { anchors.fill: parent; inspector: root.inspector; kind: 1; model: root.inspector.watchpoints }
                }
            }
        }
    }
}
