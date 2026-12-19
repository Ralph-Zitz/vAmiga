import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: root

    required property var inspector
    required property var machine
    readonly property var info: inspector.info
    implicitWidth: content.implicitWidth
    implicitHeight: content.implicitHeight

    component Word: Reg { chars: 16 }

    GridLayout {
        id: content
        anchors { left: parent.left; right: parent.right; top: parent.top }
        columns: 2
        columnSpacing: 8; rowSpacing: 8

        GroupBox {
            title: "Blitter Control"
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignTop
            Column {
                spacing: 5
                Repeater {
                    model: 2
                    delegate: Row {
                        id: con
                        required property int index
                        spacing: 4
                        Reg { name: "BLTCON" + con.index; nameWidth: 56; chars: 2; value: root.info["CON" + con.index + "a"] }
                        Reg { chars: 2; value: root.info["CON" + con.index + "b"] }
                        Reg { chars: 3; value: root.info["CON" + con.index + "c"] }
                    }
                }
                Grid {
                    columns: 2
                    columnSpacing: 16; rowSpacing: 4
                    Flag { text: "Exclusive Fill"; on: (root.info.bltcon1 & 0x10) !== 0 }
                    Flag { text: "Inclusive Fill"; on: (root.info.bltcon1 & 0x08) !== 0 }
                    Flag { text: "Fill Carry In"; on: (root.info.bltcon1 & 0x04) !== 0 }
                    Flag { text: "Descending"; on: (root.info.bltcon1 & 0x02) !== 0 }
                    Flag { text: "Line Mode"; on: (root.info.bltcon1 & 0x01) !== 0 }
                    Flag { text: "BBUSY"; on: !!root.info.bbusy }
                }
            }
        }
        GroupBox {
            title: "Blitter Data"
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignTop
            Grid {
                columns: 4
                columnSpacing: 10; rowSpacing: 4
                Item { width: 1; height: 14 }
                Repeater { model: ["Hold", "Old", "New"]; delegate: Label { required property string modelData; text: modelData; font.pixelSize: 11 } }
                Repeater {
                    model: 16
                    delegate: Loader {
                        id: cell
                        required property int index
                        readonly property string channel: "ABCD"[index >> 2]
                        readonly property string key: channel + ["", "hold", "old", "new"][index & 3]
                        sourceComponent: (index & 3) === 0 ? usage : root.info[key] !== undefined ? register : nothing
                        Component { id: usage; Flag { text: "Channel " + cell.channel; on: (root.info.bltcon0 & (0x800 >> (cell.index >> 2))) !== 0 } }
                        Component { id: register; Reg { value: root.info[cell.key] } }
                        Component { id: nothing; Item { implicitWidth: 1; implicitHeight: 1 } }
                    }
                }
                Flag { text: "BZERO"; on: !!root.info.bzero }
            }
        }
        GroupBox {
            title: "Mask, Shift, and Fill Circuitries"
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignTop
            Column {
                spacing: 4
                Word { name: "Unmasked"; nameWidth: 70; value: root.info.maskIn }
                Row {
                    spacing: 6
                    Flag { text: "First word"; on: !!root.info.firstWord; width: 70; anchors.verticalCenter: parent.verticalCenter }
                    Word { value: root.info.AFWM }
                }
                Row {
                    spacing: 6
                    Flag { text: "Last word"; on: !!root.info.lastWord; width: 70; anchors.verticalCenter: parent.verticalCenter }
                    Word { value: root.info.ALWM }
                }
                Word { name: "Masked"; nameWidth: 70; value: root.info.maskOut }
                Item { width: 1; height: 2 }
                Repeater {
                    model: ["A", "B"]
                    delegate: Column {
                        id: barrel
                        required property string modelData
                        required property int index
                        spacing: 4
                        Row {
                            spacing: 6
                            Word { name: "Barrel " + barrel.modelData + " In"; nameWidth: 70; value: root.info["barrel" + barrel.modelData + "in"] }
                            Reg { name: "<<"; chars: 2; value: root.info["CON" + barrel.index + "a"] }
                        }
                        Word { name: "="; nameWidth: 70; value: root.info["barrel" + barrel.modelData + "out"] }
                    }
                }
                Item { width: 1; height: 2 }
                Word { name: "Fill in"; nameWidth: 70; value: root.info.fillIn }
                Word { name: "Fill out"; nameWidth: 70; value: root.info.fillOut }
            }
        }
        GroupBox {
            title: "Minterm Generator"
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignTop
            Column {
                spacing: 4
                Repeater {
                    model: ["A", "B", "C"]
                    delegate: Word { required property string modelData; name: modelData; nameWidth: 50; value: root.info["LF" + modelData] }
                }
                Item { width: 1; height: 2 }
                Repeater {
                    model: ["ABC", "ABc", "AbC", "Abc", "aBC", "aBc", "abC", "abc"]
                    delegate: Row {
                        id: term
                        required property string modelData
                        required property int index
                        spacing: 6
                        Flag { text: term.modelData; on: (root.info.bltcon0 & (0x80 >> term.index)) !== 0; width: 50; anchors.verticalCenter: parent.verticalCenter }
                        Word { value: root.info.minterms?.[7 - term.index]; opacity: (root.info.bltcon0 & (0x80 >> term.index)) ? 1 : 0.5 }
                    }
                }
                Item { width: 1; height: 2 }
                Word { name: "Out"; nameWidth: 50; value: root.info.LFD }
            }
        }
    }
}
