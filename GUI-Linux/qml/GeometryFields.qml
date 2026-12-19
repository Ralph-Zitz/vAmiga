import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Edits the geometry of a hard drive
GridLayout {
    property alias cylinders: c.value
    property alias heads: h.value
    property alias sectors: s.value

    columns: 2
    columnSpacing: 12
    Label { text: "Cylinders:" }
    SpinBox { id: c; from: 1; to: 65536; editable: true; textFromValue: v => String(v); valueFromText: t => parseInt(t) || 0 }
    Label { text: "Heads:" }
    SpinBox { id: h; from: 1; to: 16; editable: true }
    Label { text: "Sectors:" }
    SpinBox { id: s; from: 16; to: 64; editable: true }
}
