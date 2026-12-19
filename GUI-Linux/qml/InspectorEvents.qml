import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root

    required property var inspector
    required property var machine
    readonly property var info: inspector.info
    spacing: 8

    DataTable {
        Layout.fillWidth: true
        Layout.fillHeight: true
        model: root.inspector.events
        columns: [{ title: "Event Slot", width: 150 }, { title: "Event", width: 110 }, { title: "Trigger Cycle", width: 100, right: true },
                  { title: "Frame", width: 80 }, { title: "VPos", width: 36, right: true }, { title: "HPos", width: 36, right: true }, { title: "Remark", width: 0 }]
    }
    GridLayout {
        columns: width > 780 ? 4 : 2
        Repeater {
            model: [["cpu", "CPU progress", "CPU"], ["dma", "Agnus progress", "DMA"], ["ciaA", "CIA A progress", "CIA"], ["ciaB", "CIA B progress", "CIA"]]
            delegate: GroupBox {
                id: box
                required property var modelData
                title: modelData[1]
                Layout.fillWidth: true
                Column {
                    spacing: 3
                    Reg { name: "Master cycles"; nameWidth: 72; chars: 11; value: root.info[box.modelData[0]]?.[0] }
                    Reg { name: box.modelData[2] + " cycles"; nameWidth: 72; chars: 11; value: root.info[box.modelData[0]]?.[1] }
                }
            }
        }
    }
}
