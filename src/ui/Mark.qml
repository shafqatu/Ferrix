import QtQuick
import QtQuick.Window

// The Ferrix mark. finish "blueSteel" (or metal: true) and "steelGold" are the
// metal renderings for large sizes; otherwise the flat solid vault door in
// ink/accent, drawn to the size given.
Item {
    id: mark
    property int size: 24
    property bool metal: false
    property string finish: metal ? "blueSteel" : "flat"
    readonly property bool metallic: finish !== "flat"
    property color ink: "#0F172A"
    property color accent: "#2563EB"
    width: size; height: size

    Image {
        visible: mark.metallic
        anchors.fill: parent
        source: !mark.metallic ? "" : (mark.finish === "steelGold" ? "file:///usr/share/ferrix/ferrix-mark-steelgold.svg"
                                                                   : "file:///usr/share/ferrix/ferrix-mark-metal.svg")
        sourceSize: Qt.size(mark.size * Math.max(2, Screen.devicePixelRatio), mark.size * Math.max(2, Screen.devicePixelRatio))
        smooth: true
    }

    Canvas {
        id: flat
        visible: !mark.metallic
        anchors.fill: parent
        onPaint: {
            const ctx = getContext("2d")
            const s = width / 100
            ctx.reset()
            ctx.clearRect(0, 0, width, height)
            ctx.scale(s, s)
            const k = width < 26 ? 1.55 : (width < 50 ? 1.2 : 1)
            // Frame
            ctx.lineWidth = 9 * k
            ctx.strokeStyle = mark.ink
            ctx.beginPath(); ctx.arc(50, 50, 41, 0, Math.PI * 2); ctx.stroke()
            // Six bolts around the frame (only when there is room)
            if (width >= 40) {
                ctx.fillStyle = mark.ink
                for (let i = 0; i < 6; i++) {
                    const a = (-90 + i * 60) * Math.PI / 180
                    ctx.beginPath(); ctx.arc(50 + 31 * Math.cos(a), 50 + 31 * Math.sin(a), 3.2, 0, Math.PI * 2); ctx.fill()
                }
            }
            // Door, with the handle cut out of it
            ctx.fillStyle = mark.accent
            ctx.beginPath(); ctx.arc(50, 50, 25, 0, Math.PI * 2); ctx.fill()
            ctx.globalCompositeOperation = "destination-out"
            ctx.lineCap = "round"
            ctx.lineWidth = 5 * k
            ctx.strokeStyle = "#000"
            ctx.fillStyle = "#000"
            for (const deg of [-90, 30, 150]) {
                const a = deg * Math.PI / 180
                ctx.beginPath(); ctx.moveTo(50 + 5 * Math.cos(a), 50 + 5 * Math.sin(a)); ctx.lineTo(50 + 15 * Math.cos(a), 50 + 15 * Math.sin(a)); ctx.stroke()
                ctx.beginPath(); ctx.arc(50 + 17 * Math.cos(a), 50 + 17 * Math.sin(a), 4, 0, Math.PI * 2); ctx.fill()
            }
            ctx.beginPath(); ctx.arc(50, 50, 4.5, 0, Math.PI * 2); ctx.fill()
            ctx.globalCompositeOperation = "source-over"
        }
        Connections { target: mark; function onInkChanged() { flat.requestPaint() } function onAccentChanged() { flat.requestPaint() } }
        onWidthChanged: requestPaint()
    }
}
