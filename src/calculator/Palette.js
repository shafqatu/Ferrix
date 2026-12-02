.pragma library

// Colours for the worksheet's functions on the graph and beside their lines:
// the theme's accent first, then colours that stay apart from it. Mono draws
// them all in its ink and tells them apart by line style (solid, dashed, dotted).

function mix(a, b, amount) {
    function p(h) { return [1, 3, 5].map(i => parseInt(h.slice(i, i + 2), 16)) }
    const x = p(a), y = p(b)
    return "#" + x.map((v, i) => ("0" + Math.round(v + (y[i] - v) * amount).toString(16)).slice(-2)).join("")
}

function color(index, c, t) {
    if (index < 0) return "transparent"
    if (c.mono) return String(t.cText)        // black, or white in Mono's dark version
    const list = ["", "#C2410C", "#059669", "#7C3AED", "#DB2777", "#0891B2"]
    const i = index % list.length
    if (i === 0) return String(c.accent)
    // The classic themes are greyer
    return t.style === "unix" || t.style === "gray" ? mix(list[i], "#808080", 0.25) : list[i]
}

// 0 solid, 1 dashed, 2 dotted
function dash(index) { return index < 0 ? 0 : index % 3 }
