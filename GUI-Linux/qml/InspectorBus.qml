import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import vAmiga

ColumnLayout {
    id: root

    required property var inspector
    required property var machine
    readonly property var info: inspector.info
    readonly property var presets: [["DMACONR", 0xDFF002], ["VPOSR", 0xDFF004], ["VHPOSR", 0xDFF006], ["DSKDATR", 0xDFF008],
        ["JOY0DAT", 0xDFF00A], ["JOY1DAT", 0xDFF00C], ["CLXDAT", 0xDFF00E], ["ADKCONR", 0xDFF010], ["POT0DAT", 0xDFF012],
        ["POT1DAT", 0xDFF014], ["POTGOR", 0xDFF016], ["SERDATR", 0xDFF018], ["DSKBYTR", 0xDFF01A], ["INTENAR", 0xDFF01C],
        ["INTREQR", 0xDFF01E], ["DENISEID", 0xDFF07C]]
    property int revision: 0
    property int ticks: 0

    spacing: 6

    function connect(nr, probe, addr) {
        machine.setOption("LA.PROBE" + nr, probe);
        if (addr !== undefined) machine.setOption("LA.ADDR" + nr, addr);
    }

    Connections {
        target: root.inspector
        // Nobody can follow the signals while the machine is running
        function onRefreshed() { if (!root.machine.running || root.ticks++ % 2 === 0) view.refresh() }
        function onStopped() { scrolling.to = flick.contentWidth - flick.width; scrolling.restart() }
    }
    Connections { target: root.machine; function onOptionsChanged() { root.revision++ } }

    GroupBox {
        title: "Logic Analyzer"
        Layout.fillWidth: true
        Layout.fillHeight: true

        ColumnLayout {
            anchors.fill: parent
            spacing: 4
            RowLayout {
                Layout.fillHeight: true
                spacing: 4
                Layout.minimumHeight: 190
                Item {
                    Layout.preferredWidth: 100
                    Layout.fillHeight: true
                    Repeater {
                        model: ["DMA Cycle", "Address Bus", "Data Bus"]
                        delegate: Label {
                            required property string modelData
                            required property int index
                            y: index * view.headerHeight
                            height: view.headerHeight
                            verticalAlignment: Text.AlignVCenter
                            text: modelData
                            font.pixelSize: 11
                        }
                    }
                    Repeater {
                        model: 4
                        delegate: Button {
                            id: probe
                            required property int index
                            readonly property int kind: (root.revision, root.machine.option("LA.PROBE" + index))
                            readonly property int addr: (root.revision, root.machine.option("LA.ADDR" + index))
                            objectName: "probe" + index
                            y: (index + 3) * view.headerHeight + (view.headerHeight - height) / 2
                            width: 96; height: Math.min(24, view.headerHeight)
                            font.pixelSize: 11
                            text: kind === 0 ? "Connect…" : kind === 2 ? "IPL"
                                : root.presets.find(p => p[1] === addr)?.[0] ?? addr.toString(16).toUpperCase().padStart(6, "0")
                            onClicked: { menu.channel = index; menu.popup(probe, 0, probe.height) }
                        }
                    }
                }
                LogicView {
                    id: view
                    objectName: "logicView"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    machine: root.machine
                    format: root.inspector.format
                    symbolic: symbols.checked
                    zoom: zoomSlider.value
                    offset: flick.contentX
                    color: palette.text
                    owners: root.info.colors ?? []
                    Flickable {
                        id: flick
                        anchors.fill: parent
                        contentWidth: width * view.zoom
                        contentHeight: height
                        boundsBehavior: Flickable.StopAtBounds
                        ScrollBar.horizontal: ScrollBar { policy: view.zoom > 1 ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff }
                        NumberAnimation on contentX { id: scrolling; running: false; duration: 500; easing.type: Easing.InOutQuad }
                        WheelHandler {
                            acceptedModifiers: Qt.ControlModifier
                            onWheel: (event) => zoomSlider.value += event.angleDelta.y / 120
                        }
                    }
                }
            }
            RowLayout {
                OptionCheck { text: "Enable"; machine: root.machine; option: "LA.CONNECT" }
                CheckBox { id: symbols; text: "Symbolic"; onToggled: Qt.callLater(view.refresh) }
                Item { Layout.fillWidth: true }
                Label { text: "Zoom:" }
                Slider { id: zoomSlider; from: 1; to: 21; value: 18; implicitWidth: 180 }
            }
        }
    }
    GroupBox {
        title: "DMA Debugger"
        Layout.fillWidth: true

        ColumnLayout {
            anchors.fill: parent
            RowLayout {
                CheckBox {
                    text: "Visualize bus accesses"
                    checked: !!root.info.visualize
                    onToggled: {
                        root.machine.setOption("XRAY.MODE", checked ? 1 : 0);
                        root.machine.setOption("XRAY.OVERLAY", checked ? 1 : 0);
                        root.inspector.refresh();
                        checked = Qt.binding(() => !!root.info.visualize);
                    }
                }
                Item { Layout.fillWidth: true }
                OptionCheck { text: "GPU Acceleration"; machine: root.machine; option: "XRAY.COMPOSITOR" }
            }
            GridLayout {
                columns: 4
                columnSpacing: 10; rowSpacing: 0
                enabled: !!root.info.visualize
                Repeater {
                    model: ["Copper DMA", "Blitter DMA", "Disk DMA", "Audio DMA", "Sprite DMA", "Bitplane DMA", "CPU", "Refresh Cycles"]
                    delegate: Row {
                        id: channel
                        required property string modelData
                        required property int index
                        OptionCheck { text: channel.modelData; machine: root.machine; option: "XRAY.DMA_CHANNEL" + channel.index; width: 112 }
                        Rectangle {
                            width: 26; height: 14; radius: 3
                            anchors.verticalCenter: parent.verticalCenter
                            color: root.info.colors?.[channel.index] ?? "gray"
                            border { width: 1; color: Qt.alpha(palette.text, 0.3) }
                            TapHandler {
                                onTapped: {
                                    colorDialog.channel = channel.index;
                                    colorDialog.selectedColor = root.info.colors[channel.index];
                                    colorDialog.open();
                                }
                            }
                        }
                    }
                }
            }
            RowLayout {
                enabled: !!root.info.visualize
                OptionCombo {
                    machine: root.machine; option: "XRAY.OVERLAY_STYLE"
                    choices: [{ text: "Modulate foreground", value: 0 }, { text: "Modulate background", value: 1 }, { text: "Mix layers", value: 2 }]
                }
                Label { text: "Opacity:" }
                OptionSlider { machine: root.machine; option: "XRAY.OVERLAY_OPACITY"; from: 0; to: 100 }
            }
        }
    }

    ColorDialog {
        id: colorDialog
        property int channel: 0
        title: "Choose a color"
        onAccepted: {
            const c = selectedColor, part = (x) => Math.round(x * 255);
            root.machine.setOption("XRAY.COLOR" + channel, (part(c.r) * 0x1000000) + (part(c.g) << 16) + (part(c.b) << 8));
            root.inspector.refresh();
        }
    }
    Menu {
        id: menu
        property int channel: 0
        MenuItem { text: "None"; onTriggered: root.connect(menu.channel, 0) }
        MenuItem { text: "IPL"; onTriggered: root.connect(menu.channel, 2) }
        MenuSeparator {}
        Repeater {
            model: root.presets
            delegate: MenuItem {
                required property var modelData
                text: modelData[0]
                implicitHeight: 22
                onTriggered: root.connect(menu.channel, 1, modelData[1])
            }
        }
        MenuSeparator {}
        TextField {
            placeholderText: "Enter address"
            font.family: "monospace"
            validator: RegularExpressionValidator { regularExpression: /\$?[0-9a-fA-F]{1,6}/ }
            onAccepted: { root.connect(menu.channel, 1, parseInt(text.replace("$", ""), 16)); clear(); menu.close() }
        }
    }
}
