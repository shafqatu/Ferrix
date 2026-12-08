import QtQuick
import QtQuick.Shapes

// The little pictures printed on a Mac keyboard's keys (Keyboard & Mouse ›
// Mac keyboard): the top row's brightness, overview, search, microphone,
// Do Not Disturb, media and sound, and fn's globe. Drawn, not taken from a
// font, so they look the same in every theme (Mono's too). 24-unit box.
Item {
    id: g
    property string kind: ""
    property color color: "black"
    property real size: 16
    property real lineWidth: 2          // in the 24-unit box
    implicitWidth: size
    implicitHeight: size

    // f: filled, s: stroked
    readonly property var paths: ({
        dim: { s: "M15 12a3 3 0 1 1-6 0a3 3 0 1 1 6 0M12 5v1.5M12 17.5V19M5 12h1.5M17.5 12H19M7.05 7.05l1.06 1.06M15.89 15.89l1.06 1.06M7.05 16.95l1.06-1.06M15.89 8.11l1.06-1.06" },
        bright: { f: "M15.6 12a3.6 3.6 0 1 1-7.2 0a3.6 3.6 0 1 1 7.2 0", s: "M12 2v2.5M12 19.5V22M2 12h2.5M19.5 12H22M4.93 4.93l1.77 1.77M17.3 17.3l1.77 1.77M4.93 19.07l1.77-1.77M17.3 6.7l1.77-1.77" },
        overview: { s: "M3 5h7v6H3zM14 5h7v6h-7zM3 14h18v5H3z" },
        search: { s: "M16.5 10.5a6 6 0 1 1-12 0a6 6 0 1 1 12 0M15 15l5.5 5.5" },
        mic: { s: "M9 6a3 3 0 0 1 6 0v5a3 3 0 0 1-6 0zM5.5 11a6.5 6.5 0 0 0 13 0M12 17.5V21M8.5 21h7" },
        moon: { f: "M12 3a6 6 0 0 0 9 9a9 9 0 1 1-9-9z" },
        prev: { f: "M11 6v12L3 12zM20 6v12l-8-6z" },
        play: { f: "M3 6v12l8-6zM14 6h2.6v12H14zM18.4 6H21v12h-2.6z" },
        next: { f: "M4 6v12l8-6zM13 6v12l8-6z" },
        mute: { f: "M3 9h4l5-4v14l-5-4H3z" },
        voldown: { f: "M3 9h4l5-4v14l-5-4H3z", s: "M15.5 9.5a3.5 3.5 0 0 1 0 5" },
        volup: { f: "M2 9h4l5-4v14l-5-4H2z", s: "M14.5 9.5a3.5 3.5 0 0 1 0 5M17.5 6.5a7.5 7.5 0 0 1 0 11" },
        globe: { s: "M21 12a9 9 0 1 1-18 0a9 9 0 1 1 18 0M3 12h18M12 3c2.5 2.6 3.8 5.6 3.8 9s-1.3 6.4-3.8 9c-2.5-2.6-3.8-5.6-3.8-9s1.3-6.4 3.8-9z" }
    })
    readonly property var p: paths[kind] || ({})

    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: "transparent"
            fillColor: g.color
            scale: Qt.size(g.size / 24, g.size / 24)
            PathSvg { path: g.p.f || "" }
        }
        ShapePath {
            strokeColor: g.color
            strokeWidth: g.lineWidth * g.size / 24
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            scale: Qt.size(g.size / 24, g.size / 24)
            PathSvg { path: g.p.s || "" }
        }
    }
}
