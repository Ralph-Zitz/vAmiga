import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

SettingsPage {
    id: page

    required property var machine
    required property var window
    readonly property bool framebuffer: (prefs.revision, prefs.number("Cap.ScreenshotSource") === 2)
    readonly property bool custom: !framebuffer && (prefs.revision, prefs.number("Cap.ScreenshotCutout") === 3)

    GroupBox {
        title: "Snapshots"
        Layout.fillWidth: true
        GridLayout {
            columns: 2
            columnSpacing: 12
            Label { text: "Compression:" }
            PrefCombo { key: "Cap.SnapshotCompressor"; entries: [["Off", 0], ["GZIP", 1], ["LZ4", 2], ["RLE", 3]] }
            Item {}
            PrefCheck { text: "Auto-delete oldest snapshot"; key: "Cap.SnapshotAutoDelete" }
        }
    }
    GroupBox {
        title: "Screenshots"
        Layout.fillWidth: true
        GridLayout {
            columns: 2
            columnSpacing: 12
            Label { text: "Format:" }
            PrefCombo { key: "Cap.ScreenshotFormat"; entries: [["PNG image", 4], ["JPG image", 3], ["TIFF image", 0], ["BMP image", 1], ["GIF image", 2]] }
            Label { text: "Source:" }
            PrefCombo { key: "Cap.ScreenshotSource"; entries: [["Emulator Texture", 0], ["Upscaled Texture", 1], ["Framebuffer", 2]] }
            Label { text: "Cutout:"; visible: !page.framebuffer }
            PrefCombo {
                visible: !page.framebuffer
                key: "Cap.ScreenshotCutout"; entries: [["Visible Area", 0], ["Entire Texture", 1], ["Automatic", 2], ["Custom", 3]]
            }
            Label { text: "Size:"; visible: page.custom }
            RowLayout {
                visible: page.custom
                SpinBox {
                    from: 1; to: 9999; editable: true; textFromValue: v => String(v)
                    value: prefs.number("Cap.ScreenshotWidth"); onValueModified: prefs.set("Cap.ScreenshotWidth", value)
                }
                Label { text: "x" }
                SpinBox {
                    from: 1; to: 9999; editable: true; textFromValue: v => String(v)
                    value: prefs.number("Cap.ScreenshotHeight"); onValueModified: prefs.set("Cap.ScreenshotHeight", value)
                }
            }
            Item {}
            Button { text: "Show Folder"; onClicked: app.show(app.screenshotFolder()) }
        }
    }
}
