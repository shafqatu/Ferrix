import QtQuick
import "inkmark.js" as Ink

// A mark from the professor's pen around a real thing on the screen (the tour,
// "Show me on my screen", Help's pictures): ink with a pale edge, so it shows
// on any wallpaper; black on white in Mono. It's drawn once, in two thirds of a
// second, then keeps still; with Reduce motion it's there at once. It takes no
// clicks: what's under it works as always.
//
//   InkMark { target: Qt.rect(x, y, w, h) }      in its parent's coordinates
//
// The item is only as big as the mark, so little is repainted.
Canvas {
    id: mark
    property rect target: Qt.rect(0, 0, 0, 0)
    property string kind: "ring"                 // ring, line, arrow
    property real roomW: parent ? parent.width : 0
    property real roomH: parent ? parent.height : 0
    property real size: 1                        // thinner in the small pictures
    property bool still: Theme.reduceMotion      // there at once
    property string description: ""              // for screen readers
    readonly property bool shown: target.width > 0 && target.height > 0 && roomW > 0
    readonly property var lines: shown ? Ink.strokes(kind, target.x, target.y, target.width, target.height, roomW, roomH) : []
    readonly property var room: shown ? Ink.box(lines) : ({ x: 0, y: 0, w: 1, h: 1 })
    readonly property real ink: Ink.length(lines)
    readonly property bool pen: Theme.t.style === "mono"
    property real drawn: 1
    enabled: false
    visible: shown
    x: room.x; y: room.y; width: room.w; height: room.h
    Accessible.role: Accessible.Graphic
    Accessible.name: description
    Accessible.ignored: description === ""

    function draw() {
        if (still) { drawing.stop(); drawn = 1; return }
        drawn = 0
        drawing.restart()
    }
    NumberAnimation { id: drawing; target: mark; property: "drawn"; from: 0; to: 1; duration: 680; easing.type: Easing.InOutQuad }
    onShownChanged: if (shown) draw()
    Component.onCompleted: if (shown) draw()
    onDrawnChanged: requestPaint()
    onLinesChanged: requestPaint()
    onPenChanged: requestPaint()
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()
    onPaint: {
        const x = getContext("2d")
        x.reset()
        if (!shown) return
        const parts = Ink.upTo(lines, ink * drawn, room.x, room.y)
        x.lineCap = "round"; x.lineJoin = "round"
        for (const pass of [[pen ? Theme.t.popSolid : "#FFFFFF", 8.5], [pen ? Theme.t.text : "#1C4FD6", 3.8]]) {
            x.strokeStyle = pass[0]
            x.lineWidth = pass[1] * size
            for (const s of parts) {
                x.beginPath()
                x.moveTo(s[0][0], s[0][1])
                for (let i = 1; i < s.length; ++i) x.lineTo(s[i][0], s[i][1])
                x.stroke()
            }
        }
    }
}
