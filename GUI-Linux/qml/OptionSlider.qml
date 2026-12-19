import QtQuick
import QtQuick.Controls

// Edits a numeric option
Slider {
    id: slider

    required property var machine
    required property string option
    property var ids: [-1]

    function refresh() { if (!pressed) value = machine.option(option, ids[0]) }

    stepSize: 1
    implicitWidth: 200

    Component.onCompleted: refresh()
    onMoved: { for (const id of ids) machine.setOption(option, Math.round(value), id) }

    Connections {
        target: slider.machine
        function onOptionsChanged() { slider.refresh() }
    }
}
