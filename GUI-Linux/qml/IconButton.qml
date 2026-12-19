import QtQuick
import QtQuick.Controls

// A button that shows an icon from the folder "icons"
ToolButton {
    id: button

    property string symbol
    property string tip
    property color tint: palette.buttonText

    icon.source: symbol ? "qrc:/icons/" + symbol + ".svg" : ""
    icon.color: enabled ? tint : Qt.rgba(tint.r, tint.g, tint.b, 0.35)
    icon.width: 20
    icon.height: 20
    focusPolicy: Qt.NoFocus
    ToolTip.visible: tip && hovered
    ToolTip.delay: 600
    ToolTip.text: tip
    Accessible.name: tip
}
