import QtQuick
import QtQuick.Shapes

// A small line of the last values (processor use, newest on the right),
// optionally filled below.
Item {
    id: spark
    property var values: []
    property real ceiling: 0          // the value at the top; 0: the largest seen, at least 1
    property color color: "#4F46E5"
    property color fill: "transparent"
    property real lineWidth: 1.6
    readonly property real peak: ceiling > 0 ? ceiling : Math.max(1, ...values.map(v => Number(v) || 0))
    readonly property var points: {
        const n = values.length
        if (n < 2) return [Qt.point(0, height - 1), Qt.point(width, height - 1)]
        const out = []
        for (let i = 0; i < n; ++i) {
            const v = Math.max(0, Math.min(peak, Number(values[i]) || 0))
            out.push(Qt.point(i * width / (n - 1), height - 1 - v / peak * (height - 2)))
        }
        return out
    }
    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: "transparent"
            fillColor: spark.fill
            startX: 0; startY: spark.height
            PathPolyline { path: spark.points }
            PathLine { x: spark.width; y: spark.height }
            PathLine { x: 0; y: spark.height }
        }
        ShapePath {
            strokeColor: spark.color
            strokeWidth: spark.lineWidth
            fillColor: "transparent"
            joinStyle: ShapePath.RoundJoin
            capStyle: ShapePath.RoundCap
            PathPolyline { path: spark.points }
        }
    }
}
