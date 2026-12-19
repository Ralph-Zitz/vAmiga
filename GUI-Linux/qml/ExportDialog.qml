import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import vAmiga

// Exports a floppy disk or a hard drive
Dialog {
    id: dialog

    required property var machine
    property string error

    function show(nr, hard) {
        error = "";
        if (!exporter.open(machine, nr, hard)) error = "The disk cannot be exported.";
        partition.currentIndex = exporter.partitions.length === 2 ? 1 : 0;
        format.currentIndex = 0;
        open();
    }
    function save(url) {
        error = exporter.save(format.currentText, url);
        if (!error) accept();
    }

    title: "Export " + exporter.title
    anchors.centerIn: parent
    modal: true
    width: 440
    onClosed: exporter.close()

    DiskExporter { id: exporter }

    GridLayout {
        width: parent.width
        columns: 2
        columnSpacing: 12

        Label { Layout.columnSpan: 2; text: exporter.info; opacity: 0.8 }
        Label { text: "Partition:"; visible: exporter.partitions.length > 0 }
        ComboBox {
            id: partition
            visible: exporter.partitions.length > 0
            Layout.fillWidth: true
            model: exporter.partitions
            onActivated: (index) => { exporter.selectPartition(index - 1); format.currentIndex = 0 }
        }
        Label { text: "Format:" }
        ComboBox { id: format; Layout.fillWidth: true; model: exporter.formats }
        Label {
            visible: dialog.error
            Layout.columnSpan: 2
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: dialog.error
            color: "#ff6050"
        }
        RowLayout {
            Layout.columnSpan: 2
            Layout.alignment: Qt.AlignRight
            Button { text: "Cancel"; onClicked: dialog.close() }
            Button {
                text: "Export…"
                highlighted: true
                enabled: format.count > 0
                onClicked: {
                    if (format.currentText === "Folder") { folders.open(); return; }
                    const name = exporter.fileName(format.currentText);
                    files.defaultSuffix = name.split(".").pop();
                    files.selectedFile = files.currentFolder + "/" + encodeURIComponent(name);
                    files.open();
                }
            }
        }
    }
    FileDialog { id: files; title: "Export"; fileMode: FileDialog.SaveFile; onAccepted: dialog.save(selectedFile) }
    FolderDialog { id: folders; title: "Export to a folder"; onAccepted: dialog.save(selectedFolder) }
}
