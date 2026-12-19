import QtQuick
import QtQuick.Shapes

// State machine of an audio channel. The states are named 0, 1, 5, 2, and 3
Item {
    id: diagram

    property int current: 0
    property color color: palette.text
    readonly property var nodes: ({ 0: [46, 206], 1: [174, 206], 5: [302, 206], 2: [430, 206], 3: [302, 382] })
    readonly property real factor: Math.min(width / 476, height / 428)

    implicitWidth: 119
    implicitHeight: 107

    Shape {
        width: 476; height: 428
        transformOrigin: Item.TopLeft
        scale: diagram.factor
        preferredRendererType: Shape.CurveRenderer

        component Arc: ShapePath { strokeColor: diagram.color; strokeWidth: 6; fillColor: "transparent" }
        component Tip: ShapePath { strokeWidth: -1; fillColor: diagram.color }

        Arc { startX: 50; startY: 174; PathArc { x: 426; y: 174; radiusX: 192; radiusY: 192 } }
        Arc { startX: 270; startY: 396; PathArc { x: 52; y: 250; radiusX: 200; radiusY: 200 } }
        Arc { startX: 428; startY: 238; PathArc { x: 344; y: 368; radiusX: 200; radiusY: 200 } }
        Arc { startX: 292; startY: 350; PathArc { x: 388; y: 212; radiusX: 260; radiusY: 260 } }
        Arc { startX: 72; startY: 182; PathQuad { x: 142; y: 176; controlX: 108; controlY: 134 } }
        Arc { startX: 200; startY: 182; PathQuad { x: 270; y: 176; controlX: 236; controlY: 134 } }
        Arc { startX: 328; startY: 182; PathQuad { x: 398; y: 176; controlX: 364; controlY: 134 } }
        Arc { startX: 150; startY: 232; PathQuad { x: 80; y: 236; controlX: 112; controlY: 276 } }
        Arc { startX: 292; startY: 238; PathQuad { x: 68; y: 246; controlX: 176; controlY: 332 } }
        Tip { PathPolyline { path: [Qt.point(152, 186), Qt.point(130, 178), Qt.point(148, 160)] } }
        Tip { PathPolyline { path: [Qt.point(280, 186), Qt.point(258, 178), Qt.point(276, 160)] } }
        Tip { PathPolyline { path: [Qt.point(408, 186), Qt.point(386, 178), Qt.point(404, 160)] } }
        Tip { PathPolyline { path: [Qt.point(68, 230), Qt.point(92, 234), Qt.point(76, 254)] } }
        Tip { PathPolyline { path: [Qt.point(48, 238), Qt.point(40, 264), Qt.point(66, 258)] } }
        Tip { PathPolyline { path: [Qt.point(334, 374), Qt.point(342, 350), Qt.point(358, 370)] } }
        Tip { PathPolyline { path: [Qt.point(398, 204), Qt.point(374, 208), Qt.point(388, 228)] } }
    }
    Repeater {
        model: [0, 1, 5, 2, 3]
        delegate: Rectangle {
            required property int modelData
            readonly property var node: diagram.nodes[modelData]
            width: 70 * diagram.factor; height: width; radius: width / 2
            x: node[0] * diagram.factor - width / 2
            y: node[1] * diagram.factor - height / 2
            color: diagram.current === modelData ? diagram.color : palette.window
            border { width: 1.5; color: diagram.color }
        }
    }
}
