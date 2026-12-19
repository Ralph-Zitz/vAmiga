import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

// Creates a new hard drive
Dialog {
    id: dialog

    required property var machine
    property int nr: 0
    property url folder
    readonly property var sizes: [4, 8, 16, 32, 64, 128, 256, 0]
    readonly property bool formatted: system.currentIndex > 0

    function show(drive) {
        nr = drive;
        folder = "";
        capacity.currentIndex = 1;
        setCapacity(8);
        open();
    }
    function setCapacity(mb) {
        if (!mb) return;
        let cylinders = mb * 1024 * 1024 / (32 * 512), heads = 1;
        while (cylinders > 1024) { cylinders /= 2; heads *= 2; }
        geometry.cylinders = cylinders;
        geometry.heads = heads;
        geometry.sectors = 32;
    }

    title: "New Hard Drive Hd" + nr
    anchors.centerIn: parent
    modal: true
    width: 440

    GridLayout {
        width: parent.width
        columns: 2
        columnSpacing: 12

        Label { text: "Capacity:" }
        ComboBox {
            id: capacity
            Layout.fillWidth: true
            model: dialog.sizes.map(s => s ? s + " MB" : "User defined")
            onActivated: (index) => dialog.setCapacity(dialog.sizes[index])
        }
        Label { text: "Geometry:"; Layout.alignment: Qt.AlignTop }
        GeometryFields { id: geometry; enabled: dialog.sizes[capacity.currentIndex] === 0 }
        Label { text: "Size:" }
        Label { text: (geometry.cylinders * geometry.heads * geometry.sectors / 2048).toFixed(1) + " MB" }
        Label { text: "File system:" }
        ComboBox { id: system; Layout.fillWidth: true; model: ["None", "OFS", "FFS"]; currentIndex: 1 }
        Label { text: "Name:"; visible: dialog.formatted }
        TextField { id: name; visible: dialog.formatted; Layout.fillWidth: true; text: "Hdrv"; maximumLength: 30 }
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
                text: "Attach"
                highlighted: true
                onClicked: {
                    const files = dialog.formatted ? dialog.folder : "";
                    if (dialog.machine.newHardDrive(dialog.nr, geometry.cylinders, geometry.heads, geometry.sectors,
                                                    system.currentIndex, name.text, files)) dialog.accept();
                }
            }
        }
    }
    FolderDialog { id: folders; title: "Import a folder"; onAccepted: dialog.folder = selectedFolder }
}
