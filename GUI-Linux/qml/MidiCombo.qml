import QtQuick
import QtQuick.Controls

// Selects the device that is connected to the serial port
ComboBox {
    id: combo

    required property var machine
    required property bool output

    function refresh() {
        model = ["None"].concat(machine.midiDevices(output));
        currentIndex = machine.midiDevice(output) + 1;
    }
    implicitWidth: 200
    onVisibleChanged: if (visible) refresh()
    onPressedChanged: if (pressed) refresh()
    onActivated: (index) => machine.setMidiDevice(output, index - 1)
    Component.onCompleted: refresh()
}
