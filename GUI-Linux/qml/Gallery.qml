import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Lets the user flip through a series of pictures
ColumnLayout {
    id: gallery

    property var pictures: []
    property alias index: view.currentIndex
    property string empty

    spacing: 8
    PathView {
        id: view
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        model: gallery.pictures
        pathItemCount: 3
        preferredHighlightBegin: 0.5
        preferredHighlightEnd: 0.5
        highlightRangeMode: PathView.StrictlyEnforceRange
        snapMode: PathView.SnapOneItem
        focus: true
        Keys.onLeftPressed: decrementCurrentIndex()
        Keys.onRightPressed: incrementCurrentIndex()
        path: Path {
            startX: -view.width * 0.25; startY: view.height / 2
            PathAttribute { name: "zoom"; value: 0.5 }
            PathLine { x: view.width / 2; y: view.height / 2 }
            PathAttribute { name: "zoom"; value: 1 }
            PathLine { x: view.width * 1.25; y: view.height / 2 }
            PathAttribute { name: "zoom"; value: 0.5 }
        }
        delegate: Image {
            required property url modelData
            width: Math.min(view.width * 0.62, view.height * 4 / 3)
            height: width * 3 / 4
            scale: PathView.zoom ?? 1
            z: scale
            opacity: scale
            source: modelData
            asynchronous: true
            mipmap: true
        }
        Label {
            anchors.centerIn: parent
            visible: gallery.pictures.length === 0
            text: gallery.empty
            opacity: 0.7
        }
        WheelHandler { onWheel: (event) => event.angleDelta.y < 0 ? view.incrementCurrentIndex() : view.decrementCurrentIndex() }
    }
    RowLayout {
        visible: gallery.pictures.length > 0
        Layout.alignment: Qt.AlignHCenter
        IconButton { symbol: "left"; tip: "Previous"; onClicked: view.decrementCurrentIndex() }
        Label { text: (view.currentIndex + 1) + " / " + gallery.pictures.length }
        IconButton { symbol: "right"; tip: "Next"; onClicked: view.incrementCurrentIndex() }
    }
}
