import QtQuick
import QtQuick.Shapes

// The assistant's sign: a four-pointed sparkle with a small one beside it
// (the boards' sparkle), drawn as a line or filled.
Item {
    id: icon
    property color color: "black"
    property bool filled: false
    property bool small: true            // the little sparkle at the bottom right
    property real lineWidth: 1.9         // in the 24-unit box
    property int size: 16
    implicitWidth: size
    implicitHeight: size

    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: icon.color
            strokeWidth: icon.lineWidth * icon.size / 24
            fillColor: icon.filled ? icon.color : "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            scale: Qt.size(icon.size / 24, icon.size / 24)
            PathSvg { path: "M12 3l1.8 5.2L19 10l-5.2 1.8L12 17l-1.8-5.2L5 10l5.2-1.8z" + (icon.small ? " M19 16l.8 2.2L22 19l-2.2.8L19 22l-.8-2.2L16 19l2.2-.8z" : "") }
        }
    }
}
