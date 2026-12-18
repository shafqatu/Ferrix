import QtQuick

// The upper part of a card, in another colour: round at the top, straight at
// the bottom. A whole round rectangle, cut off below: one with two round
// corners of its own punches holes in the window there (Qt 6.8 on OpenGL).
Item {
    id: part
    property alias color: whole.color
    property real radius: 0
    property bool onlyStart: false      // straight at its other upper corner too
    clip: true
    Rectangle { id: whole; width: part.width + (part.onlyStart ? part.radius : 0); height: part.height + part.radius; radius: part.radius }
}
