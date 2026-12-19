import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

SettingsPage {
    id: page

    required property var machine
    required property var window
    property bool canSwitch: false
    Component.onCompleted: canSwitch = app.canSwitchDisplay(window)

    GroupBox {
        title: "Full Screen Mode"
        Layout.fillWidth: true
        GridLayout {
            columns: 1
            columnSpacing: 12
            PrefCheck { text: "Keep aspect ratio"; key: "General.FullscreenKeepAspectRatio" }
            PrefCheck { text: "Exit by pressing the ESC key"; key: "General.FullscreenExitOnEsc" }
            PrefCheck {
                text: "Switch the display to 50 Hz for PAL machines"
                key: "General.Fullscreen50Hz"
                enabled: page.canSwitch
            }
            Label {
                Layout.maximumWidth: 480
                wrapMode: Text.Wrap
                opacity: 0.7
                text: page.canSwitch ? "Makes scrolling perfectly smooth. The resolution may change while in full screen."
                    : "This display or desktop does not support switching to 50 Hz."
            }
        }
    }
    GroupBox {
        title: "Mouse"
        Layout.fillWidth: true
        GridLayout {
            columns: 1
            columnSpacing: 12
            Label { text: "Retain by pressing Ctrl+Alt+G, or" }
            PrefCheck { text: "by clicking inside the emulator"; key: "General.RetainMouseByClick" }
            PrefCheck { text: "by entering the emulator window"; key: "General.RetainMouseByEntering" }
            Label { text: "Release by pressing Ctrl+Alt+G, or" }
            PrefCheck { text: "by shaking"; key: "General.ReleaseMouseByShaking" }
        }
    }
    GroupBox {
        title: "Workflow"
        Layout.fillWidth: true
        GridLayout {
            columns: 1
            columnSpacing: 12
            PrefCheck { text: "Eject unsaved media without asking"; key: "General.EjectWithoutAsking" }
            PrefCheck { text: "Close unsaved instances without asking"; key: "General.CloseWithoutAsking" }
        }
    }
    GroupBox {
        title: "Activity"
        Layout.fillWidth: true
        GridLayout {
            columns: 1
            columnSpacing: 12
            PrefCheck { text: "Pause emulation while in background"; key: "General.PauseInBackground" }
        }
    }
}
