import QtQuick

// Run a command's warning: amber and dark stripes (black and white in Mono)
Canvas {
    id: s
    property color a: Tokens.stripeA
    property color b: Tokens.stripeB
    onAChanged: requestPaint()
    onWidthChanged: requestPaint()
    onPaint: {
        const g = getContext("2d")
        g.reset()
        g.fillStyle = b
        g.fillRect(0, 0, width, height)
        g.fillStyle = a
        for (let x = -height; x < width + height; x += 12) {
            g.beginPath()
            g.moveTo(x, height); g.lineTo(x + 6, height); g.lineTo(x + 6 + height, 0); g.lineTo(x + height, 0)
            g.closePath(); g.fill()
        }
    }
}
