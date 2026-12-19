import QtQuick
import QtQuick.Controls

// Edits an option by typing in a number
SpinBox {
    id: spin

    required property var machine
    required property string option
    property var ids: [-1]

    function refresh() { if (!activeFocus) value = machine.option(option, ids[0]) }

    editable: true
    implicitWidth: 120
    textFromValue: (v) => String(v)
    valueFromText: (t) => parseInt(t) || 0

    Component.onCompleted: refresh()
    onValueModified: { for (const id of ids) machine.setOption(option, value, id) }

    Connections {
        target: spin.machine
        function onOptionsChanged() { spin.refresh() }
    }
}
