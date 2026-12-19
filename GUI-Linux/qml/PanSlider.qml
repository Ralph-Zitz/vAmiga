import QtQuick
import QtQuick.Controls

/* Edits the position of a sound source. The option describes an angle: 0 is the
 * center, 100 is right, and 300 is left.
 */
Slider {
    id: slider

    required property var machine
    required property string option
    property var ids: [-1]

    function refresh() {
        if (pressed) return;
        const pan = machine.option(option, ids[0]) % 400;
        value = pan <= 100 ? pan : pan < 300 ? 200 - pan : pan - 400;
    }

    from: -100; to: 100; stepSize: 1
    implicitWidth: 160
    Component.onCompleted: refresh()
    onMoved: { for (const id of ids) machine.setOption(option, (Math.round(value) + 400) % 400, id) }

    Connections {
        target: slider.machine
        function onOptionsChanged() { slider.refresh() }
    }
}
