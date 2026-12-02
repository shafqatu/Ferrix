.pragma library

// Colours for the pages' pictures: a page's own colour (its icon's, as on the
// canvas boards) finished for the theme. Light pages get a pale wash of it
// and a deep ink; the dark versions (Frosted Night…) a dark wash and a light
// ink; the classic themes flat, muted tones; Mono black and white (or white
// and black, inverted).

function mix(a, b, f) {
    a = Qt.color(a); b = Qt.color(b)
    return Qt.rgba(a.r + (b.r - a.r) * f, a.g + (b.g - a.g) * f, a.b + (b.b - a.b) * f, 1)
}
function alpha(a, x) { a = Qt.color(a); return Qt.rgba(a.r, a.g, a.b, x) }
function isDark(c) { return Qt.color(c.bg).hslLightness < 0.5 }

// {ink, mid, deep, soft, wash, line, border, washA, washB, washC}
function hue(h, t, c) {
    const bg = Qt.color(c.bg)
    if (c.mono) {
        const fg = Qt.color(c.text)
        return { ink: fg, mid: fg, deep: fg, soft: bg, wash: bg, line: fg, border: fg, washA: bg, washB: bg, washC: bg, mono: true }
    }
    if (t.style === "unix" || t.style === "gray") {
        const grey = t.style === "unix" ? "#8A8F9E" : "#808080"
        const wash = mix(h, bg, 0.86)
        return { ink: isDark(c) ? mix(h, "#FFFFFF", 0.45) : mix(h, "#1F2330", 0.45), mid: mix(h, grey, 0.35), deep: mix(h, "#1F2330", 0.5),
                 soft: mix(h, bg, 0.78), wash: wash, line: c.divider, border: t.style === "unix" ? "#5E6373" : "#888888",
                 washA: wash, washB: wash, washC: wash, mono: false }
    }
    if (isDark(c)) {
        return { ink: mix(h, "#FFFFFF", 0.4), mid: Qt.color(h), deep: mix(h, "#FFFFFF", 0.2), soft: mix(h, bg, 0.75), wash: mix(h, bg, 0.86),
                 line: mix(h, bg, 0.55), border: mix(h, bg, 0.6),
                 washA: mix(h, bg, 0.78), washB: mix(h, bg, 0.9), washC: mix(h, bg, 0.84), mono: false }
    }
    return { ink: mix(h, "#0F172A", 0.3), mid: Qt.color(h), deep: mix(h, "#0F172A", 0.4), soft: mix(h, "#FFFFFF", 0.85), wash: mix(h, "#FFFFFF", 0.93),
             line: mix(h, "#FFFFFF", 0.55), border: mix(h, "#FFFFFF", 0.72),
             washA: mix(h, "#FFFFFF", 0.82), washB: mix(h, "#FFFFFF", 0.94), washC: mix(h, "#FFFFFF", 0.88), mono: false }
}

// A deep card in the page's colour, with white text (Do Not Disturb's night
// sky, an update that's ready)
function deep(h, t, c) {
    if (c.mono) return { a: c.text, b: c.text, text: c.bg, muted: c.bg, chip: "transparent", chipBorder: c.bg, track: alpha(c.bg, 0.35), soft: alpha(c.bg, 0.15) }
    if (t.style === "unix") { const x = mix(h, "#2A2D38", 0.55); return { a: x, b: x, text: "#FFFFFF", muted: alpha("#FFFFFF", 0.85), chip: alpha("#FFFFFF", 0.16), chipBorder: alpha("#FFFFFF", 0.35), track: alpha("#FFFFFF", 0.22), soft: alpha("#FFFFFF", 0.12) } }
    if (t.style === "gray") { const y = mix(h, "#000000", 0.35); return { a: y, b: y, text: "#FFFFFF", muted: alpha("#FFFFFF", 0.85), chip: alpha("#FFFFFF", 0.16), chipBorder: alpha("#FFFFFF", 0.4), track: alpha("#FFFFFF", 0.22), soft: alpha("#FFFFFF", 0.12) } }
    return { a: mix(h, "#0F172A", 0.18), b: mix(h, "#0F172A", 0.55), text: "#FFFFFF", muted: alpha("#FFFFFF", 0.8),
             chip: alpha("#FFFFFF", 0.16), chipBorder: alpha("#FFFFFF", 0.22), track: alpha("#FFFFFF", 0.18), soft: alpha("#FFFFFF", 0.12) }
}
