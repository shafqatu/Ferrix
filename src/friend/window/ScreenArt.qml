import QtQuick

// A window on a screen, and what the friend may do with it: look, point, or
// use it too (192 × 108).
Item {
    id: pic
    property string may: "see"
    readonly property var a: FriendLook.art
    ArtPath { d: "M16 8h160v92H16z"; fill: pic.a.paper; stroke: pic.a.line; line: 2.4 }
    ArtPath { d: "M16 8h160v9H16z"; fill: pic.a.mark }
    ArtPath { d: "M38 28h88v58H38z"; fill: pic.a.pane; stroke: pic.a.mark; line: 1.8 }
    ArtPath { d: "M48 42h44 M48 54h60 M48 66h34"; stroke: pic.a.mark; line: 3; opacity: 0.55 }
    Item {
        visible: pic.may === "see"
        ArtPath { d: "M122 78s8-15 22-15 22 15 22 15-8 15-22 15-22-15-22-15z"; fill: pic.a.sam; stroke: pic.a.mark; line: 2 }
        ArtPath { d: "M137.5 78a6.5 6.5 0 1 0 13 0a6.5 6.5 0 1 0 -13 0z"; fill: pic.a.paper; stroke: pic.a.mark; line: 2 }
    }
    component Pointer: ArtPath { d: "M3 2v25l6.5-6 4.6 10.6 4.8-2.2-4.6-10.4H23z"; fill: pic.a.sam; stroke: pic.a.mark; line: 2 }
    Item {
        visible: pic.may === "point"
        ArtPath { d: "M40 54a38 11 0 1 0 76 0a38 11 0 1 0 -76 0z"; stroke: pic.a.sam; line: 4 }
        Pointer { x: 116; y: 56 }
    }
    Item {
        visible: pic.may === "use"
        Pointer { x: 100; y: 34 }
        ArtPath { d: "M110 74h60v26h-60z"; fill: pic.a.sam; stroke: pic.a.mark; line: 2 }
        ArtPath { d: "M118 82h.1 M128 82h.1 M138 82h.1 M148 82h.1 M158 82h.1 M124 92h32"; stroke: pic.a.paper; line: 4.4 }
    }
}
