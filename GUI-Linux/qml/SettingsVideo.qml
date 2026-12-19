import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

SettingsPage {
    id: page

    required property var machine
    required property var window
    property int revision: 0
    function value(key) { return (revision, machine.option(key)) }
    Connections { target: page.machine; function onOptionsChanged() { page.revision++ } }

    GroupBox {
        title: "Color"
        Layout.fillWidth: true
        GridLayout {
            columns: 2
            columnSpacing: 12
            Label { text: "Palette:" }
            OptionCombo { machine: page.machine; option: "MON.PALETTE"; choices: [{ text: "Color", value: 0 }, { text: "RGB", value: 1 }, { text: "Black & White", value: 2 }, { text: "Paper White", value: 3 }, { text: "Green", value: 4 }, { text: "Amber", value: 5 }, { text: "Sepia", value: 6 }] }
            Label { text: "Brightness:" }
            OptionSlider { machine: page.machine; option: "MON.BRIGHTNESS"; from: 0; to: 100 }
            Label { text: "Contrast:" }
            OptionSlider { machine: page.machine; option: "MON.CONTRAST"; from: 0; to: 100 }
            Label { text: "Saturation:" }
            OptionSlider { machine: page.machine; option: "MON.SATURATION"; from: 0; to: 100 }
        }
    }
    GroupBox {
        title: "Geometry"
        Layout.fillWidth: true
        GridLayout {
            columns: 2
            columnSpacing: 12
            Label { text: "Zoom:" }
            OptionCombo { machine: page.machine; option: "MON.ZOOM"; choices: [{ text: "Custom", value: 0 }, { text: "Narrow", value: 1 }, { text: "Wide", value: 2 }, { text: "Extreme", value: 3 }] }
            Label { text: "Horizontal zoom:" }
            OptionSlider { machine: page.machine; option: "MON.HZOOM"; from: 0; to: 1000; enabled: page.value("MON.ZOOM") === 0 }
            Label { text: "Vertical zoom:" }
            OptionSlider { machine: page.machine; option: "MON.VZOOM"; from: 0; to: 1000; enabled: page.value("MON.ZOOM") === 0 }
            Label { text: "Center:" }
            OptionCombo { machine: page.machine; option: "MON.CENTER"; choices: [{ text: "Custom", value: 0 }, { text: "Automatic", value: 1 }] }
            Label { text: "Horizontal center:" }
            OptionSlider { machine: page.machine; option: "MON.HCENTER"; from: 0; to: 1000; enabled: page.value("MON.CENTER") === 0 }
            Label { text: "Vertical center:" }
            OptionSlider { machine: page.machine; option: "MON.VCENTER"; from: 0; to: 1000; enabled: page.value("MON.CENTER") === 0 }
        }
    }
    GroupBox {
        title: "Effects (stored, but not drawn yet)"
        Layout.fillWidth: true
        GridLayout {
            columns: 2
            columnSpacing: 12
            Label { text: "Enhancer:" }
            OptionCombo { machine: page.machine; option: "MON.ENHANCER"; choices: [{ text: "None", value: 0 }, { text: "EPX (2x)", value: 1 }, { text: "xBR (4x)", value: 2 }] }
            Label { text: "Upscaler:" }
            OptionCombo { machine: page.machine; option: "MON.UPSCALER"; choices: [{ text: "None", value: 0 }, { text: "EPX (2x)", value: 1 }, { text: "xBR (4x)", value: 2 }] }
            OptionCheck { text: "Blur"; machine: page.machine; option: "MON.BLUR" }
            OptionSlider { machine: page.machine; option: "MON.BLUR_RADIUS"; from: 0; to: 1000 }
            OptionCheck { text: "Bloom"; machine: page.machine; option: "MON.BLOOM" }
            OptionSlider { machine: page.machine; option: "MON.BLOOM_RADIUS"; from: 0; to: 1000 }
            Label { text: "Bloom brightness:" }
            OptionSlider { machine: page.machine; option: "MON.BLOOM_BRIGHTNESS"; from: 0; to: 1000 }
            Label { text: "Bloom weight:" }
            OptionSlider { machine: page.machine; option: "MON.BLOOM_WEIGHT"; from: 0; to: 1000 }
            OptionCheck { text: "Flicker fixer"; machine: page.machine; option: "MON.FLICKER_FIXER" }
            OptionSlider { machine: page.machine; option: "MON.FLICKER_JITTER"; from: 0; to: 1000 }
            Label { text: "Dot mask:" }
            OptionCombo { machine: page.machine; option: "MON.DOTMASK"; choices: [{ text: "None", value: 0 }, { text: "Bisected", value: 1 }, { text: "Trisected", value: 2 }, { text: "Bisected, shifted", value: 3 }, { text: "Trisected, shifted", value: 4 }] }
            Label { text: "Dot mask brightness:" }
            OptionSlider { machine: page.machine; option: "MON.DOTMASK_BRIGHTNESS"; from: 0; to: 1000 }
            Label { text: "Scanlines:" }
            OptionCombo { machine: page.machine; option: "MON.SCANLINES"; choices: [{ text: "None", value: 0 }, { text: "Embedded", value: 1 }, { text: "Superimposed", value: 2 }] }
            Label { text: "Scanline brightness:" }
            OptionSlider { machine: page.machine; option: "MON.SCANLINE_BRIGHTNESS"; from: 0; to: 1000 }
            Label { text: "Scanline weight:" }
            OptionSlider { machine: page.machine; option: "MON.SCANLINE_WEIGHT"; from: 0; to: 1000 }
            OptionCheck { text: "Ray disalignment"; machine: page.machine; option: "MON.DISALIGNMENT" }
            Item {}
            Label { text: "Horizontal shift:" }
            OptionSlider { machine: page.machine; option: "MON.DISALIGNMENT_H"; from: 0; to: 1000 }
            Label { text: "Vertical shift:" }
            OptionSlider { machine: page.machine; option: "MON.DISALIGNMENT_V"; from: 0; to: 1000 }
        }
    }
}
