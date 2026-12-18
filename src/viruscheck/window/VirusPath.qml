import QtQuick
import QtQuick.Shapes

// One path of a picture, in the picture's own units (VirusArt).
Shape {
    id: shape
    property string d: ""
    property color fill: "transparent"
    property color stroke: "transparent"
    property real line: 0
    property var dash: []
    property bool flat: false           // its ends cut straight (a gate on the ground)
    preferredRendererType: Shape.CurveRenderer
    ShapePath {
        fillColor: shape.fill
        strokeColor: shape.line > 0 ? shape.stroke : "transparent"
        strokeWidth: shape.line > 0 ? shape.line : -1
        strokeStyle: shape.dash.length ? ShapePath.DashLine : ShapePath.SolidLine
        dashPattern: shape.dash.length ? shape.dash : [4, 2]
        capStyle: shape.flat ? ShapePath.FlatCap : ShapePath.RoundCap
        joinStyle: ShapePath.RoundJoin
        PathSvg { path: shape.d }
    }
}
