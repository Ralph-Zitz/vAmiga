import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import vAmiga

// Shows how busy the Amiga and this computer are
ApplicationWindow {
    id: window

    required property Machine machine
    required property var gpuFps                // Function that returns the number of drawn frames per second
    property int kind: 0                        // 0 = overview
    signal another

    readonly property var names: ["Overview", "Chip RAM", "Slow RAM", "Fast RAM", "Kickstart ROM", "Copper DMA", "Blitter DMA",
        "Disk DMA", "Audio DMA", "Sprite DMA", "Bitplane DMA", "CIA A Activity", "CIA B Activity", "Amiga Clock Frequency",
        "Amiga Refresh Rate", "Host CPU Load", "Host Refresh Rate", "Audio Buffer Fill Level", "Left Waveform", "Right Waveform"]

    // Rows of the overview
    readonly property var layout: [[1, 2, 3, 4], [5, 6, 7, 11], [8, 9, 10, 12], [15, 16, 14, 13], [18, 17, 19]]

    title: kind ? "Dashboard – " + names[kind] : "Dashboard"
    width: 640
    height: 780
    minimumWidth: kind ? 200 : 400
    minimumHeight: kind ? 160 : 500
    onKindChanged: if (kind) { width = 320; height = 260 } else { width = 640; height = 780 }

    Dashboard { id: source; machine: window.machine }

    Timer {
        interval: 83
        repeat: true
        triggeredOnStart: true
        running: window.visible
        onTriggered: {
            const fps = window.gpuFps();
            for (const tile of overview.tiles()) tile.add(tile.wave ? [] : source.values(tile.kind, fps));
        }
    }

    header: ToolBar {
        RowLayout {
            anchors.fill: parent
            ComboBox {
                model: window.names
                Layout.fillWidth: true
                Layout.maximumWidth: 240
                currentIndex: window.kind
                onActivated: (index) => window.kind = index
            }
            Item { Layout.fillWidth: true }
            IconButton { symbol: "plus"; tip: "Open another dashboard"; onClicked: window.another() }
        }
    }

    ColumnLayout {
        id: overview

        function tiles() {
            const result = [];
            for (let i = 0; i < rows.count; i++) {
                const row = rows.itemAt(i);
                for (let k = 0; row && k < row.tiles.count; k++) if (row.tiles.itemAt(k)) result.push(row.tiles.itemAt(k));
            }
            return result;
        }

        anchors { fill: parent; margins: 6 }
        spacing: 5
        Repeater {
            id: rows
            model: window.kind ? [[window.kind]] : window.layout
            delegate: RowLayout {
                id: row
                required property var modelData
                property alias tiles: list
                spacing: 5
                Repeater {
                    id: list
                    model: row.modelData
                    delegate: DashboardTile {
                        required property int modelData
                        kind: modelData
                        machine: window.machine
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredWidth: 100 * (kind >= 18 ? 1.5 : 1)
                        Layout.preferredHeight: 100
                    }
                }
            }
        }
    }
}
