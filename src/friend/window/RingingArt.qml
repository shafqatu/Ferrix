import QtQuick

// A phone that rings and rings (192 × 108).
Item {
    readonly property var a: FriendLook.art
    readonly property color full: FriendLook.full(FriendLook.amber)
    ArtPath { d: "M72 12h48v84H72z"; fill: parent.full; stroke: parent.a.line; line: 2.4 }
    ArtPath { d: "M78 22h36v56H78z"; fill: parent.a.paper; stroke: parent.a.line; line: 2 }
    ArtPath { d: "M96 34a6 6 0 1 1 0 12a6 6 0 1 1 0-12z M84 62c2-9 22-9 24 0z"; fill: parent.full }
    ArtPath { d: "M91 87h10"; stroke: parent.a.paper; line: 3 }
    ArtPath { d: "M56 34c-8 12-8 28 0 40 M44 26c-13 18-13 38 0 56 M136 34c8 12 8 28 0 40 M148 26c13 18 13 38 0 56"; stroke: FriendLook.hue(FriendLook.amber).ink; line: 3.4 }
}
