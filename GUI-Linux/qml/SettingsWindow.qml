import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    id: window

    required property var machine
    required property var mainWindow
    property string page: "summary"

    // Kind of page: "gui" = saved at once, "machine" = saved with a button
    readonly property var pages: [
        { name: "general",       title: "General",       icon: "gear",     kind: "gui",  group: "General" },
        { name: "captures",      title: "Captures",      icon: "camera",   kind: "gui",  group: "Cap" },
        { name: "controls",      title: "Controls",      icon: "keys",     kind: "gui",  group: "Controls" },
        { name: "devices",       title: "Devices",       icon: "gamepad",  kind: "gui",  group: "Devices" },
        { name: "summary",       title: "Summary",       icon: "list",     kind: "machine" },
        { name: "roms",          title: "ROMs",          icon: "chip",     kind: "machine", locked: true },
        { name: "hardware",      title: "Hardware",      icon: "server",   kind: "machine", locked: true },
        { name: "memory",        title: "Memory",        icon: "memory",   kind: "machine", locked: true },
        { name: "peripherals",   title: "Peripherals",   icon: "disk",     kind: "machine", locked: true },
        { name: "performance",   title: "Performance",   icon: "rocket",   kind: "machine" },
        { name: "compatibility", title: "Compatibility", icon: "check",    kind: "machine" },
        { name: "audio",         title: "Audio",         icon: "audio",    kind: "machine" },
        { name: "video",         title: "Video",         icon: "video",    kind: "machine" },
        { name: "server",        title: "Server",        icon: "console",  kind: "machine" }
    ]
    readonly property var current: pages.find(p => p.name === page) ?? pages[4]

    function open(name) {
        if (name && pages.some(p => p.name === name)) page = name;
        show();
        raise();
        requestActivate();
    }

    title: "Settings – " + current.title
    width: 820
    height: 640
    minimumWidth: 620
    minimumHeight: 420

    RowLayout {
        anchors.fill: parent
        spacing: 0

        ListView {
            Layout.preferredWidth: 170
            Layout.fillHeight: true
            topMargin: 8
            clip: true
            model: window.pages
            delegate: ItemDelegate {
                required property var modelData
                width: ListView.view.width
                text: modelData.title
                icon.source: "qrc:/icons/" + modelData.icon + ".svg"
                icon.color: highlighted ? palette.highlightedText : palette.buttonText
                icon.width: 18; icon.height: 18
                highlighted: window.page === modelData.name
                onClicked: window.page = modelData.name
            }
        }
        ToolSeparator { Layout.fillHeight: true }
        ColumnLayout {
            Layout.margins: 14
            spacing: 10

            RowLayout {
                visible: (window.current.locked || window.page === "summary") && window.machine.powered
                IconButton { symbol: "lock"; enabled: false; implicitHeight: 24 }
                Label { text: "Some options are locked while the emulator is powered on."; Layout.fillWidth: true; elide: Text.ElideRight }
                Button { text: "Power Off"; onClicked: window.mainWindow.askToPowerOff(() => window.machine.powerOff()) }
            }
            Loader {
                Layout.fillWidth: true
                Layout.fillHeight: true
                // Passing on the machine at creation time makes it available to all controls
                property string file: "Settings" + window.current.name[0].toUpperCase() + window.current.name.slice(1) + ".qml"
                function load() { setSource(file, { machine: window.machine, window: window.mainWindow }) }
                onFileChanged: load()
                Component.onCompleted: load()
            }
            RowLayout {
                Button {
                    id: revert
                    text: "Revert to…"
                    onClicked: presets.popup(revert, 0, -presets.height)
                    Menu {
                        id: presets
                        Instantiator {
                            model: window.current.kind === "gui" || window.page === "summary"
                                ? ["Standard Settings"] : window.machine.presets(window.page)
                            delegate: MenuItem {
                                required property string modelData
                                text: modelData
                                onTriggered: {
                                    if (window.page === "devices") gamepads.resetMappings();
                                    else if (window.current.kind === "gui") prefs.reset(window.current.group);
                                    else window.machine.revertPage(window.page, modelData);
                                }
                            }
                            onObjectAdded: (index, item) => presets.insertItem(index, item)
                            onObjectRemoved: (index, item) => presets.removeItem(item)
                        }
                    }
                }
                Item { Layout.fillWidth: true }
                Label { id: saved; text: "Saved"; opacity: 0; OpacityAnimator on opacity { id: fade; running: false; from: 1; to: 0; duration: 1800 } }
                Label { visible: window.current.kind === "gui"; text: "Changes are saved automatically"; opacity: 0.6 }
                Button {
                    visible: window.current.kind === "machine"
                    text: "Save as Default"
                    highlighted: true
                    ToolTip.visible: hovered
                    ToolTip.delay: 600
                    ToolTip.text: "New emulator windows start with these settings"
                    onClicked: { window.machine.savePage(window.page); fade.restart() }
                }
            }
        }
    }
}
