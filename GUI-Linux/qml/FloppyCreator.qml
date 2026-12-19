import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

// Creates a new floppy disk
Dialog {
    id: dialog

    required property var machine
    property int nr: 0
    property url folder
    readonly property bool formatted: system.currentIndex > 0

    function show(drive) {
        nr = drive;
        folder = "";
        const type = machine.option("DRIVE.TYPE", drive);
        capacity.text = ["3.5″ DD", "3.5″ HD", "5.25″ DD"][type] ?? "";
        sectors.text = type === 1 ? "22" : "11";
        open();
    }

    title: "New Disk in Df" + nr
    anchors.centerIn: parent
    modal: true
    width: 440

    GridLayout {
        width: parent.width
        columns: 2
        columnSpacing: 12

        Label { text: "Capacity:" }
        Label { id: capacity }
        Label { text: "Geometry:" }
        RowLayout {
            Label { text: "80 cylinders, 2 heads," }
            Label { id: sectors }
            Label { text: "sectors" }
        }
        Label { text: "File system:" }
        ComboBox { id: system; Layout.fillWidth: true; model: ["None", "OFS", "FFS"]; currentIndex: 1 }
        Label { text: "Boot block:"; visible: dialog.formatted }
        ComboBox {
            id: boot
            visible: dialog.formatted
            Layout.fillWidth: true
            model: ["None", "Kick 1.3 OFS", "Kick 2.0 FFS", "SCA", "Byte Bandit"]
        }
        Label {
            visible: dialog.formatted && boot.currentIndex > 2
            Layout.columnSpan: 2
            text: "⚠ This boot block contains a virus"
            color: "#ff8040"
        }
        Label { text: "Name:"; visible: dialog.formatted }
        TextField { id: name; visible: dialog.formatted; Layout.fillWidth: true; text: "Empty"; maximumLength: 30 }
        Label { text: "Files:"; visible: dialog.formatted }
        RowLayout {
            visible: dialog.formatted
            Label {
                Layout.fillWidth: true
                text: app.filePath(dialog.folder) || "No folder selected"
                elide: Text.ElideMiddle
                opacity: 0.7
            }
            Button { text: "Import…"; onClicked: folders.open() }
        }
        RowLayout {
            Layout.columnSpan: 2
            Layout.alignment: Qt.AlignRight
            Button { text: "Cancel"; onClicked: dialog.close() }
            Button {
                text: "Insert"
                highlighted: true
                onClicked: {
                    const files = dialog.formatted ? dialog.folder : "";
                    if (dialog.machine.newDisk(dialog.nr, system.currentIndex, dialog.formatted ? boot.currentIndex : 0, name.text, files)) dialog.accept();
                }
            }
        }
    }
    FolderDialog { id: folders; title: "Import a folder"; onAccepted: dialog.folder = selectedFolder }
}
