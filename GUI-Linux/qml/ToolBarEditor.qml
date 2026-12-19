import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Lets the user choose and arrange the groups of the toolbar
Dialog {
    id: dialog

    readonly property var names: ({ settings: "Settings", inspectors: "Inspectors", snapshots: "Snapshots", ports: "Control Ports",
                                    keyboard: "Keyboard", controls: "Controls", "-": "Flexible Space" })
    readonly property var items: (prefs.revision, prefs.text("View.ToolBarItems").split(",").filter(g => g))
    readonly property var missing: Object.keys(names).filter(n => n === "-" || items.indexOf(n) < 0)

    function store(list) { prefs.set("View.ToolBarItems", list.join(",")) }
    function move(from, to) { const list = items.slice(); list.splice(to, 0, list.splice(from, 1)[0]); store(list) }

    title: "Customize Toolbar"
    anchors.centerIn: parent
    width: 420
    modal: true
    standardButtons: Dialog.Close | Dialog.Reset
    onReset: store(["settings", "inspectors", "-", "snapshots", "-", "ports", "-", "keyboard", "-", "controls"])

    ColumnLayout {
        width: parent.width
        Repeater {
            model: dialog.items
            delegate: RowLayout {
                required property string modelData
                required property int index
                Label { text: dialog.names[modelData] ?? modelData; Layout.fillWidth: true }
                IconButton { symbol: "restore"; tip: "Move up"; enabled: index > 0; onClicked: dialog.move(index, index - 1) }
                IconButton { symbol: "take"; tip: "Move down"; enabled: index < dialog.items.length - 1; onClicked: dialog.move(index, index + 1) }
                IconButton { symbol: "trash"; tip: "Remove"; onClicked: dialog.store(dialog.items.filter((_, i) => i !== index)) }
            }
        }
        Flow {
            Layout.fillWidth: true
            spacing: 6
            Repeater {
                model: dialog.missing
                delegate: Button {
                    required property string modelData
                    text: "+ " + dialog.names[modelData]
                    onClicked: dialog.store(dialog.items.concat([modelData]))
                }
            }
        }
    }
}
