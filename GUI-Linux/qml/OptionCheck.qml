import QtQuick
import QtQuick.Controls

// Edits an option that can be switched on and off
CheckBox {
    id: box

    required property var machine
    required property string option
    property var ids: [-1]
    property int onValue: 1

    function refresh() { checked = machine.option(option, ids[0]) !== 0 }

    Component.onCompleted: refresh()
    onToggled: { for (const id of ids) machine.setOption(option, checked ? onValue : 0, id); refresh() }

    Connections {
        target: box.machine
        function onOptionsChanged() { box.refresh() }
    }
}
