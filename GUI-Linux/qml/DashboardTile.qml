import QtQuick
import QtQuick.Controls
import vAmiga

// A panel of the dashboard: a chart, a gauge, or a waveform. A click switches between chart and gauge
Rectangle {
    id: tile

    required property int kind                  // Number of the panel in the macOS app
    required property var machine
    property real value: 0

    readonly property var types: [null,
        { title: "Chip Ram", sub: "Memory Accesses", max: 35412 }, { title: "Slow Ram", sub: "Memory Accesses", max: 35412 },
        { title: "Fast Ram", sub: "Memory Accesses", max: 35412 }, { title: "Kickstart Rom", sub: "Memory Accesses", max: 35412 },
        { title: "Copper DMA", sub: "Memory Accesses", max: 313 * 120, log: true }, { title: "Blitter DMA", sub: "Memory Accesses", max: 313 * 120, log: true },
        { title: "Disk DMA", sub: "Memory Accesses", max: 313 * 3 }, { title: "Audio DMA", sub: "Memory Accesses", max: 313 * 4 },
        { title: "Sprite DMA", sub: "Memory Accesses", max: 313 * 16 }, { title: "Bitplane DMA", sub: "Memory Accesses", max: 39330 },
        { title: "CIA A", sub: "Activity", max: 1, unit: "%", digits: 2 }, { title: "CIA B", sub: "Activity", max: 1, unit: "%", digits: 2 },
        { title: "Amiga", sub: "CPU Frequency", max: 14, unit: "MHz", digits: 2, balanced: true }, { title: "Amiga", sub: "Refresh Rate", max: 120, unit: "Fps", balanced: true },
        { title: "Host", sub: "CPU Load", max: 1, unit: "%" }, { title: "Host", sub: "Refresh Rate", max: 120, unit: "Fps", balanced: true },
        { title: "Audio Buffer", sub: "Fill Level", max: 1, unit: "%", balanced: true },
        { title: "Left Waveform" }, { title: "Right Waveform" }]
    readonly property var type: types[kind]
    readonly property bool wave: kind >= 18
    property bool gauge: !!type.unit

    function add(values) { if (wave) waveform.refresh(); else chart.append(values[0], values[1] ?? 0) }

    radius: 10
    gradient: Gradient {
        GradientStop { position: 0; color: palette.base }
        GradientStop { position: 1; color: palette.window }
    }
    border { width: 1; color: Qt.alpha(palette.text, 0.12) }

    Column {
        id: heading
        x: 8; y: 6
        visible: !tile.wave
        Label { text: tile.type.title; font { pixelSize: 14; bold: true } opacity: 0.75 }
        Label { text: tile.type.sub ?? ""; font.pixelSize: 9; opacity: 0.75 }
    }
    Chart {
        id: chart
        readonly property bool beside: tile.gauge && tile.width > 1.5 * tile.height     // Put the gauge next to the title
        anchors {
            fill: parent; margins: beside ? 3 : 8
            topMargin: beside ? 5 : heading.height + 10
            leftMargin: beside ? heading.width + 4 : 8
        }
        visible: !tile.wave
        gauge: tile.gauge
        // An accelerated CPU gets a larger scale, so that its nominal speed is always in the middle
        maximum: (tile.type.max ?? 1) * (tile.kind === 13 && tile.machine ? tile.machine.acceleration : 1)
        logarithmic: !!tile.type.log
        lineColor: palette.text
        gradient: tile.type.balanced ? ["#e0392d", "#f08c28", "#f0c828", "#48b858", "#f0c828", "#f08c28", "#e0392d"]
                                     : ["#48b858", "#f0c828", "#f08c28", "#e0392d"]
        Column {
            anchors.centerIn: parent
            visible: tile.gauge
            Label {
                anchors.horizontalCenter: parent.horizontalCenter
                text: (chart.latest * (tile.type.unit === "%" ? 100 : 1)).toFixed(tile.type.digits ?? 0)
                font.pixelSize: Math.max(10, Math.min(chart.width, chart.height) * 0.2)
            }
            Label {
                anchors.horizontalCenter: parent.horizontalCenter
                visible: text
                text: tile.type.unit ?? ""
                font.pixelSize: Math.max(8, Math.min(chart.width, chart.height) * 0.12)
                opacity: 0.7
            }
        }
    }
    Waveform {
        id: waveform
        anchors { fill: parent; margins: 8 }
        visible: tile.wave
        machine: tile.machine
        channel: tile.kind - 18
    }
    TapHandler { enabled: !tile.wave; onTapped: tile.gauge = !tile.gauge }
}
