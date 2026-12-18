import QtQuick

// A picture drawn in units of its own (vw × vh), as large as fits.
Item {
    id: art
    property real vw: 192
    property real vh: 108
    property bool low: false            // standing on the bottom of its room
    readonly property real unit: Math.max(0.01, Math.min(width / vw, height / vh))
    // Where a point of the picture is in this item
    function px(x) { return (width - vw * unit) / 2 + x * unit }
    function py(y) { return (height - vh * unit) / (low ? 1 : 2) + y * unit }
    default property alias content: inner.data
    Accessible.ignored: true
    Item {
        id: inner
        width: art.vw; height: art.vh
        x: art.px(0); y: art.py(0)
        scale: art.unit
        transformOrigin: Item.TopLeft
    }
}
