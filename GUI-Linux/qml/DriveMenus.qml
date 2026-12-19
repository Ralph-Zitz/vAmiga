import QtQuick
import QtQuick.Controls

// Creates the menus Df0 ... Df3 and Hd0 ... Hd3 in the menu bar
Item {
    id: root

    required property var window
    required property var machine
    required property MenuBar bar

    // Number of menus in front of and behind the drive menus
    property int first: 5

    component RecentMenu: Menu {
        id: recent
        property string kind
        property string clearText: "Clear Menu"
        signal picked(string path)
        readonly property var files: (revision, prefs.recent(kind))
        property int revision: 0
        enabled: files.length > 0

        property Connections link: Connections {
            target: prefs
            function onRecentChanged() { recent.revision++ }
        }
        property Instantiator entries: Instantiator {
            model: recent.files
            delegate: MenuItem {
                required property string modelData
                text: app.fileName(modelData).replace(/&/g, "&&")
                ToolTip.visible: hovered
                ToolTip.delay: 600
                ToolTip.text: modelData
                onTriggered: recent.picked(modelData)
            }
            onObjectAdded: (index, item) => recent.insertItem(index, item)
            onObjectRemoved: (index, item) => recent.removeItem(item)
        }
        MenuSeparator {}
        MenuItem { text: recent.clearText; onTriggered: prefs.clearRecent(recent.kind) }
    }

    Component {
        id: floppyMenu
        Menu {
            property int nr: 0
            readonly property var drive: root.machine.drives[nr]
            title: "Df" + nr

            Action { text: "New…"; onTriggered: root.window.newDisk(nr) }
            Action { text: "Insert…"; onTriggered: root.window.chooseDisk(nr) }
            RecentMenu {
                title: "Insert Recent"; kind: "floppy"
                onPicked: (path) => root.window.insertDisk(nr, app.fileUrl(path))
            }
            MenuSeparator {}
            Action { text: "Eject"; enabled: drive.hasDisk; onTriggered: root.window.ejectDisk(nr) }
            MenuSeparator {}
            Action { text: "Export…"; enabled: drive.hasDisk; onTriggered: root.window.exportDisk(nr, false) }
            RecentMenu {
                title: "Export To"; kind: "export" + nr
                enabled: files.length > 0 && drive.hasDisk
                onPicked: (path) => root.machine.exportDiskTo(nr, path)
            }
            MenuSeparator {}
            Action {
                text: "Write Protected"; checkable: true; enabled: drive.hasDisk; checked: drive.writeProtected
                onTriggered: root.machine.setWriteProtected(nr, !drive.writeProtected)
            }
        }
    }
    Component {
        id: hardMenu
        Menu {
            property int nr: 0
            readonly property var drive: root.machine.hardDrives[nr]
            title: "Hd" + nr

            Action { text: "New…"; onTriggered: root.window.newHardDrive(nr) }
            Action { text: "Attach…"; onTriggered: root.window.chooseHardDrive(nr) }
            RecentMenu {
                title: "Attach Recent"; kind: "hd"
                onPicked: (path) => root.window.attachHardDrive(nr, app.fileUrl(path))
            }
            Action { text: "Detach"; onTriggered: root.window.detachHardDrive(nr) }
            MenuSeparator {}
            Action { text: "Export…"; enabled: drive.hasDisk; onTriggered: root.window.exportDisk(nr, true) }
            Menu {
                title: "Storage"
                enabled: drive.hasDisk
                Action {
                    text: "Memory Only"; checkable: true; checked: !drive.path
                    onTriggered: root.machine.keepInMemory(nr)
                }
                Action {
                    text: drive.path ? app.fileName(drive.path) : "Image File…"; checkable: true; checked: !!drive.path
                    onTriggered: if (!drive.path) root.window.keepInFile(nr)
                }
                MenuSeparator {}
                Action {
                    text: "Write Through"; checkable: true; checked: drive.writeThrough; enabled: !!drive.path
                    onTriggered: root.machine.setWriteThrough(nr, !drive.writeThrough)
                }
                Action { text: "Persist"; enabled: drive.dirty; onTriggered: root.machine.persistHardDrive(nr) }
            }
            MenuSeparator {}
            Action { text: "Properties…"; enabled: drive.hasDisk; onTriggered: root.window.configureHardDrive(nr) }
            MenuSeparator {}
            Action {
                text: "Bootable"; checkable: true; checked: drive.bootable; enabled: drive.hasDisk
                onTriggered: root.machine.setBootable(nr, !drive.bootable)
            }
            Action {
                text: "Write Protected"; checkable: true; checked: drive.writeProtected; enabled: drive.hasDisk
                onTriggered: root.machine.setHardDriveProtected(nr, !drive.writeProtected)
            }
        }
    }

    // Only connected drives have a menu. Rebuild it only if this list changes
    readonly property string connected:
        root.machine.drives.filter(d => d.connected).map(d => "f" + d.nr)
        .concat(root.machine.hardDrives.filter(d => d.connected).map(d => "h" + d.nr)).join(",")

    Instantiator {
        model: root.connected ? root.connected.split(",") : []
        delegate: QtObject {
            required property string modelData
            property Menu menu: (modelData[0] === "f" ? floppyMenu : hardMenu).createObject(root.window, { nr: Number(modelData[1]) })
        }
        onObjectAdded: (index, object) => root.bar.insertMenu(root.first + index, object.menu)
        onObjectRemoved: (index, object) => { root.bar.removeMenu(object.menu); object.menu.destroy() }
    }
}
