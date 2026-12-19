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
    readonly property bool dma: (info.dmacon & 0x200) !== 0
    function channel(bit) { return dma && (info.dmacon & bit) !== 0 }

    // A pointer register together with the state of its DMA channel
    component Pointer: Row {
        property alias name: flag.text
        property alias on: flag.on
        property alias value: reg.value
        spacing: 6
        Flag { id: flag; width: 70; anchors.verticalCenter: parent.verticalCenter }
        Reg { id: reg; chars: 8 }
    }
    component Box: GroupBox {
        property alias names: list.model
        default property alias more: column.data
        Layout.fillWidth: true
        Layout.alignment: Qt.AlignTop
        Column {
            id: column
            spacing: 3
            Repeater {
                id: list
                delegate: Reg { required property string modelData; name: modelData; nameWidth: 62; value: root.info[modelData] }
            }
        }
    }

    RowLayout {
        id: content
        anchors { left: parent.left; right: parent.right; top: parent.top }
        spacing: 8
        ColumnLayout {
            Layout.alignment: Qt.AlignTop
            spacing: 8
            Box { title: "Cycle counters"; names: ["VPOS", "HPOS"] }
            Box { title: "DMA Control"; names: ["DMACON", "BPL0CON", "DDFSTRT", "DDFSTOP", "DIWSTRT", "DIWSTOP"] }
            Box { title: "Modulos"; names: ["BLTAMOD", "BLTBMOD", "BLTCMOD", "BLTDMOD", "BPL1MOD", "BPL2MOD"] }
        }
        ColumnLayout {
            Layout.alignment: Qt.AlignTop
            spacing: 8
            Box {
                title: "Bitplane DMA"
                Repeater {
                    model: 6
                    delegate: Pointer {
                        required property int index
                        name: "BPL" + (index + 1) + "PT"
                        on: root.channel(0x100) && ((root.info.bplcon0 >> 12) & 7) > index
                        value: root.info.BPLPT?.[index]
                    }
                }
            }
            Box {
                title: "Sprite DMA"
                Repeater {
                    model: 8
                    delegate: Pointer { required property int index; name: "SPR" + index + "PT"; on: root.channel(0x20); value: root.info.SPRPT?.[index] }
                }
            }
        }
        ColumnLayout {
            Layout.alignment: Qt.AlignTop
            spacing: 8
            Box {
                title: "Audio DMA"
                Repeater {
                    model: 4
                    delegate: Row {
                        id: voice
                        required property int index
                        spacing: 6
                        Pointer { name: "AUD" + voice.index + "PT"; on: root.channel(1 << voice.index); value: root.info.AUDPT?.[voice.index] }
                        Label { text: "←"; anchors.verticalCenter: parent.verticalCenter }
                        Reg { name: "LC"; chars: 8; value: root.info.AUDLC?.[voice.index] }
                    }
                }
            }
            Box {
                title: "Blitter DMA"
                Repeater {
                    model: ["A", "B", "C", "D"]
                    delegate: Pointer {
                        required property int index
                        required property string modelData
                        name: "BLT" + modelData + "PT"
                        on: root.channel(0x40) && (root.info.bltcon0 & (0x800 >> index)) !== 0
                        value: root.info.BLTPT?.[index]
                    }
                }
                Row {
                    spacing: 16
                    Flag { text: "BLTPRI"; on: (root.info.dmacon & 0x400) !== 0 }
                    Flag { text: "BLS"; on: !!root.info.bls }
                }
            }
            Box { title: "Copper DMA"; Pointer { name: "COPPC"; on: root.channel(0x80); value: root.info.COPPC } }
            Box { title: "Disk DMA"; Pointer { name: "DSKPT"; on: root.channel(0x10); value: root.info.DSKPT } }
        }
    }
}
