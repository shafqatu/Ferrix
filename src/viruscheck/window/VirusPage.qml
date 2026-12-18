import QtQuick

// A file as a page with a coloured foot, 48 × 66 units.
Item {
    id: page
    property color foot: VirusLook.art.f[0]
    property real size: 1
    readonly property var art: VirusLook.art
    scale: size
    transformOrigin: Item.TopLeft
    VirusPath { d: "M0 0h34l14 14v52H0z"; fill: page.art.paper; stroke: page.art.line; line: 2.2 / page.size }
    VirusPath { d: "M34 0v14h14"; stroke: page.art.line; line: 2.2 / page.size }
    VirusPath { d: "M0 44h48v22H0z"; fill: page.foot; stroke: page.art.line; line: 2.2 / page.size }
    VirusPath { d: "M9 24h24 M9 33h30"; stroke: page.art.line; line: 2.6 / page.size; opacity: 0.5 }
}
