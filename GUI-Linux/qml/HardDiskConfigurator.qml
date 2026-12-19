import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Shows and edits the properties of a hard drive
Dialog {
    id: dialog

    required property var machine
    property int nr: 0
    property var info: ({ choices: [] })
    readonly property bool matching: geometry.cylinders * geometry.heads * geometry.sectors * (info.bsize ?? 512) === info.bytes

    function show(drive) {
        nr = drive;
        info = machine.geometry(drive);
        choice.currentIndex = 0;
        select(info);
        bootable.checked = info.bootable;
        open();
    }
    function select(g) {
        geometry.cylinders = g.c;
        geometry.heads = g.h;
        geometry.sectors = g.s;
    }

    title: "Properties of Hd" + nr
    anchors.centerIn: parent
    modal: true
    width: 440

    GridLayout {
        width: parent.width
        columns: 2
        columnSpacing: 12

        Label { text: "Product:" }
        Label { text: ((dialog.info.vendor ?? "") + " " + (dialog.info.product ?? "")).trim() }
        Label { text: "Capacity:" }
        Label { text: ((dialog.info.bytes ?? 0) / 1048576).toFixed(1) + " MB" }
        Label { text: "Geometry:" }
        ComboBox {
            id: choice
            Layout.fillWidth: true
            model: ["Custom"].concat(dialog.info.choices.map(c => c.text))
            onActivated: (index) => dialog.select(index ? dialog.info.choices[index - 1] : dialog.info)
        }
        Item {}
        GeometryFields { id: geometry; enabled: choice.currentIndex === 0 }
        Item {}
        CheckBox { id: bootable; text: "Bootable" }
        Label {
            Layout.columnSpan: 2
            Layout.fillWidth: true
            visible: !dialog.matching
            wrapMode: Text.Wrap
            text: "⚠ The geometry does not match the size of the drive"
            color: "#ff8040"
        }
        RowLayout {
            Layout.columnSpan: 2
            Layout.alignment: Qt.AlignRight
            Button { text: "Cancel"; onClicked: dialog.close() }
            Button {
                text: "OK"
                highlighted: true
                enabled: dialog.matching
                onClicked: {
                    const changed = geometry.cylinders !== dialog.info.c || geometry.heads !== dialog.info.h || geometry.sectors !== dialog.info.s;
                    if (changed && !dialog.machine.changeGeometry(dialog.nr, geometry.cylinders, geometry.heads, geometry.sectors)) return;
                    dialog.machine.setBootable(dialog.nr, bootable.checked);
                    dialog.accept();
                }
            }
        }
    }
}
