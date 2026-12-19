import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Dialog {
    id: dialog

    required property var machine
    readonly property var snapshots: machine.snapshots
    readonly property var current: snapshots[gallery.index]
    property bool wasRunning: false
    property date now: new Date()

    // Pause while the user is browsing
    function show() {
        wasRunning = machine.running;
        if (wasRunning) machine.toggleRun();
        now = new Date();
        gallery.index = Math.max(0, snapshots.length - 1);
        open();
    }
    function elapsed(date) {
        const s = Math.max(0, Math.round((now - date) / 1000));
        return s < 60 ? s + " seconds ago" : s < 3600 ? Math.round(s / 60) + " minutes ago" : Math.round(s / 3600) + " hours ago";
    }

    title: "Snapshots"
    anchors.centerIn: parent
    width: Math.min(parent.width - 20, 760)
    height: Math.min(parent.height - 20, 540)
    modal: true
    onClosed: if (wasRunning && !machine.running) machine.toggleRun()

    ColumnLayout {
        anchors.fill: parent
        Gallery {
            id: gallery
            Layout.fillWidth: true
            Layout.fillHeight: true
            pictures: dialog.snapshots.map(s => s.image)
            empty: "No snapshots taken"
        }
        Label {
            Layout.alignment: Qt.AlignHCenter
            visible: !!dialog.current
            text: dialog.current ? dialog.current.size + (dialog.current.compressor ? " (" + dialog.current.compressor + ")" : "")
                + ", taken at " + dialog.current.time + ", " + dialog.elapsed(dialog.current.taken) : ""
        }
        RowLayout {
            ProgressBar { from: 0; to: 16; value: dialog.snapshots.length; implicitWidth: 120 }
            Label { text: dialog.snapshots.length + " / 16" }
            Item { Layout.fillWidth: true }
            Button { text: "Delete"; enabled: !!dialog.current; onClicked: dialog.machine.deleteSnapshot(gallery.index) }
            Button {
                text: "Restore"; highlighted: true; enabled: !!dialog.current
                onClicked: if (dialog.machine.restoreSnapshot(gallery.index)) { dialog.wasRunning = true; dialog.close() }
            }
            Button { text: "Close"; onClicked: dialog.close() }
        }
    }
}
