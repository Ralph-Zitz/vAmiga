import QtQuick
import QtQuick.Controls

// Edits a numeric option
Slider {
    id: slider

    required property var machine
    required property string option

    function refresh() { if (!pressed) value = machine.option(option) }

    stepSize: 1
    implicitWidth: 200

    Component.onCompleted: refresh()
    onMoved: machine.setOption(option, Math.round(value))

    Connections {
        target: slider.machine
        function onOptionsChanged() { slider.refresh() }
    }
}
