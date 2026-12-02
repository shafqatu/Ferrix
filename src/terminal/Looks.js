.pragma library

// The terminal's look in each Ferrix theme: font, colours, cursor and how
// see-through the page is (only with the Full and Balanced effects, where
// Wayfire blurs what's behind). The 16 colours are the ANSI palette programs
// use: black, red, green, yellow, blue, magenta, cyan, white, then bright.
// Colours with alpha are #AARRGGBB, as QML reads them.

function look(theme, level, accent, night) {
    const solid = level === "Basic"
    const L = {
        "Frosted": {
            font: "JetBrains Mono", size: 14, lineHeight: 1.2, cursorShape: "beam",
            bg: "#0F172A", alpha: 0.92, fg: "#E2E8F0", cursor: accent || "#60A5FA", cursorText: "#0F172A",
            selection: "#553B82F6", selectionText: "",
            palette: ["#1E293B", "#F87171", "#4ADE80", "#FACC15", "#60A5FA", "#C084FC", "#22D3EE", "#CBD5E1",
                      "#64748B", "#FCA5A5", "#86EFAC", "#FDE047", "#93C5FD", "#D8B4FE", "#67E8F9", "#F8FAFC"]
        },
        "Glass": {
            font: "JetBrains Mono", size: 14, lineHeight: 1.2, cursorShape: "block",
            // Charcoal, like Glass's windows since 2 December 2026 (it was navy)
            bg: "#141416", alpha: 0.8, fg: "#F4F4F5", cursor: "#60A5FA", cursorText: "#141416",
            selection: "#6660A5FA", selectionText: "",
            palette: ["#27272A", "#FB7185", "#34D399", "#FBBF24", "#60A5FA", "#A78BFA", "#22D3EE", "#D4D4D8",
                      "#52525B", "#FDA4AF", "#6EE7B7", "#FCD34D", "#93C5FD", "#C4B5FD", "#67E8F9", "#FFFFFF"]
        },
        "Gel": {
            // White page, like the terminals of that era, glossy blue cursor
            font: "DejaVu Sans Mono", size: 13, lineHeight: 1.2, cursorShape: "block",
            bg: "#FFFFFF", alpha: 0.96, fg: "#111827", cursor: "#2F72DA", cursorText: "#FFFFFF",
            selection: "#B3D4FF", selectionText: "",
            palette: ["#000000", "#C91B00", "#00A600", "#A68A00", "#0225C7", "#C930C7", "#00A6B2", "#8A8A8A",
                      "#686868", "#E5352B", "#22B33B", "#B58900", "#3B5BDB", "#D63AD6", "#0AA5B8", "#3A3A3A"]
        },
        "Unix Classic": {
            // A workstation terminal: IBM 3270 type on dark slate, block cursor
            font: "IBM 3270", size: 16, lineHeight: 1.1, cursorShape: "block",
            bg: "#1C2B31", alpha: 1, fg: "#D9E3E6", cursor: "#8FD6A8", cursorText: "#1C2B31",
            selection: "#5D6F99", selectionText: "#FFFFFF",
            palette: ["#000000", "#CD3131", "#5CC26B", "#D7C24A", "#6C8DD5", "#C678DD", "#4FB6C2", "#C9D1D9",
                      "#6E7681", "#F05D5D", "#8FD6A8", "#F0DA6E", "#93B1F0", "#DDA0F5", "#7FD3DC", "#FFFFFF"]
        },
        "Gray Classic": {
            font: "DejaVu Sans Mono", size: 13, lineHeight: 1.2, cursorShape: "block",
            bg: "#FFFFFF", alpha: 1, fg: "#000000", cursor: "#000000", cursorText: "#FFFFFF",
            selection: "#4A4AC4", selectionText: "#FFFFFF",
            palette: ["#000000", "#B00000", "#007A00", "#8A6A00", "#2B2BB0", "#8A2B8A", "#00707A", "#8E8E8E",
                      "#555555", "#E00000", "#00A000", "#B08800", "#4A4AC4", "#B040B0", "#0090A0", "#303030"]
        },
        "Mono": {
            // One bit: white type on black, every colour drawn white
            font: "Terminus (TTF)", size: 16, lineHeight: 1.1, cursorShape: "block",
            bg: "#000000", alpha: 1, fg: "#FFFFFF", cursor: "#FFFFFF", cursorText: "#000000",
            selection: "#FFFFFF", selectionText: "#000000",
            palette: ["#000000", "#FFFFFF", "#FFFFFF", "#FFFFFF", "#FFFFFF", "#FFFFFF", "#FFFFFF", "#FFFFFF",
                      "#FFFFFF", "#FFFFFF", "#FFFFFF", "#FFFFFF", "#FFFFFF", "#FFFFFF", "#FFFFFF", "#FFFFFF"]
        }
    }
    const l = Object.assign({}, L[theme] || L["Frosted"])
    // The dark versions: the two themes with a white page get a dark one
    // (Gel Slate, Gray Classic Charcoal); the others are dark already
    if (night && theme === "Gel")
        Object.assign(l, { bg: "#1A1F27", fg: "#E5E7EB", cursor: "#4C8DF0", cursorText: "#FFFFFF", selection: "#664C8DF0",
                           palette: ["#20262E", "#F87171", "#4ADE80", "#FACC15", "#60A5FA", "#C084FC", "#22D3EE", "#D1D5DB",
                                     "#6B7280", "#FCA5A5", "#86EFAC", "#FDE047", "#93C5FD", "#D8B4FE", "#67E8F9", "#F9FAFB"] })
    if (night && theme === "Gray Classic")
        Object.assign(l, { bg: "#1E1E1E", fg: "#F2F2F2", cursor: "#F2F2F2", cursorText: "#1E1E1E", selection: "#7C7CF0",
                           palette: ["#000000", "#FF5A5A", "#4CAF50", "#E0C04A", "#7C7CF0", "#D070D0", "#40C0D0", "#BDBDBD",
                                     "#5A5A5A", "#FF8080", "#70D070", "#F0D870", "#A0A0FF", "#E090E0", "#70E0F0", "#FFFFFF"] })
    l.alpha = solid ? 1 : l.alpha
    return l
}
