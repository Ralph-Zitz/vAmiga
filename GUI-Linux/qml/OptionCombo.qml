import QtQuick
import QtQuick.Controls

// Edits an option with a fixed set of values
ComboBox {
    id: combo

    required property var machine
    required property string option
    property var ids: [-1]              // The components to configure
    property var choices: machine.choices(option)

    function refresh() { currentIndex = indexOfValue(machine.option(option, ids[0])) }

    model: choices
    textRole: "text"
    valueRole: "value"
    implicitWidth: 200

    Component.onCompleted: refresh()
    onModelChanged: refresh()
    onActivated: { for (const id of ids) machine.setOption(option, currentValue, id); refresh() }

    Connections {
        target: combo.machine
        function onOptionsChanged() { combo.refresh() }
    }
}
