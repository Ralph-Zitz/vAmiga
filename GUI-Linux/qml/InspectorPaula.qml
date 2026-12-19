import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root

    required property var inspector
    required property var machine
    readonly property var info: inspector.info
    readonly property var interrupts: ["INTEN", "EXTER", "DSKSYN", "RBF", "AUD3", "AUD2", "AUD1", "AUD0", "BLIT", "VERTB", "COPER", "PORTS", "SOFT", "DSKBLK", "TBE"]
    function bit(name, mask) { return (info[name] & mask) !== 0 }
    spacing: 8

    RowLayout {
        spacing: 8
        GroupBox {
            title: "Interrupts"
            Layout.fillHeight: true
            Column {
                spacing: 3
                Row {
                    spacing: 6
                    Reg { name: "INTENA"; value: root.info.INTENA }
                    Reg { name: "INTREQ"; value: root.info.INTREQ }
                }
                Grid {
                    columns: 2
                    columnSpacing: 34; rowSpacing: 2
                    Repeater {
                        model: 30
                        delegate: Flag {
                            required property int index
                            text: root.interrupts[index >> 1]
                            on: ((index & 1 ? root.info.intreq : root.info.intena) >> (14 - (index >> 1))) & 1
                        }
                    }
                }
            }
        }
        GroupBox {
            title: "Disk Controller"
            Layout.fillWidth: true
            Layout.fillHeight: true
            Column {
                spacing: 6
                Row {
                    spacing: 6
                    Label { text: "State:"; font.pixelSize: 11 }
                    Label { text: root.info.state ?? ""; font { pixelSize: 11; bold: true } }
                }
                Row {
                    spacing: 8
                    Label { text: "Selected Drive:"; font.pixelSize: 11 }
                    Repeater { model: 4; delegate: Flag { required property int index; text: index; on: root.info.drive === index } }
                }
                Row {
                    spacing: 12
                    Reg { name: "DSKLEN"; nameWidth: 62; value: root.info.DSKLEN }
                    Flag { text: "DMAEN"; on: root.bit("dsklen", 0x8000); anchors.verticalCenter: parent.verticalCenter }
                    Flag { text: "WRITE"; on: root.bit("dsklen", 0x4000); anchors.verticalCenter: parent.verticalCenter }
                }
                Row {
                    spacing: 12
                    Reg { name: "DSKBYTE"; nameWidth: 62; value: root.info.DSKBYTR }
                    Grid {
                        columns: 2
                        columnSpacing: 12; rowSpacing: 3
                        Flag { text: "BYTEREADY"; on: root.bit("dskbytr", 0x8000) }
                        Flag { text: "DMAON"; on: root.bit("dskbytr", 0x4000) }
                        Flag { text: "DISKWRITE"; on: root.bit("dskbytr", 0x2000) }
                        Flag { text: "WORDEQUAL"; on: root.bit("dskbytr", 0x1000) }
                    }
                }
                Row {
                    spacing: 12
                    Reg { name: "ADKCON HI"; nameWidth: 62; value: root.info.ADKCON }
                    Grid {
                        columns: 2
                        columnSpacing: 12; rowSpacing: 3
                        Repeater {
                            model: ["PRECOMP1", "PRECOMP0", "MFMPREC", "UARTBRK", "WORDSYNC", "MSBSYNC", "FAST"]
                            delegate: Flag { required property int index; required property string modelData; text: modelData; on: root.bit("adkcon", 0x4000 >> index) }
                        }
                    }
                }
                Reg {
                    name: "DSKSYNC"; nameWidth: 62; value: root.info.DSKSYNC
                    tint: root.info.dsksync === 0x4489 ? palette.text : "#e04a3f"
                }
                Row {
                    spacing: 4
                    Label { text: "FIFO Buffer"; width: 62; font.pixelSize: 11; anchors.verticalCenter: parent.verticalCenter }
                    Label { text: "→"; anchors.verticalCenter: parent.verticalCenter }
                    Repeater { model: 6; delegate: Reg { required property int index; chars: 2; value: root.info.fifo?.[5 - index] ?? "" } }
                    Label { text: "→"; anchors.verticalCenter: parent.verticalCenter }
                }
            }
        }
    }
    GroupBox {
        title: "Audio"
        Layout.fillWidth: true
        RowLayout {
            anchors.fill: parent
            Repeater {
                model: 4
                delegate: Column {
                    id: channel
                    required property int index
                    readonly property var state_: root.info.audio?.[index] ?? ({})
                    Layout.fillWidth: true
                    spacing: 3
                    Label { text: "State machine " + channel.index; font.pixelSize: 11 }
                    StateDiagram { current: channel.state_.state ?? 0; width: 108; height: 97 }
                    Repeater {
                        model: ["LEN", "PER", "VOL", "DAT"]
                        delegate: Reg {
                            required property string modelData
                            name: "AUD" + channel.index + modelData; nameWidth: 58
                            value: channel.state_[modelData]
                        }
                    }
                }
            }
        }
    }
}
