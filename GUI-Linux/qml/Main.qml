import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import vAmiga

ApplicationWindow {
    id: window

    readonly property bool fullscreen: visibility === Window.FullScreen
    readonly property bool showStatusBar: (prefs.revision, prefs.flag("View.StatusBar"))
    readonly property bool showToolBar: (prefs.revision, prefs.flag("View.ToolBar"))
    readonly property bool keepAspect: (prefs.revision, prefs.flag("General.FullscreenKeepAspectRatio"))
    property bool closing: false

    width: 800
    height: 600 + menuBar.height + header.height + footer.height
    minimumWidth: 400
    minimumHeight: 340
    title: {
        const name = machine.workspace ? app.fileName(machine.workspace).replace(/\.vamiga$/i, "") : machine.drives[0].name;
        return name ? name + " – vAmiga" : "vAmiga";
    }

    //
    // Functions used by the toolbar, the status bar, and the menus
    //

    function showSettings(page) { settings.open(page) }

    // Like in the macOS app, there can be several inspectors and dashboards
    property var inspectors: []
    property var dashboards: []
    function raiseWindow(w) { w.show(); w.raise(); w.requestActivate() }
    function addInspector(panel) {
        if (inspectors.length >= 8) return;
        const w = inspectorComponent.createObject(null, { machine: machine, nr: inspectors.length });
        if (panel) w.panel = panel;
        inspectors = inspectors.concat(w);
        w.another.connect(() => addInspector());
        w.closing.connect(() => { inspectors = inspectors.filter(i => i !== w); w.destroy() });
        raiseWindow(w);
    }
    function addDashboard(kind) {
        if (dashboards.length >= 24) return;
        const w = dashboardComponent.createObject(null, { machine: machine, gpuFps: () => statusBar.gpuFps, kind: kind ?? 0 });
        dashboards = dashboards.concat(w);
        w.another.connect(() => addDashboard((w.kind + 1) % w.names.length));
        w.closing.connect(() => { dashboards = dashboards.filter(i => i !== w); w.destroy() });
        raiseWindow(w);
    }
    function showInspector() { if (inspectors.length) raiseWindow(inspectors[0]); else addInspector() }
    function showDashboard() { if (dashboards.length) raiseWindow(dashboards[0]); else addDashboard() }

    function openPanels(page) {
        const dialogs = {
            newdisk: () => newDisk(0), newdrive: () => hardDiskCreator.show(0), drive: () => configureHardDrive(0),
            exportdisk: () => exportDisk(0, false), exportdrive: () => exportDisk(0, true), snapshots: browseSnapshots,
            screenshots: () => screenshotViewer.show(), toolbar: customizeToolBar, about: () => about.open(),
            console: () => retroShell.open(), keyboard: () => showKeyboard(false),
            dashboard: showDashboard, inspector: showInspector,
            question: () => ask("Drive df0 contains an unsaved disk.", "Proceed", () => {})
        };
        if (dialogs[page]) { dialogs[page](); return; }
        if (page.startsWith("inspector-")) { addInspector(page.substring(10)); return; }
        if (page.startsWith("dashboard-")) { addDashboard(Number(page.substring(10))); return; }
        settings.open(page);
        showInspector();
    }
    function focusScreen() { if (retroShell.shown) retroShell.grabFocus(); else display.forceActiveFocus() }
    function toggleConsole() { display.releaseMouse(); retroShell.toggle() }
    function showKeyboard(temporary) { display.releaseMouse(); virtualKeyboard.present(temporary) }
    function browseSnapshots() { display.releaseMouse(); snapshotViewer.show() }
    function customizeToolBar() { toolBarEditor.open() }

    function toggleFullscreen() {
        if (fullscreen) {
            showNormal();
            app.leavePalMode();
        } else {
            if (prefs.flag("General.Fullscreen50Hz") && machine.option("AMIGA.VIDEO_FORMAT") === 0) app.enterPalMode(window);
            showFullScreen();
        }
        focusScreen();
    }
    // Resizes the window such that all pixels have the same size
    function adjustSize() {
        if (fullscreen) return;
        if (visibility === Window.Maximized) showNormal();
        const h = Math.round(machine.textureRect.height * 313) * 2;
        height = h + menuBar.height + header.height + footer.height;
        width = Math.round(h * 4 / 3);
    }

    // Asks a question and continues if the user agrees. An empty question counts as agreement
    function ask(question, button, proceed, details) {
        if (!question) { proceed(); return; }
        display.releaseMouse();
        confirmation.title = question;
        confirmation.details = details ?? "Your changes will be lost if you proceed.";
        confirmation.button = button;
        confirmation.proceed = proceed;
        confirmation.open();
    }
    function askToPowerOff(proceed) {
        ask(machine.powered ? "The emulator must be powered off to perform this operation." : "", "Proceed", proceed);
    }
    function insertDisk(nr, url) { ask(machine.unsavedFloppies(nr), "Proceed", () => machine.insertDisk(nr, url)) }
    function ejectDisk(nr) { ask(machine.unsavedFloppies(nr), "Eject", () => machine.ejectDisk(nr)) }
    function chooseDisk(nr) { diskDialog.drive = nr; diskDialog.open() }
    function newDisk(nr) { ask(machine.unsavedFloppies(nr), "Proceed", () => floppyCreator.show(nr)) }
    function exportDisk(nr, hard) { exportDialog.show(nr, hard) }
    function attachHardDrive(nr, url) {
        ask(machine.unsavedHardDrives(nr), "Proceed", () => askToPowerOff(() => machine.attachHardDrive(nr, url)));
    }
    function chooseHardDrive(nr) { hardDriveDialog.drive = nr; hardDriveDialog.open() }
    function newHardDrive(nr) {
        ask(machine.unsavedHardDrives(nr), "Proceed", () => askToPowerOff(() => hardDiskCreator.show(nr)));
    }
    function detachHardDrive(nr) {
        ask(machine.unsavedHardDrives(nr), "Detach", () => askToPowerOff(() => machine.detachHardDrive(nr)));
    }
    function configureHardDrive(nr) { hardDiskConfigurator.show(nr) }
    function keepInFile(nr) { storageDialog.drive = nr; storageDialog.open() }

    function openFile(url) {
        const kind = app.fileKind(url);
        if (kind === "floppy") insertDisk(0, url);
        else if (kind === "hd") attachHardDrive(0, url);
        else if (kind === "workspace") openWorkspace(url);
        else machine.openFile(url);
    }
    function paste() {
        const text = app.clipboardText();
        if (text) { machine.autoType(text); return }
        errorDialog.title = "The clipboard contains no text";
        errorText.text = "Copy a text first. It is then typed on the Amiga’s keyboard.";
        errorDialog.open();
    }
    function openWorkspace(url) {
        ask(machine.unsavedFloppies() || machine.unsavedHardDrives(), "Proceed", () => machine.openWorkspace(url));
    }
    function saveWorkspace() {
        if (machine.workspace) machine.saveWorkspace(app.fileUrl(machine.workspace)); else workspaceSaveDialog.open();
    }

    onClosing: (close) => {
        const unsaved = prefs.flag("General.CloseWithoutAsking") ? ""
            : [machine.unsavedFloppies(), machine.unsavedHardDrives()].filter(t => t).join(" ");
        if (unsaved && !closing) {
            close.accepted = false;
            ask(unsaved, "Close", () => { window.closing = true; window.close() });
            return;
        }
        display.releaseMouse();
        app.leavePalMode();
        settings.close();
        for (const w of inspectors.concat(dashboards)) w.close();
        virtualKeyboard.close();
        app.closeWindow(window);
    }
    onActiveChanged: machine.setActive(active || settings.active || virtualKeyboard.active
                                              || inspectors.some(w => w.active) || dashboards.some(w => w.active))
    onVisibilityChanged: if (!fullscreen) app.leavePalMode()

    Component.onCompleted: display.forceActiveFocus()

    //
    // The machine
    //

    Machine {
        id: machine
        onFailed: (title, details) => {
            display.releaseMouse();
            errorDialog.title = title;
            errorText.text = details;
            errorDialog.open();
        }
        onFlash: (restored) => flash.start(restored ? 667 : 333)
        onConsoleRequested: (open) => { if (open) retroShell.open(); else retroShell.close() }
        onStateChanged: if (powered) display.appear()
        onShaken: display.mouseShaken()
        onQuitRequested: { window.closing = true; window.close() }
    }

    SettingsWindow { id: settings; machine: machine; mainWindow: window }
    Component { id: inspectorComponent; InspectorWindow {} }
    Component { id: dashboardComponent; DashboardWindow {} }
    VirtualKeyboard { id: virtualKeyboard; machine: machine }

    menuBar: MenuBar {
        id: menus
        visible: !window.fullscreen
        height: visible ? implicitHeight : 0

        Menu {
            title: "vAmiga"
            Action { text: "About vAmiga"; onTriggered: about.open() }
            MenuSeparator {}
            Action { text: "Settings…"; shortcut: "Ctrl+Shift+,"; onTriggered: settings.open() }
            MenuSeparator {}
            Action { text: "Inspector…"; shortcut: "Ctrl+Shift+I"; onTriggered: window.showInspector() }
            Action { text: "Dashboard…"; shortcut: "Ctrl+Shift+D"; onTriggered: window.showDashboard() }
            Action { text: "Console…"; shortcut: "Ctrl+Shift+K"; onTriggered: window.toggleConsole() }
            MenuSeparator {}
            Action { text: "Graphics: " + (display.gpu || "unknown"); enabled: false }
            MenuSeparator {}
            Action { text: "Quit"; shortcut: "Ctrl+Shift+Q"; onTriggered: app.quitAll() }
        }
        Menu {
            title: "Machine"
            Action { text: "New"; shortcut: "Ctrl+Shift+N"; onTriggered: app.newWindow() }
            Action { text: "Open…"; shortcut: "Ctrl+Shift+O"; onTriggered: workspaceOpenDialog.open() }
            Menu {
                id: recentWorkspaces
                title: "Open Recent"
                property int revision: 0
                readonly property var files: (revision, prefs.recent("workspace"))
                enabled: files.length > 0
                Connections { target: prefs; function onRecentChanged() { recentWorkspaces.revision++ } }
                Instantiator {
                    model: recentWorkspaces.files
                    delegate: MenuItem {
                        required property string modelData
                        text: app.fileName(modelData).replace(/&/g, "&&")
                        onTriggered: window.openWorkspace(app.fileUrl(modelData))
                    }
                    onObjectAdded: (index, item) => recentWorkspaces.insertItem(index, item)
                    onObjectRemoved: (index, item) => recentWorkspaces.removeItem(item)
                }
                MenuSeparator {}
                MenuItem { text: "Clear Menu"; onTriggered: prefs.clearRecent("workspace") }
            }
            MenuSeparator {}
            Action { text: "Close"; shortcut: "Ctrl+Shift+W"; onTriggered: window.close() }
            Action { text: "Save"; shortcut: "Ctrl+Shift+S"; enabled: machine.hasRom; onTriggered: window.saveWorkspace() }
            Action { text: "Save As…"; shortcut: "Ctrl+Alt+S"; enabled: machine.hasRom; onTriggered: workspaceSaveDialog.open() }
            Action {
                text: "Revert"; enabled: !!machine.workspace
                onTriggered: window.ask("Do you want to go back to the saved version of the workspace?", "Revert",
                                        () => machine.openWorkspace(app.fileUrl(machine.workspace)))
            }
            MenuSeparator {}
            Action { text: "Load Snapshot…"; onTriggered: snapshotOpenDialog.open() }
            Action { text: "Save Snapshot…"; enabled: machine.powered; onTriggered: snapshotSaveDialog.open() }
            Action { text: "Take Snapshot"; shortcut: "Ctrl+Shift++"; enabled: machine.powered; onTriggered: machine.takeSnapshot() }
            Action {
                text: "Restore Latest Snapshot"; shortcut: "Ctrl+Shift+-"; enabled: machine.snapshots.length > 0
                onTriggered: machine.restoreSnapshot()
            }
            Action { text: "Browse Snapshots…"; onTriggered: window.browseSnapshots() }
            MenuSeparator {}
            Action { text: "Import Script…"; onTriggered: scriptDialog.open() }
            MenuSeparator {}
            Action { text: "Take Screenshot"; shortcut: "Ctrl+Shift+3"; onTriggered: display.takeScreenshot() }
            Action { text: "Browse Screenshots…"; onTriggered: { display.releaseMouse(); screenshotViewer.show() } }
            MenuSeparator {}
            Action {
                text: "Restore Factory Settings"
                onTriggered: window.ask("Do you want to restore the factory settings?", "Restore", () => machine.factoryReset(),
                                        "All saved settings are deleted, and the emulator is powered off.")
            }
        }
        Menu {
            title: "Edit"
            Action {
                text: display.mouseGrabbed ? "Release Mouse" : "Grab Mouse"; shortcut: "Ctrl+Alt+G"
                onTriggered: display.mouseGrabbed ? display.releaseMouse() : display.grabMouse()
            }
            Action { text: "Paste"; shortcut: "Ctrl+Shift+V"; enabled: machine.running; onTriggered: window.paste() }
            MenuSeparator {}
            Action {
                text: machine.running ? "Pause" : "Continue"; shortcut: "Ctrl+Shift+P"; enabled: machine.powered
                onTriggered: machine.toggleRun()
            }
            Action { text: "Reset"; shortcut: "Ctrl+Shift+R"; enabled: machine.powered; onTriggered: machine.reset() }
            Action {
                text: machine.powered ? "Power Off" : "Power On"; enabled: machine.hasRom
                onTriggered: machine.togglePower()
            }
            MenuSeparator {}
            Action { text: "Step Over"; shortcut: "Ctrl+Shift+F10"; enabled: machine.powered && !machine.running; onTriggered: machine.stepOver() }
            Action { text: "Step Into"; shortcut: "Ctrl+Shift+F11"; enabled: machine.powered && !machine.running; onTriggered: machine.stepInto() }
            Action { text: "Finish Line"; enabled: machine.powered && !machine.running; onTriggered: machine.finishLine() }
            Action { text: "Finish Frame"; enabled: machine.powered && !machine.running; onTriggered: machine.finishFrame() }
            MenuSeparator {}
            Action { text: "Toggle Warp Mode"; shortcut: "Ctrl+Alt+W"; onTriggered: machine.toggleWarp() }
        }
        Menu {
            title: "View"
            Action {
                text: window.showToolBar ? "Hide Toolbar" : "Show Toolbar"; shortcut: "Ctrl+Alt+T"
                onTriggered: prefs.set("View.ToolBar", !window.showToolBar)
            }
            Action { text: "Customize Toolbar…"; onTriggered: toolBarEditor.open() }
            Action {
                text: window.showStatusBar ? "Hide Status Bar" : "Show Status Bar"; shortcut: "Ctrl+Alt+B"
                onTriggered: prefs.set("View.StatusBar", !window.showStatusBar)
            }
            MenuSeparator {}
            Action { text: "Adjust Window Size"; onTriggered: window.adjustSize() }
            Action {
                text: window.fullscreen ? "Exit Full Screen" : "Enter Full Screen"; shortcut: "Ctrl+Shift+F"
                onTriggered: window.toggleFullscreen()
            }
        }
        Menu {
            title: "Keyboard"
            Action { text: "Show…"; shortcut: "Ctrl+Alt+K"; onTriggered: window.showKeyboard(false) }
            MenuSeparator {}
            Action {
                text: "Control Warp Mode with Caps Lock Key"; checkable: true
                checked: (prefs.revision, prefs.flag("Controls.CapsLockWarp"))
                onTriggered: prefs.set("Controls.CapsLockWarp", !prefs.flag("Controls.CapsLockWarp"))
            }
            MenuSeparator {}
            Action { text: "Reset Keyboard Handler"; onTriggered: machine.resetKeyboard() }
        }
        Menu {
            title: "Help"
            Action { text: "vAmiga Help"; onTriggered: app.show("https://vamiga.dirkwhoffmann.de") }
        }
    }
    DriveMenus { window: window; machine: machine; bar: menus; first: 5 }

    header: MainToolBar {
        visible: window.showToolBar && !window.fullscreen
        height: visible ? implicitHeight : 0
        machine: machine
        window: window
    }

    background: Rectangle { color: "black" }

    //
    // The picture
    //

    // The splash screen. It shines through until the machine has been started
    Image {
        anchors.fill: parent
        visible: !display.visible || display.opacity < 1
        source: "qrc:/images/splash.jpg"
        sourceClipRect: Qt.rect(40, 30, 1524, 1142)
    }
    AmigaScreen {
        id: display

        // Gives the machine some time to start before the picture fades in
        property bool appeared: false
        function appear() { if (!appeared) { appeared = true; appearance.start() } }
        opacity: 0
        SequentialAnimation {
            id: appearance
            PauseAnimation { duration: 900 }
            NumberAnimation { target: display; property: "opacity"; to: 1; duration: 600 }
        }

        readonly property bool stretch: window.fullscreen && !window.keepAspect
        machine: machine
        focus: true
        anchors.centerIn: parent
        width: stretch ? parent.width : Math.min(parent.width, parent.height * aspect)
        height: stretch ? parent.height : width / aspect
        visible: machine.hasRom
        onExitFullscreenRequested: window.toggleFullscreen()
        onScreenshotSaved: (url) => { flash.start(333); notice.show("Screenshot saved as " + app.fileName(app.filePath(url))) }
        onScreenshotFailed: (details) => { errorDialog.title = "The screenshot could not be taken"; errorText.text = details; errorDialog.open() }
    }
    Rectangle {
        anchors.fill: display
        color: "white"
        visible: opacity > 0
        opacity: 0
        NumberAnimation on opacity {
            id: flash
            function start(ms) { duration = ms; restart() }
            running: false; from: 1; to: 0
        }
    }
    Rectangle {
        id: notice
        function show(text) { noticeText.text = text; noticeAnimation.restart() }
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 20
        width: noticeText.width + 24; height: noticeText.height + 12; radius: height / 2
        color: "#c0202020"
        opacity: 0
        Label { id: noticeText; anchors.centerIn: parent; color: "white" }
        SequentialAnimation {
            id: noticeAnimation
            PropertyAction { target: notice; property: "opacity"; value: 1 }
            PauseAnimation { duration: 1800 }
            NumberAnimation { target: notice; property: "opacity"; to: 0; duration: 400 }
        }
    }
    ConsoleOverlay {
        id: retroShell
        anchors.fill: parent
        machine: machine
        onClosed: display.forceActiveFocus()
    }
    DropZones {
        anchors.fill: parent
        machine: machine
        onFileDropped: (file, nr) => {
            if (nr < 0) window.openFile(file);
            else if (kind === "hd") window.attachHardDrive(nr, file);
            else window.insertDisk(nr, file);
        }
        onTextDropped: (text) => machine.autoType(text)
    }

    Rectangle {
        anchors.centerIn: parent
        width: welcome.width + 48; height: welcome.height + 36; radius: 12
        visible: !machine.hasRom
        color: "#e0202020"
    }
    ColumnLayout {
        id: welcome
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
            Button { text: "Load ROM…"; onClicked: romDialog.open() }
            Button { text: "Use AROS"; onClicked: machine.installAros() }
            Button { text: "Settings…"; onClicked: settings.open("roms") }
        }
    }

    footer: StatusBar {
        id: statusBar
        visible: window.showStatusBar && !window.fullscreen
        height: visible ? implicitHeight : 0
        machine: machine
        display: display
        onDriveClicked: (nr) => window.chooseDisk(nr)
        onServerClicked: settings.open("server")
        onTrackClicked: {
            errorDialog.title = machine.infoText || "Track mode";
            errorText.text = machine.stateDescription();
            errorDialog.open();
        }
    }

    //
    // Dialogs
    //

    FloppyCreator { id: floppyCreator; machine: machine; onClosed: window.focusScreen() }
    HardDiskCreator { id: hardDiskCreator; machine: machine; onClosed: window.focusScreen() }
    HardDiskConfigurator { id: hardDiskConfigurator; machine: machine; onClosed: window.focusScreen() }
    ExportDialog { id: exportDialog; machine: machine }
    SnapshotViewer { id: snapshotViewer; machine: machine }
    ScreenshotViewer { id: screenshotViewer; onClosed: window.focusScreen() }
    ToolBarEditor { id: toolBarEditor; onClosed: window.focusScreen() }

    FileDialog {
        id: diskDialog
        property int drive: 0
        title: "Insert a disk into Df" + drive
        nameFilters: ["Floppy disks (*.adf *.adz *.dms *.exe *.img *.ima *.st *.gz *.zip)", "All files (*)"]
        onAccepted: window.insertDisk(drive, selectedFile)
    }
    FileDialog {
        id: hardDriveDialog
        property int drive: 0
        title: "Attach a hard drive to Hd" + drive
        nameFilters: ["Hard drives (*.hdf *.hdz *.zip *.gz)", "All files (*)"]
        onAccepted: window.attachHardDrive(drive, selectedFile)
    }
    FileDialog {
        id: storageDialog
        property int drive: 0
        title: "Save the hard drive as"
        fileMode: FileDialog.SaveFile
        defaultSuffix: "hdf"
        nameFilters: ["Hard drives (*.hdf)"]
        onAccepted: machine.keepInFile(drive, selectedFile)
    }
    FileDialog {
        id: romDialog
        title: "Load a Kickstart ROM"
        nameFilters: ["ROMs (*.rom *.bin)", "All files (*)"]
        onAccepted: machine.loadRom(selectedFile)
    }
    FolderDialog { id: workspaceOpenDialog; title: "Open a workspace (*.vamiga folder)"; onAccepted: window.openWorkspace(selectedFolder) }
    FileDialog {
        id: workspaceSaveDialog
        title: "Save the workspace"
        fileMode: FileDialog.SaveFile
        defaultSuffix: "vamiga"
        nameFilters: ["Workspaces (*.vamiga)"]
        onAccepted: machine.saveWorkspace(selectedFile)
    }
    FileDialog {
        id: snapshotOpenDialog
        title: "Load a snapshot"
        nameFilters: ["Snapshots (*.vasnap)", "All files (*)"]
        onAccepted: machine.loadSnapshot(selectedFile)
    }
    FileDialog {
        id: snapshotSaveDialog
        title: "Save a snapshot"
        fileMode: FileDialog.SaveFile
        defaultSuffix: "vasnap"
        nameFilters: ["Snapshots (*.vasnap)"]
        onAccepted: machine.saveSnapshot(selectedFile)
    }
    FileDialog {
        id: scriptDialog
        title: "Import a script"
        nameFilters: ["RetroShell scripts (*.retrosh)", "All files (*)"]
        onAccepted: machine.runScript(selectedFile)
    }
    Dialog {
        id: confirmation
        property string details
        property string button
        property var proceed
        anchors.centerIn: parent
        width: Math.min(window.width - 40, 460)
        modal: true
        onClosed: window.focusScreen()
        ColumnLayout {
            width: parent.width
            spacing: 16
            Label { text: confirmation.details; Layout.fillWidth: true; wrapMode: Text.Wrap }
            RowLayout {
                Layout.alignment: Qt.AlignRight
                Button { text: "Cancel"; onClicked: confirmation.close() }
                Button {
                    text: confirmation.button
                    highlighted: true
                    // The next step may open this dialog again
                    onClicked: { const next = confirmation.proceed; confirmation.close(); Qt.callLater(next) }
                }
            }
        }
    }
    Dialog {
        id: errorDialog
        anchors.centerIn: parent
        width: Math.min(window.width - 40, 520)
        height: Math.min(implicitHeight, window.height - 40)
        modal: true
        standardButtons: Dialog.Ok
        onClosed: window.focusScreen()
        ScrollView {
            anchors.fill: parent
            contentWidth: availableWidth
            Label { id: errorText; width: parent.width; wrapMode: Text.Wrap; textFormat: Text.PlainText }
        }
    }
    Dialog {
        id: about
        title: "About vAmiga"
        anchors.centerIn: parent
        width: Math.min(window.width - 40, 460)
        modal: true
        standardButtons: Dialog.Ok
        onClosed: window.focusScreen()
        Label {
            width: parent.width
            wrapMode: Text.Wrap
            text: "vAmiga " + app.version() + " for Linux\n\n"
                + "The emulator was written by Dirk W. Hoffmann. This edition replaces the macOS interface and uses the same emulator core.\n\n"
                + "Licensed under the GNU General Public License v3 or later. The emulator core is published under the Mozilla Public License v2."
        }
    }
}
