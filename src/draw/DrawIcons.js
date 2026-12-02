.pragma library
// Line icons for the drawing tools, in a 24-unit box, from the screenshot
// editor's design.

var icons = {
    select: "M5 3l14 8-6 1.5L10 19z",
    crop: "M6 2v16h16 M2 6h16v16",
    arrow: "M5 19L19 5 M10 5h9v9",
    line: "M5 19L19 5",
    rect: "M4 6h16v12H4z",
    ellipse: "M12 6c4.4 0 8 2.7 8 6s-3.6 6-8 6-8-2.7-8-6 3.6-6 8-6z",
    triangle: "M12 4l9 16H3z",
    diamond: "M12 3l9 9-9 9-9-9z",
    pen: "M3 17c3 0 3-6 6-6s3 6 6 6 3-6 6-6",
    highlighter: "M9 15l-4 4h6l1-1 M8 12l6-8 6 6-8 6z",
    text: "M5 6V4h14v2 M12 4v16 M9 20h6",
    step: "M12 3a9 9 0 1 0 0 18 9 9 0 0 0 0-18z M10.5 9l2-1.5V16",
    blur: "M12 3s6 6.5 6 11a6 6 0 0 1-12 0c0-4.5 6-11 6-11z",
    pixelate: "M4 4h5v5H4z M15 4h5v5h-5z M9.5 9.5h5v5h-5z M4 15h5v5H4z M15 15h5v5h-5z",
    spotlight: "M12 2v3 M12 19v3 M2 12h3 M19 12h3 M12 8a4 4 0 1 0 0 8 4 4 0 0 0 0-8z",
    magnify: "M10.5 4a6.5 6.5 0 1 0 0 13 6.5 6.5 0 0 0 0-13z M15.5 15.5L21 21 M8 10.5h5 M10.5 8v5",
    pan: "M12 3v18 M3 12h18 M9 6l3-3 3 3 M9 18l3 3 3-3 M6 9l-3 3 3 3 M18 9l3 3-3 3",
    undo: "M9 14L4 9l5-5 M4 9h10a6 6 0 0 1 0 12h-3",
    redo: "M15 14l5-5-5-5 M20 9H10a6 6 0 0 0 0 12h3",
    normal: "M4 6h16v12H4z",
    sketchy: "M2.8 6.6c6-1 12.2-1.1 18.4-.2 M19.9 4.9c.7 4.6.6 9-.1 14 M21.2 17.4c-6.2.9-12.3.8-18.4 0 M4.4 19.2c-.8-4.6-.7-8.9.1-13.6 M7.5 15.5l3.8-5.2 M12 15.5l3.8-5.2",
    shapes: "M3 20c2-4 3.5-8 8-9 M13 4h7v7h-7z"
}

// The screenshot editor's tools, in the design's order; sep: a line above
var screenshotTools = [
    { id: "select", key: "V" },
    { id: "crop", key: "C" },
    { id: "arrow", key: "A", sep: true },
    { id: "line", key: "L" },
    { id: "rect", key: "R" },
    { id: "ellipse", key: "O" },
    { id: "pen", key: "P" },
    { id: "highlighter", key: "H" },
    { id: "text", key: "T" },
    { id: "step", key: "N" },
    { id: "blur", key: "B", sep: true },
    { id: "pixelate", key: "X" },
    { id: "spotlight", key: "S", sep: true },
    { id: "magnify", key: "M" }
]

// Marks colours from the design (they're the picture's colours, the same in
// every theme); the one-bit theme offers black and white only
var colours = [
    { name: "Red", hex: "#DC2626" }, { name: "Orange", hex: "#F59E0B" }, { name: "Yellow", hex: "#FACC15" },
    { name: "Green", hex: "#16A34A" }, { name: "Blue", hex: "#2563EB" }, { name: "Black", hex: "#0F172A" },
    { name: "White", hex: "#FFFFFF" }
]
var monoColours = [ { name: "Black", hex: "#000000" }, { name: "White", hex: "#FFFFFF" } ]

// Which tools take which settings
function fills(kind) { return kind === "rect" || kind === "ellipse" || kind === "triangle" || kind === "diamond" }
function styles(kind) { return fills(kind) || kind === "line" || kind === "arrow" }
function takesColour(kind) { return kind !== "blur" && kind !== "pixelate" && kind !== "spotlight" && kind !== "crop" }
