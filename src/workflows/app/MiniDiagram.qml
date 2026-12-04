import QtQuick

// A workflow's diagram, small: its boxes where they are, joined up
Canvas {
    id: mini
    property var mini: ({})
    property string hue: "#0F766E"
    width: 206; height: 52
    onMiniChanged: requestPaint()
    onHueChanged: requestPaint()
    Connections { target: Tokens; function onStyleChanged() { mini.requestPaint() } function onDarkChanged() { mini.requestPaint() } }
    onPaint: {
        const g = getContext("2d")
        g.reset()
        const line = Tokens.miniLine(hue)
        g.strokeStyle = line
        g.lineWidth = 1.6
        for (const l of (mini.mini.lines || [])) {
            const dx = Math.max(8, (l.x2 - l.x1) / 2)
            g.beginPath()
            g.moveTo(l.x1, l.y1)
            g.bezierCurveTo(l.x1 + dx, l.y1, l.x2 - dx, l.y2, l.x2, l.y2)
            g.stroke()
        }
        const r = Tokens.square ? 0 : 4
        for (const b of (mini.mini.boxes || [])) {
            g.beginPath()
            if (g.roundedRect) g.roundedRect(b.x, b.y, b.w, b.h, r, r); else g.rect(b.x, b.y, b.w, b.h)
            g.fillStyle = b.start ? (Tokens.mono ? Tokens.ink : line) : b.hazard ? (Tokens.mono ? Tokens.ink : "#1F2937") : Tokens.node
            g.fill()
            g.lineWidth = b.hazard ? 2 : 1.5
            g.strokeStyle = b.hazard ? Tokens.stripeA : line
            g.stroke()
        }
    }
}
