import QtQuick
import QtQuick.Shapes

// One path of a picture, in the picture's own units (ArtBox). `dash` is in
// those units too, as in the drawings.
Shape {
    id: shape
    property string d: ""
    property color fill: "transparent"
    property color stroke: "transparent"
    property real line: 0
    property var dash: []
    property bool flat: false           // its ends cut straight
    preferredRendererType: Shape.CurveRenderer
    ShapePath {
        fillColor: shape.fill
        strokeColor: shape.line > 0 ? shape.stroke : "transparent"
        strokeWidth: shape.line > 0 ? shape.line : -1
        strokeStyle: shape.dash.length ? ShapePath.DashLine : ShapePath.SolidLine
        dashPattern: shape.dash.length ? shape.dash.map((v) => v / Math.max(0.1, shape.line)) : [4, 2]
        capStyle: shape.flat ? ShapePath.FlatCap : ShapePath.RoundCap
        joinStyle: ShapePath.RoundJoin
        PathSvg { path: shape.d }
    }
}
