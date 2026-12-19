import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import vAmiga

RowLayout {
    id: root

    required property var inspector
    required property var machine
    readonly property var info: inspector.info
    property int found: -1                      // Highlighted address
    readonly property int bank: Math.max(0, Math.min(255, Math.floor(table.contentY / table.rowHeight) >> 12))

    function showAddress(addr) { table.contentY = Math.min(Math.floor(addr / 16) * table.rowHeight, table.contentHeight - table.height) }
    function showBank(nr) { if (nr >= 0) showAddress(nr << 16) }
    function showSource(names) { showBank(inspector.findBank(names)) }
    function refresh() { memory.refresh(Math.max(0, table.topRow), table.bottomRow) }

    spacing: 8

    Connections {
        target: root.inspector
        function onRefreshed() { root.refresh() }
    }

    ColumnLayout {
        spacing: 6

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: palette.base
            border { width: 1; color: Qt.alpha(palette.text, 0.18) }

            FontMetrics { id: metrics; font { family: "monospace"; pixelSize: 11 } }
            Row {
                id: header
                x: 5; y: 1; height: 20
                Repeater {
                    model: ["Addr", (root.inspector.hex ? ["   0", "   2", "   4", "   6", "   8", "   A", "   C", "   E"]
                        : ["    0", "    2", "    4", "    6", "    8", "   10", "   12", "   14"]).join(" "), "ASCII"]
                    delegate: Text {
                        required property string modelData
                        required property int index
                        width: table.columnWidthProvider(index)
                        height: header.height
                        text: modelData
                        color: palette.text
                        font { family: "monospace"; pixelSize: 11; bold: true }
                        verticalAlignment: Text.AlignVCenter
                    }
                }
            }
            TableView {
                id: table
                readonly property int rowHeight: 18
                anchors { fill: parent; margins: 1; topMargin: header.height + 1; leftMargin: 5 }
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: MemoryModel { id: memory; machine: root.machine; agnusView: root.inspector.agnusView; format: root.inspector.format }
                columnWidthProvider: (column) => [70, metrics.averageCharacterWidth * (root.inspector.hex ? 39 : 47) + 16, 130][column]
                rowHeightProvider: () => rowHeight
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AlwaysOn }
                delegate: Text {
                    id: cell
                    required property string display
                    required property bool mapped
                    required property int row
                    required property int column
                    text: display
                    textFormat: Text.PlainText
                    color: palette.text
                    opacity: mapped ? 1 : 0.5
                    font: metrics.font
                    verticalAlignment: Text.AlignVCenter

                    // The word that has been looked for
                    Text {
                        readonly property int chars: root.inspector.hex ? 5 : 6
                        readonly property int word: (root.found & 15) >> 1
                        visible: cell.column === 1 && root.found >= 0 && root.found >> 4 === cell.row
                        x: word * chars * metrics.averageCharacterWidth
                        height: cell.height
                        verticalAlignment: Text.AlignVCenter
                        text: cell.display.substring(word * chars, word * chars + chars - 1)
                        font { family: "monospace"; pixelSize: 11; bold: true }
                        color: "#e0392d"
                        style: Text.Outline; styleColor: palette.base
                    }
                }
            }
        }

        // The memory map
        Item {
            id: map
            Layout.fillWidth: true
            implicitHeight: 34
            Repeater {
                model: root.info.areas ?? []
                delegate: Rectangle {
                    required property var modelData
                    x: modelData.start * map.width / 256
                    width: modelData.count * map.width / 256
                    height: 20
                    color: modelData.color
                    Rectangle { anchors.fill: parent; visible: parent.modelData.mirror; color: "#808080"; opacity: 0.5 }
                }
            }
            Rectangle {
                x: root.bank * map.width / 256 - 1
                y: 18; width: Math.max(4, map.width / 256 + 2); height: 8
                radius: 2
                color: palette.text
            }
            MouseArea {
                anchors.fill: parent
                function pick(x) { root.showBank(Math.max(0, Math.min(255, Math.floor(x * 256 / width)))) }
                onPressed: (mouse) => pick(mouse.x)
                onPositionChanged: (mouse) => pick(mouse.x)
            }
        }
        GridLayout {
            columns: 5
            columnSpacing: 14; rowSpacing: 2
            Repeater {
                model: [
                    { name: "Chip Ram", color: "#80ff00", size: "chip", types: ["CHIP"] }, { name: "Slow Ram", color: "#66cc00", size: "slow", types: ["SLOW"] },
                    { name: "Fast Ram", color: "#4c9900", size: "fast", types: ["FAST"] }, { name: "CIA", color: "#66b2ff", types: ["CIA"] },
                    { name: "RTC", color: "#b266ff", types: ["RTC"] }, { name: "Rom", color: "#ff0000", size: "rom", types: ["ROM"] },
                    { name: "Wom", color: "#cc0000", size: "wom", types: ["WOM"] }, { name: "Rom Extension", color: "#990000", size: "ext", types: ["EXT"] },
                    { name: "Chipset", color: "#ffff66", types: ["CUSTOM"] }, { name: "Zorro", color: "#ff66b2", types: ["ZOR2_AUTOCONF", "ZOR2", "ZOR3_AUTOCONF", "ZOR3"] }
                ]
                delegate: Row {
                    id: legend
                    required property var modelData
                    spacing: 5
                    Rectangle { width: 13; height: 13; radius: 2; color: legend.modelData.color; anchors.verticalCenter: parent.verticalCenter }
                    Label { text: legend.modelData.name; font.pixelSize: 11 }
                    Label { text: legend.modelData.size ? (root.info[legend.modelData.size] ?? "") : ""; font.pixelSize: 11; opacity: 0.6 }
                    TapHandler { onTapped: root.showSource(legend.modelData.types) }
                }
            }
        }
    }
    ColumnLayout {
        Layout.preferredWidth: 190
        Layout.maximumWidth: 190
        ComboBox {
            Layout.fillWidth: true
            model: ["CPU view", "Agnus view"]
            currentIndex: root.inspector.agnusView ? 1 : 0
            onActivated: (index) => root.inspector.agnusView = index === 1
        }
        TextField {
            id: search
            Layout.fillWidth: true
            placeholderText: "Go to address"
            font.family: "monospace"
            validator: RegularExpressionValidator { regularExpression: /\$?[0-9a-fA-F]{0,6}/ }
            onAccepted: {
                const addr = parseInt(text.replace("$", ""), 16);
                root.found = isNaN(addr) ? -1 : addr;
                if (root.found >= 0) { text = addr.toString(16).toUpperCase().padStart(6, "0"); root.showAddress(addr) }
            }
        }
        DataTable {
            Layout.fillWidth: true
            Layout.fillHeight: true
            model: root.inspector.banks
            columns: [{ title: "Bank", width: 32 }, { title: "Source", width: 0 }]
            onRowClicked: (row) => root.showBank(row)
        }
    }
}
