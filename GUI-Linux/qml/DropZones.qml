import QtQuick

// Lets the user drop a disk into a certain drive
DropArea {
    id: area

    required property var machine

    property string kind                        // "floppy" or "hd"
    property bool small: false                  // A 5.25" disk
    property int hovered: -1
    property bool open: false
    property real progress: open ? 1 : 0
    Behavior on progress { NumberAnimation { duration: 250 } }

    readonly property var drives: kind === "hd" ? machine.hardDrives : machine.drives
    readonly property real zoneWidth: width / 6
    readonly property real zoneHeight: zoneWidth * 0.9
    readonly property real margin: zoneWidth / 8

    // The file has been dropped into a drive, or somewhere else (nr = -1)
    signal fileDropped(url file, int nr)

    // A text has been dropped, which is typed on the keyboard
    signal textDropped(string text)

    function isEnabled(nr) {
        if (kind === "hd") return nr === 0 || drives[nr].connected;
        return drives[nr].connected && (machine.option("DRIVE.TYPE", nr) === 2) === small;
    }
    function zoneAt(x, y) {
        for (let i = 0; i < 4; i++) {
            const zone = zones.itemAt(i);
            if (zone.contains(zone.mapFromItem(area, x, y))) return i;
        }
        return -1;
    }

    onEntered: (drag) => {
        hovered = -1;
        if (!drag.hasUrls) { drag.accepted = drag.hasText && machine.running; return; }
        const url = drag.urls[0];
        const type = app.diskKind(url);
        if (type) {
            kind = type === "hd" ? "hd" : "floppy";
            small = type === "floppy525";
            open = true;
        }
    }
    onPositionChanged: (drag) => { hovered = open ? zoneAt(drag.x, drag.y) : -1 }
    onExited: { open = false; hovered = -1 }
    onDropped: (drop) => {
        const nr = open ? zoneAt(drop.x, drop.y) : -1;
        const refused = nr >= 0 && !isEnabled(nr);
        open = false;
        hovered = -1;
        if (!drop.hasUrls && drop.hasText) { textDropped(drop.text); return; }
        if (!drop.hasUrls || refused) { drop.accepted = false; return; }
        fileDropped(drop.urls[0], nr);
    }

    Repeater {
        id: zones
        model: 4
        delegate: Item {
            id: zone

            required property int index
            readonly property bool usable: area.progress > 0 && area.isEnabled(index)
            readonly property bool hover: usable && area.hovered === index
            readonly property string symbol: area.kind === "hd" ? "Hdr" : area.small ? "525" : "35"

            x: area.width / 2 + (index - 2) * area.zoneWidth + (index - 1.5) * area.margin
            y: 24 - area.zoneHeight * (1 - area.progress)
            width: area.zoneWidth
            height: area.zoneHeight
            visible: area.progress > 0
            opacity: 0.92 * area.progress

            Image {
                anchors.fill: parent
                mipmap: true
                source: "qrc:/images/drop" + (!zone.usable ? "Disabled" : zone.hover ? zone.symbol
                                              : area.drives[zone.index].hasDisk ? zone.symbol + "Gray" : "Empty") + ".png"
            }
            Rectangle {
                y: parent.height + area.margin / 2
                width: parent.width
                height: width / 4
                radius: 4
                color: "#eff1f0"
                border.color: "#b0b0b0"
                Text {
                    anchors.centerIn: parent
                    text: (area.kind === "hd" ? "HD" : "DF") + zone.index
                    font.pixelSize: parent.height * 0.5
                    color: zone.usable ? "#505050" : "#b8b8b8"
                }
            }
        }
    }
}
