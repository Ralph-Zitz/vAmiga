import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import vAmiga

ApplicationWindow {
    id: window

    width: 800
    height: 600 + (menuBar ? menuBar.height : 0) + footer.height
    minimumWidth: 400
    minimumHeight: 340
    title: machine.drives[0].name ? machine.drives[0].name + " – vAmiga" : "vAmiga"

    readonly property bool fullscreen: visibility === Window.FullScreen

    function toggleFullscreen() {
        if (fullscreen) showNormal(); else showFullScreen();
        display.forceActiveFocus();
    }
    function openPanels() {
        settings.show();
        inspector.show();
    }
    function chooseDisk(nr) {
        diskDialog.drive = nr;
        diskDialog.open();
    }

    onClosing: {
        display.releaseMouse();
        settings.close();
        inspector.close();
        app.closeWindow(window);
    }

    Machine {
        id: machine
        onFailed: (title, details) => {
            display.releaseMouse();
            errorDialog.title = title;
            errorText.text = details;
            errorDialog.open();
        }
    }

    SettingsWindow { id: settings; machine: machine }
    InspectorWindow { id: inspector; machine: machine }

    menuBar: MenuBar {
        visible: !window.fullscreen

        Menu {
            title: "Machine"
            Action { text: "New"; shortcut: "Ctrl+Shift+N"; onTriggered: app.newWindow() }
            Action { text: "Close"; shortcut: "Ctrl+Shift+Q"; onTriggered: window.close() }
            MenuSeparator {}
            Action { text: "Load Kickstart ROM…"; onTriggered: { romDialog.extension = false; romDialog.open() } }
            Action { text: "Load Extension ROM…"; onTriggered: { romDialog.extension = true; romDialog.open() } }
            Action { text: "Install AROS ROM"; onTriggered: machine.installAros() }
            MenuSeparator {}
            Action {
                text: machine.running ? "Pause" : "Continue"
                shortcut: "Ctrl+Shift+P"
                enabled: machine.powered
                onTriggered: machine.toggleRun()
            }
            Action {
                text: "Reset"
                shortcut: "Ctrl+Shift+R"
                enabled: machine.powered
                onTriggered: machine.reset()
            }
            Action {
                text: machine.powered ? "Power Off" : "Power On"
                enabled: machine.hasRom
                onTriggered: machine.togglePower()
            }
            MenuSeparator {}
            Action { text: "Toggle Warp Mode"; shortcut: "Ctrl+Shift+W"; onTriggered: machine.toggleWarp() }
        }
        Menu {
            id: driveMenu
            title: "Drives"
            Instantiator {
                model: 4
                delegate: Menu {
                    required property int index
                    readonly property var drive: machine.drives[index]
                    title: "Df" + index
                    enabled: drive.connected
                    Action { text: "Insert…"; onTriggered: window.chooseDisk(index) }
                    Action { text: "Eject"; enabled: drive.hasDisk; onTriggered: machine.ejectDisk(index) }
                }
                onObjectAdded: (index, menu) => driveMenu.insertMenu(index, menu)
                onObjectRemoved: (index, menu) => driveMenu.removeMenu(menu)
            }
        }
        Menu {
            title: "View"
            Action { text: "Enter Full Screen"; shortcut: "Ctrl+Shift+F"; onTriggered: window.toggleFullscreen() }
            Action {
                text: display.mouseGrabbed ? "Release Mouse" : "Grab Mouse"
                shortcut: "Ctrl+Alt+G"
                onTriggered: display.mouseGrabbed ? display.releaseMouse() : display.grabMouse()
            }
            MenuSeparator {}
            Action { text: "Settings…"; shortcut: "Ctrl+Shift+S"; onTriggered: settings.show() }
            Action { text: "Inspector…"; shortcut: "Ctrl+Shift+I"; onTriggered: inspector.show() }
            MenuSeparator {}
            Action { text: "Graphics: " + (display.gpu || "unknown"); enabled: false }
        }
    }

    background: Rectangle { color: "black" }

    AmigaScreen {
        id: display
        machine: machine
        focus: true
        anchors.centerIn: parent
        width: Math.min(parent.width, parent.height * 4 / 3)
        height: width * 3 / 4
        visible: machine.hasRom
    }

    DropArea {
        anchors.fill: parent
        onDropped: (drop) => {
            if (drop.hasUrls) machine.openFile(drop.urls[0]);
        }
    }

    ColumnLayout {
        anchors.centerIn: parent
        visible: !machine.hasRom
        spacing: 12

        Label {
            text: "vAmiga needs a Kickstart ROM to start."
            color: "white"
            font.pixelSize: 18
            Layout.alignment: Qt.AlignHCenter
        }
        Label {
            text: "Load your own, or use the free AROS replacement (not all games run with it)."
            color: "#b0b0b0"
            Layout.alignment: Qt.AlignHCenter
        }
        RowLayout {
            Layout.alignment: Qt.AlignHCenter
            Button { text: "Load ROM…"; onClicked: { romDialog.extension = false; romDialog.open() } }
            Button { text: "Use AROS"; onClicked: machine.installAros() }
        }
    }

    footer: ToolBar {
        visible: !window.fullscreen
        height: visible ? implicitHeight : 0

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 8
            anchors.rightMargin: 8
            spacing: 12

            Rectangle {
                implicitWidth: 18; implicitHeight: 6; radius: 2
                color: Qt.rgba(0.25 + 0.75 * machine.powerLed, 0.1, 0.1, 1)
                border.color: "#40000000"
            }
            Repeater {
                model: machine.drives
                delegate: DriveStatus { visible: modelData.connected }
            }
            Item { Layout.fillWidth: true }
            Label {
                visible: display.mouseGrabbed
                text: "Ctrl+Alt+G or shake to release the mouse"
                elide: Text.ElideRight
                Layout.maximumWidth: 280
            }
            Label {
                visible: display.softwareRendering
                text: "⚠ Software rendering"
                color: "#ff8040"
                font.bold: true
                HoverHandler { id: warning }
                ToolTip.visible: warning.hovered
                ToolTip.text: "No graphics card is used: " + display.gpu + ". Check your graphics driver."
            }
            Label { visible: !machine.hasAudio; text: "No audio" }
            Label { visible: machine.warping; text: "Warp" }
            Label {
                text: machine.running ? machine.fps.toFixed(0) + " fps" : machine.powered ? "Paused" : "Off"
            }
        }
    }

    FileDialog {
        id: diskDialog
        property int drive: 0
        title: "Insert a disk into Df" + drive
        nameFilters: ["Floppy disks (*.adf *.adz *.dms *.exe *.img *.st)", "All files (*)"]
        onAccepted: machine.insertDisk(drive, selectedFile)
    }
    FileDialog {
        id: romDialog
        property bool extension: false
        title: extension ? "Load an extension ROM" : "Load a Kickstart ROM"
        nameFilters: ["ROMs (*.rom *.bin)", "All files (*)"]
        onAccepted: machine.loadRom(selectedFile, extension)
    }
    Dialog {
        id: errorDialog
        anchors.centerIn: parent
        width: Math.min(window.width - 40, 440)
        modal: true
        standardButtons: Dialog.Ok
        onClosed: display.forceActiveFocus()
        Label { id: errorText; width: parent.width; wrapMode: Text.Wrap }
    }
}
