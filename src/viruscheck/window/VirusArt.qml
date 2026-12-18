import QtQuick

// A picture drawn in units of its own (vw × vh), as large as fits.
Item {
    id: art
    property real vw: 100
    property real vh: 100
    readonly property real unit: Math.min(width / vw, height / vh)
    // Where a point of the picture is in this item
    function px(x) { return (width - vw * unit) / 2 + x * unit }
    function py(y) { return (height - vh * unit) / 2 + y * unit }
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
