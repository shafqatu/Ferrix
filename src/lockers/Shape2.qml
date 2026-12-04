import QtQuick
import QtQuick.Shapes

// A filled icon from an SVG path in a 24-unit box (play, stop).
Item {
    id: icon
    property string path: ""
    property color color: "black"
    property int size: 14
    implicitWidth: size
    implicitHeight: size
    width: size; height: size
    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: "transparent"
            fillColor: icon.color
            scale: Qt.size(icon.size / 24, icon.size / 24)
            PathSvg { path: icon.path }
        }
    }
}
