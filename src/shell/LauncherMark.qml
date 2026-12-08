import QtQuick
import Ferrix.Ui

// The start button's icon: the Ferrix door as a small accent tile with the
// vault handle in white (option A of the start button designs, 8 Dec 2026).
// It draws its own hover and pressed looks, so its BarButton is quiet:
// lighter on hover, darker (or sunken, in the classic themes) while held.
// The handle turns a third of a turn as the launcher opens; it has three
// knobs, so it ends looking as it started. While a package is dragged over
// the button the handle becomes a down arrow: the drop installs it.
// Mono is drawn pixel by pixel, without smoothing, and doesn't turn.
Item {
    id: mark
    property int size: 18
    property bool hovered: false
    property bool held: false          // pressed look: the launcher is open, or a package is over it
    property bool open: false          // turns the handle when it becomes true
    property bool dropping: false
    property var tOverride: null       // previews: draw with these theme tokens instead of the current theme's
    readonly property var t: tOverride || Theme.t
    readonly property string style: t.style
    readonly property bool mono: style === "mono"
    width: size; height: size

    readonly property bool glassy: style === "frosted" || style === "glass" || style === "gel"
    // The tile's colour. A light accent (the night themes, a pale Frosted
    // accent) is made deeper so the white handle keeps its contrast: at the
    // same hue and saturation in the glassy themes (darkening alone turns it
    // grey), plainly darker in the classic ones.
    readonly property color fill: {
        const a = Qt.color(t.accent)
        if (a.hslLightness <= 0.6) return a
        return glassy ? Qt.hsla(Math.max(0, a.hslHue), a.hslSaturation, 0.46, 1) : Qt.darker(a, 1.45)
    }
    function mix(a, b, f) { return Qt.rgba(a.r + (b.r - a.r) * f, a.g + (b.g - a.g) * f, a.b + (b.b - a.b) * f, 1) }
    // Top and bottom of the glassy tiles: Glass and Gel use their primary
    // button's gradient (Gel's from a little way down, as its pale top would
    // hide the handle), Frosted (which takes any accent) one made from it
    readonly property var grad: style === "gel" && t.pBg !== t.pBg2 ? [mix(Qt.color(t.pBg), Qt.color(t.pBg2), 0.4), Qt.color(t.pBg2)]
                                : style === "glass" && t.pBg !== t.pBg2 ? [Qt.color(t.pBg), Qt.color(t.pBg2)]
                                : [Qt.lighter(fill, 1.2), Qt.darker(fill, t.dark ? 1.6 : 1.2)]

    // The handle (or the arrow), in 18-unit space: strokes [x1, y1, x2, y2, width],
    // dots [x, y, r] and holes [x, y, r] (the hub's hole shows the tile)
    readonly property real hubX: 9
    readonly property real hubY: 9.9
    function geometry(arrow) {
        if (arrow)
            return { segs: [[9, 4, 9, 11.6, 1.8], [5.6, 8.3, 9, 11.7, 1.8], [12.4, 8.3, 9, 11.7, 1.8], [5.2, 14.3, 12.8, 14.3, 1.6]],
                     dots: [], holes: [] }
        const segs = [], dots = []
        for (const deg of [-90, 30, 150]) {
            const a = deg * Math.PI / 180, x = hubX + 5.2 * Math.cos(a), y = hubY + 5.2 * Math.sin(a)
            segs.push([hubX, hubY, x, y, 1.7])
            dots.push([x, y, 1.75])
        }
        dots.push([hubX, hubY, 2.1])
        return { segs: segs, dots: dots, holes: [[hubX, hubY, 0.8]] }
    }
    function inside(g, x, y) {
        for (const h of g.holes) if (Math.hypot(x - h[0], y - h[1]) <= h[2]) return false
        for (const d of g.dots) if (Math.hypot(x - d[0], y - d[1]) <= d[2]) return true
        for (const s of g.segs) {
            const dx = s[2] - s[0], dy = s[3] - s[1]
            const u = Math.max(0, Math.min(1, ((x - s[0]) * dx + (y - s[1]) * dy) / (dx * dx + dy * dy)))
            if (Math.hypot(x - s[0] - u * dx, y - s[1] - u * dy) <= s[4] / 2) return true
        }
        return false
    }
    function drawShape(ctx, g, col) {
        ctx.strokeStyle = col; ctx.fillStyle = col; ctx.lineCap = "round"
        for (const s of g.segs) { ctx.lineWidth = s[4]; ctx.beginPath(); ctx.moveTo(s[0], s[1]); ctx.lineTo(s[2], s[3]); ctx.stroke() }
        for (const d of g.dots) { ctx.beginPath(); ctx.arc(d[0], d[1], d[2], 0, 2 * Math.PI); ctx.fill() }
    }

    // The tile (and, in Mono, the whole icon)
    Canvas {
        id: tile
        anchors.fill: parent
        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            ctx.clearRect(0, 0, width, height)
            const n = Math.round(width), k = width / 18, st = mark.style
            if (mark.mono) {
                // Pixel by pixel: a black tile with the corners cut and a white
                // handle; hovered or held, a white tile with a black edge and handle
                const g = mark.geometry(mark.dropping), inv = mark.hovered || mark.held
                const dark = mark.t.barText, light = mark.t.barSolid
                for (let py = 0; py < n; py++) {
                    for (let px = 0; px < n; px++) {
                        const edgeX = px === 0 || px === n - 1, edgeY = py === 0 || py === n - 1
                        if (edgeX && edgeY) continue
                        const on = mark.inside(g, (px + 0.5) / k, (py + 0.5) / k)
                        ctx.fillStyle = inv ? (on || edgeX || edgeY ? dark : light) : (on ? light : dark)
                        ctx.fillRect(px, py, 1, 1)
                    }
                }
                return
            }
            const f = mark.held ? Qt.darker(mark.fill, 1.18) : mark.hovered ? Qt.lighter(mark.fill, 1.12) : mark.fill
            if (st === "unix") {
                // Motif: a square bevel, raised, sunken while held
                const lt = Qt.lighter(mark.fill, 1.45), dk = Qt.darker(mark.fill, 2.0)
                ctx.fillStyle = mark.held ? dk : lt
                ctx.fillRect(0, 0, n, n)
                ctx.fillStyle = mark.held ? lt : dk
                ctx.beginPath(); ctx.moveTo(n, 0); ctx.lineTo(n, n); ctx.lineTo(0, n); ctx.lineTo(1, n - 1)
                ctx.lineTo(n - 1, n - 1); ctx.lineTo(n - 1, 1); ctx.closePath(); ctx.fill()
                ctx.fillStyle = f
                ctx.fillRect(1, 1, n - 2, n - 2)
                return
            }
            if (st === "gray") {
                // Platinum: a black outline, a light inner edge top and left (dark while held)
                ctx.beginPath(); ctx.roundedRect(0.5, 0.5, n - 1, n - 1, 2.5, 2.5)
                ctx.fillStyle = f; ctx.fill()
                ctx.lineWidth = 1; ctx.strokeStyle = "#000000"; ctx.stroke()
                ctx.strokeStyle = mark.held ? Qt.darker(mark.fill, 1.6) : Qt.lighter(mark.fill, 1.4)
                ctx.beginPath(); ctx.moveTo(1.5, n - 3); ctx.lineTo(1.5, 3); ctx.quadraticCurveTo(1.5, 1.5, 3, 1.5); ctx.lineTo(n - 3, 1.5); ctx.stroke()
                return
            }
            // Frosted, Glass, Gel: a rounded tile with a gradient, an edge and a highlight
            ctx.scale(k, k)
            const r = st === "gel" ? 5 : 4.5
            const g = ctx.createLinearGradient(0, 0, 0, 18)
            g.addColorStop(0, mark.grad[0])
            g.addColorStop(1, mark.grad[1])
            ctx.beginPath(); ctx.roundedRect(0.5, 0.5, 17, 17, r, r)
            ctx.fillStyle = g; ctx.fill()
            if (mark.hovered || mark.held) {
                ctx.fillStyle = mark.held ? Qt.rgba(0, 0, 0, 0.18) : Qt.rgba(1, 1, 1, 0.16)
                ctx.fill()
            }
            ctx.lineWidth = st === "gel" ? 0.9 : (mark.t.dark ? 0.8 : 0.7)
            ctx.strokeStyle = st === "gel" ? mark.t.pBorder : (mark.t.dark ? Qt.rgba(1, 1, 1, 0.42) : Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.22))
            ctx.stroke()
            if (st === "gel") {
                // The gel gloss across the top half
                const gl = ctx.createLinearGradient(0, 1.6, 0, 7.2)
                gl.addColorStop(0, Qt.rgba(1, 1, 1, mark.held ? 0.4 : 0.7)); gl.addColorStop(1, Qt.rgba(1, 1, 1, 0.1))
                ctx.fillStyle = gl
                ctx.beginPath(); ctx.moveTo(2, 7.2); ctx.bezierCurveTo(2, 3.2, 3.6, 1.6, 9, 1.6)
                ctx.bezierCurveTo(14.4, 1.6, 16, 3.2, 16, 7.2); ctx.bezierCurveTo(13.5, 6.2, 11.5, 5.9, 9, 5.9)
                ctx.bezierCurveTo(6.5, 5.9, 4.5, 6.2, 2, 7.2); ctx.closePath(); ctx.fill()
            } else if (!mark.held) {
                // A light inner edge that fades out by the middle
                const hl = ctx.createLinearGradient(0, 0, 0, 9)
                hl.addColorStop(0, Qt.rgba(1, 1, 1, mark.t.dark ? 0.6 : 0.55)); hl.addColorStop(1, Qt.rgba(1, 1, 1, 0))
                ctx.lineWidth = 0.7; ctx.strokeStyle = hl
                ctx.beginPath(); ctx.roundedRect(1.2, 1.2, 15.6, 15.6, r - 0.7, r - 0.7); ctx.stroke()
            }
        }
    }

    // The handle, on its own so it can turn about its hub
    Canvas {
        id: handle
        anchors.fill: parent
        visible: !mark.mono
        transform: Rotation { id: turn; origin.x: mark.hubX * mark.width / 18; origin.y: mark.hubY * mark.width / 18 }
        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            ctx.clearRect(0, 0, width, height)
            if (mark.mono) return
            ctx.scale(width / 18, height / 18)
            const g = mark.geometry(mark.dropping)
            if (mark.style === "gel") {
                // Gel's handle sits a little proud of the gloss: a soft shadow under it
                ctx.save(); ctx.translate(0, 0.55); mark.drawShape(ctx, g, Qt.rgba(11 / 255, 42 / 255, 107 / 255, 0.45)); ctx.restore()
            }
            mark.drawShape(ctx, g, "#FFFFFF")
            ctx.globalCompositeOperation = "destination-out"
            ctx.fillStyle = "#000000"
            for (const h of g.holes) { ctx.beginPath(); ctx.arc(h[0], h[1], h[2], 0, 2 * Math.PI); ctx.fill() }
            ctx.globalCompositeOperation = "source-over"
        }
    }

    // A third of a turn with a little overshoot, then back to 0 (the same
    // picture, drawn without resampling)
    SequentialAnimation {
        id: spin
        NumberAnimation { target: turn; property: "angle"; from: 0; to: 120; duration: 380; easing.type: Easing.OutBack; easing.overshoot: 1.4 }
        ScriptAction { script: turn.angle = 0 }
    }
    onOpenChanged: if (open && !mono && !Theme.reduceMotion && !dropping) spin.restart()

    onTChanged: { tile.requestPaint(); handle.requestPaint() }
    onHoveredChanged: tile.requestPaint()
    onHeldChanged: tile.requestPaint()
    onDroppingChanged: { tile.requestPaint(); handle.requestPaint() }
    onSizeChanged: { tile.requestPaint(); handle.requestPaint() }
}
