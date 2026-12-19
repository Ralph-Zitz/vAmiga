import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

// Shows an installed ROM and lets the user exchange it
GroupBox {
    id: slot

    required property var machine
    required property bool extension
    property var info: machine.romInfo(extension)

    Connections {
        target: slot.machine
        function onRomChanged() { slot.info = slot.machine.romInfo(slot.extension) }
    }

    RowLayout {
        width: parent.width
        spacing: 14
        Image {
            source: "qrc:/icons/chip.svg"
            sourceSize: Qt.size(56, 56)
            opacity: slot.info.installed ? 1 : 0.3
            Rectangle { anchors.fill: parent; z: -1; radius: 6; color: "#c0c0c0" }
        }
        Column {
            Layout.fillWidth: true
            spacing: 3
            Label { text: slot.info.title; font.bold: true }
            Label { visible: slot.info.installed; text: slot.info.revision }
            Label { visible: slot.info.installed && !!slot.info.released; text: slot.info.released; opacity: 0.7 }
            Label { visible: !!slot.info.type; text: slot.info.type; opacity: 0.7 }
            Label { visible: slot.info.patched; text: "Patched"; color: "#d0a020" }
            Label {
                visible: slot.info.relocated && !slot.extension
                text: "⚠ This is a relocation image. It won't work in the ROM slot."
                color: "#ff8040"
            }
            RowLayout {
                visible: slot.extension && slot.info.installed
                Label { text: "Mapped to:" }
                OptionCombo {
                    machine: slot.machine; option: "MEM.EXT_START"; enabled: !slot.machine.powered
                    choices: [{ text: "$E00000", value: 0xE0 }, { text: "$F00000", value: 0xF0 }]
                }
            }
        }
        ColumnLayout {
            enabled: !slot.machine.powered
            Button { text: "Load…"; Layout.fillWidth: true; onClicked: dialog.open() }
            Button {
                id: library
                text: "Library"
                Layout.fillWidth: true
                onClicked: { menu.roms = slot.machine.romLibrary(slot.extension); menu.popup(library, 0, library.height) }
                Menu {
                    id: menu
                    property var roms: []
                    MenuItem { text: "The ROM folder contains no known ROMs"; enabled: false; visible: menu.roms.length === 0; height: visible ? implicitHeight : 0 }
                    Instantiator {
                        model: menu.roms
                        delegate: MenuItem {
                            required property var modelData
                            text: modelData.title
                            onTriggered: slot.machine.loadRom(modelData.url, slot.extension)
                        }
                        onObjectAdded: (index, item) => menu.insertItem(index, item)
                        onObjectRemoved: (index, item) => menu.removeItem(item)
                    }
                }
            }
            Button { text: "Remove"; Layout.fillWidth: true; enabled: slot.info.installed; onClicked: slot.machine.removeRom(slot.extension) }
        }
    }
    FileDialog {
        id: dialog
        title: slot.extension ? "Load an extension ROM" : "Load a Kickstart ROM"
        nameFilters: ["ROMs (*.rom *.bin)", "All files (*)"]
        onAccepted: slot.machine.loadRom(selectedFile, slot.extension)
    }
}
