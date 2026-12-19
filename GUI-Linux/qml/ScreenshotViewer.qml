import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Dialog {
    id: dialog

    property var files: []

    function refresh() { files = app.screenshots() }
    function show() { refresh(); gallery.index = Math.max(0, files.length - 1); open() }

    title: "Screenshots"
    anchors.centerIn: parent
    width: Math.min(parent.width - 20, 760)
    height: Math.min(parent.height - 20, 540)
    modal: true

    ColumnLayout {
        anchors.fill: parent
        Gallery {
            id: gallery
            Layout.fillWidth: true
            Layout.fillHeight: true
            pictures: dialog.files
            empty: "No screenshots taken"
        }
        RowLayout {
            Label {
                Layout.fillWidth: true
                elide: Text.ElideMiddle
                text: dialog.files.length ? app.fileName(dialog.files[gallery.index]) : ""
            }
            Button { text: "Show Folder"; onClicked: app.show(app.screenshotFolder()) }
            Button {
                text: "Delete"; enabled: dialog.files.length > 0
                onClicked: { app.deleteScreenshot(dialog.files[gallery.index]); dialog.refresh() }
            }
            Button { text: "Close"; highlighted: true; onClicked: dialog.close() }
        }
    }
}
