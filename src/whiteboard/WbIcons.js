.pragma library
// The Whiteboard's line icons (24-unit box) and lists, from the design
// (canvas boards Whiteboard and WhiteboardMore).

var tools = [
    { id: "select", name: "Select", key: "V", path: "M5 3.5l5.6 16.2 2.3-6.9 6.9-2.3z" },
    { id: "hand", name: "Hand", key: "H", path: "M8 13V5.5a1.5 1.5 0 0 1 3 0V12 M11 11V4.5a1.5 1.5 0 0 1 3 0V12 M14 11.5V6a1.5 1.5 0 0 1 3 0v8a6 6 0 0 1-6 6h-1a6 6 0 0 1-5-2.7L3.6 14a1.5 1.5 0 0 1 2.4-1.8L8 15" },
    { id: "pen", name: "Pen", key: "P", path: "M3 21l1.5-5L16 4.5l3.5 3.5L8 19.5z M13.5 7l3.5 3.5", sep: true },
    { id: "highlighter", name: "Highlighter", key: "", minor: true, path: "M9 15l-4 4h6l1-1 M8 12l6-8 6 6-8 6z" },
    { id: "eraser", name: "Eraser", key: "E", path: "M4 20h16 M7 16l9-11 4 4-8 7H7z" },
    { id: "line", name: "Line", key: "L", path: "M5 19L19 5", sep: true },
    { id: "arrow", name: "Arrow", key: "A", path: "M5 19L19 5 M10 5h9v9" },
    { id: "rect", name: "Rectangle", key: "R", path: "M6 5h12a2 2 0 0 1 2 2v10a2 2 0 0 1-2 2H6a2 2 0 0 1-2-2V7a2 2 0 0 1 2-2z" },
    { id: "ellipse", name: "Ellipse", key: "O", path: "M12 4a8 8 0 1 1 0 16 8 8 0 0 1 0-16z" },
    { id: "text", name: "Text", key: "T", path: "M5 7V4.5h14V7 M12 4.5v15 M9 19.5h6", sep: true },
    { id: "sticky", name: "Sticky note", key: "N", path: "M4 4h16v11l-5 5H4z M15 20v-5h5" },
    { id: "shapes", name: "Shapes", key: "S", path: "M4 4h7v7H4z M17.5 4a3.5 3.5 0 1 1 0 7 3.5 3.5 0 0 1 0-7z M4 20l3.5-6 3.5 6z M14 14h7v7h-7z", sep: true },
    { id: "picture", name: "Picture", key: "", minor: true, path: "M3 5h18v14H3z M3 16l5-5 4 4 3-3 6 6 M15.5 9.5h.01" },
    { id: "frame", name: "Frame", key: "F", minor: true, path: "M7 3v18 M17 3v18 M3 7h18 M3 17h18" },
    { id: "mermaid", name: "Mermaid", key: "M", path: "M4 5h7 M4 9h5 M4 13h7 M4 17h4 M15 4h5v4h-5z M15 16h5v4h-5z M17.5 8v8" }
]

var icons = {
    detect: "M4 20L15 9 M14 6l4 4 M7.5 3v3 M6 4.5h3 M18.5 13v3 M17 14.5h3 M12.5 2.5v2 M11.5 3.5h2",
    present: "M3 4h18v12H3z M12 16v4 M8 20h8 M10 7.5v5l4.2-2.5z",
    share: "M18 2.8a2.7 2.7 0 1 1 0 5.4 2.7 2.7 0 0 1 0-5.4z M6 9.3a2.7 2.7 0 1 1 0 5.4 2.7 2.7 0 0 1 0-5.4z M18 15.8a2.7 2.7 0 1 1 0 5.4 2.7 2.7 0 0 1 0-5.4z M8.4 13.3l7.2 4.1 M15.6 6.6l-7.2 4.1",
    leave: "M10 4H5v16h5 M14.5 8l4 4-4 4 M18.5 12H9",
    rotate: "M20 11a8 8 0 1 0-2.3 5.7 M20 4v7h-7",
    flipH: "M12 3v18 M9 7L4 17h5z M15 7l5 10h-5z",
    flipV: "M3 12h18 M7 9L17 4v5z M7 15l10 5v-5z",
    chevronRight: "M9 6l6 6-6 6",
    bot: "M12 3v3 M6 7h12a2 2 0 0 1 2 2v7a2 2 0 0 1-2 2H6a2 2 0 0 1-2-2V9a2 2 0 0 1 2-2z M9 12h.01 M15 12h.01 M9.5 15.5h5 M2 11v3 M22 11v3",
    undo: "M9 14L4 9l5-5 M4 9h10a6 6 0 0 1 0 12h-3",
    redo: "M15 14l5-5-5-5 M20 9H10a6 6 0 0 0 0 12h3",
    play: "M7 5l12 7-12 7z",
    back: "M5 14h14v6H5z M8 4h8v6H8z M12 10v4",
    front: "M5 4h14v6H5z M8 14h8v6H8z M12 10v4",
    group: "M4 4h7v7H4z M13 13h7v7h-7z M3 3h18v18H3z",
    lock: "M6 11h12v9H6z M8.5 11V8a3.5 3.5 0 0 1 7 0v3",
    unlock: "M6 11h12v9H6z M8.5 11V8a3.5 3.5 0 0 1 6.6-1.6",
    crop: "M6 2v16h16 M2 6h16v16",
    draw: "M3 21l1.5-5L16 4.5l3.5 3.5L8 19.5z",
    copy: "M9 9h11v11H9z M5 15H4V4h11v1",
    search: "M10.5 4a6.5 6.5 0 1 0 0 13 6.5 6.5 0 0 0 0-13z M15.5 15.5L21 21",
    chevron: "M6 9l6 6 6-6",
    left: "M15 5l-7 7 7 7",
    right: "M9 5l7 7-7 7",
    close: "M6 6l12 12 M18 6L6 18",
    alignLeft: "M4 3v18 M8 7h10v4H8z M8 14h6v4H8z",
    alignCentre: "M12 3v18 M6 7h12v4H6z M8 14h8v4H8z",
    alignRight: "M20 3v18 M6 7h10v4H6z M10 14h6v4h-6z",
    alignTop: "M3 4h18 M7 8h4v10H7z M14 8h4v6h-4z",
    alignMiddle: "M3 12h18 M7 6h4v12H7z M14 8h4v8h-4z",
    alignBottom: "M3 20h18 M7 6h4v10H7z M14 10h4v6h-4z",
    spreadH: "M4 3v18 M20 3v18 M9 8h6v8H9z",
    spreadV: "M3 4h18 M3 20h18 M8 9h8v6H8z",
    plus: "M12 5v14 M5 12h14",
    menu: "M4 6h16 M4 12h16 M4 18h16",
    folder: "M3 6h6l2 2h10v11H3z",
    mermaid: "M4 5h7 M4 9h5 M4 13h7 M4 17h4 M15 4h5v4h-5z M15 16h5v4h-5z M17.5 8v8",
    templates: "M4 4h7v7H4z M13 4h7v7h-7z M4 13h7v7H4z M13 13h7v7h-7z",
    paste: "M9 4h6v3H9z M7 5H5v16h14V5h-2",
    openFile: "M4 5h6l2 2h8v12H4z",
    code: "M8 7l-5 5 5 5 M16 7l5 5-5 5 M13.5 5l-3 14",
    plain: "M4 4h7v7H4z M13 13h7v7h-7z M11 7.5h3a2.5 2.5 0 0 1 2.5 2.5v3",
    side: "M3 5h18v14H3z M14 5v14",
    pages: "M3 5h18v14H3z M9 5v14 M5 8.5h2 M5 12h2",
    more: "M6 12h.01 M12 12h.01 M18 12h.01",
    below: "M3 5h18v14H3z M3 13h18",
    backArrow: "M15 5l-7 7 7 7"
}

// Detected shapes (the Detect shapes card)
// Analog waves (the part analogWave's "wave" setting)
var waves = [
    { value: "sine", name: "Sine", path: "M2 12c2.3-6 4.7-6 7 0s4.7 6 7 0 4.7-6 6-3" },
    { value: "square", name: "Square", path: "M2 16V8h5v8h5V8h5v8h5" },
    { value: "triangle", name: "Triangle", path: "M2 16l5-8 5 8 5-8 5 8" },
    { value: "sawtooth", name: "Sawtooth", path: "M2 16L9 8v8l7-8v8l6-7" },
    { value: "pwm", name: "PWM", path: "M2 16h2V8h2v8h6V8h2v8h6" },
    { value: "damped", name: "Damped", path: "M2 12c1.5-8 3-8 4.5 0s3 5 4.5 0 3-3 4.5 0 3 1.5 4.5 0" },
    { value: "am", name: "AM", path: "M2 12c1-2 2-2 3 0s2 4 3 0 2-7 3 0 2 7 3 0 2-4 3 0 2 2 3 0" },
    { value: "rc", name: "RC", path: "M3 17C5 8 8 7 11 7c2 8 5 10 10 10" },
    { value: "step", name: "Step", path: "M2 17h7V7h13" },
    { value: "ramp", name: "Ramp", path: "M2 17h5l12-10h3" },
    { value: "noise", name: "Noise", path: "M2 12l2-3 2 5 2-6 2 7 2-4 2 3 2-5 2 6 2-2 2 1" }
]

var known = [
    { name: "Line", path: "M4 18L20 6" },
    { name: "Arrow", path: "M4 18L20 6 M13 6h7v7" },
    { name: "Both ways", path: "M4 18L20 6 M13 6h7v7 M4 11v7h7" },
    { name: "Right angle", path: "M3 6h9v12h9" },
    { name: "Curve", path: "M3 18C7 5 17 5 21 18" },
    { name: "Rectangle", path: "M4 6h16v12H4z" },
    { name: "Circle", path: "M12 4a8 8 0 1 0 0 16 8 8 0 0 0 0-16z" },
    { name: "Ellipse", path: "M12 7c4.4 0 9 2.2 9 5s-4.6 5-9 5-9-2.2-9-5 4.6-5 9-5z" },
    { name: "Triangle", path: "M12 4l9 16H3z" },
    { name: "Diamond", path: "M12 3l9 9-9 9-9-9z" }
]

// Colours belong to the board, the same in every theme; the one-bit theme offers black and white
var inks = [ { name: "Ink", hex: "#1E293B" }, { name: "Red", hex: "#DC2626" }, { name: "Blue", hex: "#2563EB" },
             { name: "Green", hex: "#16A34A" }, { name: "Amber", hex: "#F59E0B" }, { name: "Violet", hex: "#7C3AED" } ]
var fills = [ { name: "Light blue", hex: "#BFDBFE" }, { name: "Light red", hex: "#FECACA" }, { name: "Light green", hex: "#BBF7D0" },
              { name: "Light amber", hex: "#FDE68A" }, { name: "Light violet", hex: "#E9D5FF" }, { name: "Light grey", hex: "#E2E8F0" } ]
var highlights = [ { name: "Yellow", hex: "#FACC15" }, { name: "Green", hex: "#4ADE80" }, { name: "Pink", hex: "#F472B6" },
                   { name: "Blue", hex: "#60A5FA" }, { name: "Orange", hex: "#FB923C" } ]
var monoInks = [ { name: "Black", hex: "#000000" }, { name: "White", hex: "#FFFFFF" } ]
var monoFills = [ { name: "White", hex: "#FFFFFF" }, { name: "Black", hex: "#000000" } ]

// Shape libraries
var libraries = [
    { title: "Flowchart", items: [ { id: "process", name: "Step" }, { id: "decision", name: "Decision" }, { id: "terminal", name: "Start, end" },
                                    { id: "data", name: "Data" }, { id: "document", name: "Document" }, { id: "database", name: "Database" } ] },
    { title: "Computers and network", items: [ { id: "laptop", name: "Laptop" }, { id: "desktop", name: "Desktop" }, { id: "server", name: "Server" },
                                                { id: "router", name: "Router" }, { id: "phone", name: "Phone" }, { id: "cloud", name: "Internet" } ] },
    { title: "Arrows and callouts", items: [ { id: "blockArrow", name: "Arrow" }, { id: "doubleArrow", name: "Both ways" }, { id: "curvedArrow", name: "Curved" },
                                              { id: "speech", name: "Speech" }, { id: "callout", name: "Callout" }, { id: "note", name: "Note" } ] }
]

// Which settings a kind of element takes
function takes(type, key) {
    var shape = type === "rect" || type === "ellipse" || type === "diamond" || type === "triangle" || type === "symbol"
    var linear = type === "line" || type === "arrow"
    var words = shape || type === "text" || type === "sticky"
    switch (key) {
    case "style": case "rough": case "dash": return shape || linear
    case "stroke": return shape || linear || type === "text" || type === "pen" || type === "highlighter"
    case "fillKind": return shape
    case "fill": return shape || type === "sticky"
    case "width": return shape || linear || type === "pen" || type === "highlighter"
    case "corners": return type === "rect" || type === "diamond" || type === "triangle"
    case "opacity": return type !== "frame" && type !== ""
    case "text": case "size": return words
    case "ends": return type === "arrow"
    case "jumps": case "path": return linear
    }
    return false
}
