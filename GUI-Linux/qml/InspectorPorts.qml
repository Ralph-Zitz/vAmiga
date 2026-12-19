import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root

    required property var inspector
    required property var machine
    readonly property var info: inspector.info
    spacing: 8

    GroupBox {
        title: "Control Ports"
        Layout.fillWidth: true
        ColumnLayout {
            spacing: 6
            Row {
                spacing: 14
                Repeater {
                    model: 2
                    delegate: Column {
                        id: port
                        required property int index
                        readonly property var state_: root.info["port" + (index + 1)] ?? ({})
                        spacing: 5
                        Row {
                            spacing: 8
                            Reg { name: "JOY" + port.index + "DAT"; nameWidth: 56; value: port.state_.JOYDAT }
                            Flag { text: "M0V"; on: !!port.state_.m0v; anchors.verticalCenter: parent.verticalCenter }
                            Flag { text: "M0H"; on: !!port.state_.m0h; anchors.verticalCenter: parent.verticalCenter }
                            Flag { text: "M1V"; on: !!port.state_.m1v; anchors.verticalCenter: parent.verticalCenter }
                            Flag { text: "M1H"; on: !!port.state_.m1h; anchors.verticalCenter: parent.verticalCenter }
                        }
                        Reg { name: "POT" + port.index + "DAT"; nameWidth: 56; value: port.state_.POTDAT }
                    }
                }
            }
            Row {
                spacing: 8
                Reg { name: "POTGO"; nameWidth: 56; value: root.info.POTGO; anchors.bottom: parent.bottom }
                Flags { names: ["OUTRY", "DATRY", "OUTRX", "DATRX", "OUTLY", "DATLY", "OUTLX", "DATLX"]; low: 8; bits: root.info.potgo ?? 0 }
                Reg { name: "POTGOR"; value: root.info.POTGOR; anchors.bottom: parent.bottom }
                Flags { names: ["DATRY", "", "DATRX", "", "DATLY", "", "DATLX"]; low: 8; bits: root.info.potgor ?? 0 }
            }
        }
    }
    GroupBox {
        title: "Serial Port"
        Layout.fillWidth: true
        Layout.fillHeight: true
        ColumnLayout {
            anchors.fill: parent
            spacing: 6
            Row {
                spacing: 12
                Reg { name: "SERPER"; nameWidth: 56; value: root.info.SERPER }
                Flag { text: "LONG"; on: !!root.info.long; anchors.verticalCenter: parent.verticalCenter }
                Label { text: root.info.baud ?? ""; font.pixelSize: 11; anchors.verticalCenter: parent.verticalCenter }
                Repeater {
                    model: ["TXD", "RXD", "CTS", "DSR", "CD", "DTR"]
                    delegate: Flag { required property string modelData; text: modelData; on: !!root.info[modelData.toLowerCase()]; anchors.verticalCenter: parent.verticalCenter }
                }
            }
            Row {
                spacing: 6
                Reg { name: "Receive shift register"; nameWidth: 126; value: root.info.recShift }
                Reg { name: "→  Receive buffer"; value: root.info.recBuffer }
            }
            Row {
                spacing: 6
                Reg { name: "Transmit buffer"; nameWidth: 126; value: root.info.transBuffer }
                Reg { name: "→  Transmit shift register"; value: root.info.transShift }
            }
            TabBar {
                id: direction
                TabButton { text: "Incoming"; width: 110 }
                TabButton { text: "Outgoing"; width: 110 }
            }
            ScrollView {
                Layout.minimumHeight: 80
                Layout.fillWidth: true
                Layout.fillHeight: true
                TextArea {
                    readonly property string content: (direction.currentIndex ? root.info.outgoing : root.info.incoming) ?? ""
                    readOnly: true
                    wrapMode: TextEdit.WrapAnywhere
                    textFormat: TextEdit.PlainText
                    font { family: "monospace"; pixelSize: 12 }
                    onContentChanged: { text = content; cursorPosition = length }
                }
            }
        }
    }
}
