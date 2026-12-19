import QtQuick
import QtQuick.Controls

// A table of the inspector. The data is supplied by a RowModel
Rectangle {
    id: table

    property alias model: list.model
    property var columns: []            // Title, width (0 = all remaining space), right (optional)
    property bool marks: false          // Reserve space for a symbol in front of the rows
    property int rowHeight: 18

    signal markClicked(int row, var addr)
    signal rowClicked(int row, var addr)
    signal rowDoubleClicked(int row, var addr)

    readonly property int flexible: {
        let used = marks ? 24 : 4;
        for (const c of columns) used += c.width + 8;
        return Math.max(40, list.width - used - 12);
    }

    implicitWidth: {
        let used = marks ? 24 : 4;
        for (const c of columns) used += (c.width || 130) + 8;
        return used + 14;
    }
    implicitHeight: 160
    color: palette.base
    border { width: 1; color: Qt.alpha(palette.text, 0.18) }

    Row {
        id: header
        x: table.marks ? 25 : 5; y: 1
        height: table.columns.some(c => c.title) ? 20 : 0
        visible: height > 0
        spacing: 8
        Repeater {
            model: table.columns
            delegate: Label {
                required property var modelData
                width: modelData.width || table.flexible
                height: header.height
                text: modelData.title ?? ""
                font { pixelSize: 11; bold: true }
                horizontalAlignment: modelData.right ? Text.AlignRight : Text.AlignLeft
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }
        }
    }
    ListView {
        id: list
        anchors { fill: parent; margins: 1; topMargin: header.height + 1 }
        clip: true
        reuseItems: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { policy: list.contentHeight > list.height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff }

        Connections {
            target: list.model
            function onRevealed(row) { list.positionViewAtIndex(row, ListView.Contain) }
        }

        delegate: Rectangle {
            id: line
            required property int index
            required property var cells
            required property int mark
            required property int tone
            required property var addr
            readonly property bool current: index === list.model.current

            width: list.width
            height: table.rowHeight
            color: current ? palette.highlight : index % 2 ? Qt.alpha(palette.text, 0.035) : "transparent"

            MouseArea {
                anchors.fill: parent
                onClicked: (mouse) => {
                    if (table.marks && mouse.x < 22) table.markClicked(line.index, line.addr);
                    else table.rowClicked(line.index, line.addr);
                }
                onDoubleClicked: (mouse) => { if (!table.marks || mouse.x >= 22) table.rowDoubleClicked(line.index, line.addr) }
            }
            MarkSymbol { visible: table.marks; x: 5; anchors.verticalCenter: parent.verticalCenter; mark: line.mark }
            Row {
                x: table.marks ? 24 : 4
                height: parent.height
                spacing: 8
                Repeater {
                    model: table.columns.length
                    delegate: Label {
                        required property int index
                        width: table.columns[index].width || table.flexible
                        height: table.rowHeight
                        text: line.cells[index] ?? ""
                        textFormat: Text.PlainText
                        font { family: "monospace"; pixelSize: 11 }
                        horizontalAlignment: table.columns[index].right ? Text.AlignRight : Text.AlignLeft
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                        color: line.current ? palette.highlightedText : line.tone === 2 ? "#e04a3f" : palette.text
                        opacity: line.tone === 1 && !line.current ? 0.5 : 1
                    }
                }
            }
        }
    }
}
