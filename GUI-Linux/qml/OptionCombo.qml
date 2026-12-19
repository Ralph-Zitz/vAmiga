import QtQuick
import QtQuick.Controls

// Edits an option with a fixed set of values
ComboBox {
    id: combo

    required property var machine
    required property string option
    property var choices: machine.choices(option)

    function refresh() { currentIndex = indexOfValue(machine.option(option)) }

    model: choices
    textRole: "text"
    valueRole: "value"
    implicitWidth: 200

    Component.onCompleted: refresh()
    onActivated: { machine.setOption(option, currentValue); refresh() }

    Connections {
        target: combo.machine
        function onOptionsChanged() { combo.refresh() }
    }
}
