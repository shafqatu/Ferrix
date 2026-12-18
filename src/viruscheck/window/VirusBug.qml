import QtQuick

// The little beetle that stands for a known virus, around (cx, cy).
Item {
    id: bug
    property real cx: 0
    property real cy: 0
    property real size: 1
    readonly property var art: VirusLook.art
    x: cx; y: cy
    scale: size
    VirusPath { d: "M-17 -6l-10 -7 M-18 4h-12 M-16 13l-10 8 M17 -6l10 -7 M18 4h12 M16 13l10 8 M-6 -18l-5 -9 M6 -18l5 -9"; stroke: bug.art.line; line: 3.4 }
    VirusPath { d: "M-17 3a17 20 0 1 0 34 0a17 20 0 1 0 -34 0z"; fill: bug.art.red; stroke: bug.art.line; line: 2.6 }
    VirusPath { d: "M-13 -9a14 12 0 0 1 26 0z"; fill: bug.art.line }
    VirusPath { d: "M0 -8v30"; stroke: bug.art.line; line: 2.6 }
}
