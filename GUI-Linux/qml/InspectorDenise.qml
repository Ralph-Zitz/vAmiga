import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

RowLayout {
    id: root

    required property var inspector
    required property var machine
    readonly property var info: inspector.info
    function bit(name, mask) { return (info[name] & mask) !== 0 }
    spacing: 8

    ColumnLayout {
        Layout.alignment: Qt.AlignTop
        spacing: 8
        GroupBox {
            title: "Registers"
            Layout.fillWidth: true
            Column {
                spacing: 5
                Row {
                    spacing: 12
                    Reg { name: "BPLCON0"; nameWidth: 54; value: root.info.BPLCON0 }
                    Reg { name: "Bitplanes in use"; chars: 2; value: root.info.bpu }
                }
                Grid {
                    columns: 2
                    columnSpacing: 16; rowSpacing: 4
                    Flag { text: "Hires mode"; on: root.bit("bplcon0", 0x8000) }
                    Flag { text: "SuperHires mode"; on: root.bit("bplcon0", 0x40); enabled: !!root.info.ecs }
                    Flag { text: "Hold and modify mode"; on: root.bit("bplcon0", 0x800) }
                    Flag { text: "Dual playfield mode"; on: root.bit("bplcon0", 0x400) }
                    Flag { text: "Interlace mode"; on: root.bit("bplcon0", 0x4) }
                }
                Row {
                    spacing: 12
                    Reg { name: "BPLCON1"; nameWidth: 54; value: root.info.BPLCON1 }
                    Reg { name: "Playfield delays"; chars: 2; value: root.info.bplcon1 & 15 }
                    Reg { chars: 2; value: (root.info.bplcon1 >> 4) & 15 }
                }
                Row {
                    spacing: 12
                    Reg { name: "BPLCON2"; nameWidth: 54; value: root.info.BPLCON2; anchors.bottom: parent.bottom }
                    Flags { names: ["PF2PRI", "PF2P2", "PF2P1", "PF2P0", "PF1P2", "PF1P1", "PF1P0"]; bits: root.info.bplcon2 ?? 0 }
                }
                Reg { name: "CLXDAT"; nameWidth: 54; value: root.info.CLXDAT }
            }
        }
        GroupBox {
            title: "Display window"
            Layout.fillWidth: true
            Grid {
                columns: 2
                columnSpacing: 10; rowSpacing: 4
                Reg { name: "DIWSTRT"; nameWidth: 54; value: root.info.DIWSTRT }
                Label { text: root.info.start ?? ""; font.pixelSize: 11 }
                Reg { name: "DIWSTOP"; nameWidth: 54; value: root.info.DIWSTOP }
                Label { text: root.info.stop ?? ""; font.pixelSize: 11 }
            }
        }
        GroupBox {
            title: "Colors"
            Layout.fillWidth: true
            Grid {
                columns: 16
                spacing: 3
                Repeater {
                    model: 32
                    delegate: Rectangle {
                        required property int index
                        width: 18; height: 18; radius: 3
                        color: root.info.colors?.[index] ?? "black"
                        border { width: 1; color: Qt.alpha(palette.text, 0.25) }
                        HoverHandler { id: hover }
                        ToolTip.visible: hover.hovered
                        ToolTip.text: "COLOR" + String(index).padStart(2, "0") + ": " + (root.info.colors?.[index] ?? "").substring(1).toUpperCase()
                    }
                }
            }
        }
    }
    GroupBox {
        title: "Sprites"
        Layout.fillWidth: true
        Layout.fillHeight: true
        ColumnLayout {
            anchors.fill: parent
            TabBar {
                Layout.fillWidth: true
                currentIndex: root.inspector.sprite
                onCurrentIndexChanged: root.inspector.sprite = currentIndex
                Repeater {
                    model: 8
                    delegate: TabButton {
                        required property int index
                        text: index
                        // Tells whether the sprite is shown on the screen
                        Rectangle {
                            anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 1 }
                            width: 12; height: 3; radius: 1
                            visible: !!root.info.armed?.[parent.index]
                            color: "#40b050"
                        }
                    }
                }
            }
            Row {
                spacing: 8
                Reg { name: "HPOS"; value: root.info.HSTRT }
                Reg { name: "VPOS"; value: root.info.VSTRT }
                Reg { name: "-"; value: root.info.VSTOP }
                Flag { text: "AT"; on: !!root.info.attach; anchors.verticalCenter: parent.verticalCenter }
            }
            Rectangle {
                implicitWidth: 220
                implicitHeight: 160
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: palette.base
                border { width: 1; color: Qt.alpha(palette.text, 0.18) }
                ListView {
                    id: lines
                    anchors { fill: parent; margins: 1 }
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    reuseItems: true
                    model: root.inspector.spriteLines
                    ScrollBar.vertical: ScrollBar {}
                    readonly property real cell: Math.floor((width - 10) / 16)
                    delegate: Row {
                        id: line
                        required property var cells
                        Repeater {
                            model: 16
                            delegate: Rectangle {
                                required property int index
                                readonly property int value: line.cells[0].charCodeAt(index) - 48
                                width: lines.cell; height: 12
                                color: value ? (root.info.shades?.[value] ?? "black") : "transparent"
                                border { width: value ? 0 : 1; color: Qt.alpha(palette.text, 0.08) }
                            }
                        }
                    }
                }
            }
        }
    }
}
