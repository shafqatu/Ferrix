pragma Singleton
import QtQuick

// The six Ferrix themes from the design, as QML tokens. Main.qml binds
// name/level/accent/reduceMotion from the shell's settings; everything else
// reads Theme.t.<token>.
QtObject {
    id: theme

    property string name: "Frosted"
    property string level: "Full"          // Full, Balanced, Basic
    property string accentOverride: ""     // only Frosted takes a custom accent
    property bool reduceMotion: false

    readonly property int dur: reduceMotion ? 0 : 180          // standard motion
    readonly property int durFast: reduceMotion ? 0 : 110
    readonly property int durSlow: reduceMotion ? 0 : 300
    readonly property var t: build(name, level, accentOverride)
    readonly property bool dark: t.dark
    readonly property bool glassy: t.style === "frosted" || t.style === "glass" || t.style === "gel"

    function rgba(r, g, b, a) { return Qt.rgba(r / 255, g / 255, b / 255, a) }

    function build(name, level, accentOverride) {
        const frosted = {
            style: "frosted", dark: false, font: "Inter", brandFont: "Sora",
            text: "#0F172A", muted: "#475569", accent: "#2563EB", onAccent: "#FFFFFF",
            wallKind: "blobs", wall: "#E3EBF7", wall2: "#E3EBF7", blobs: ["#3B82F6", "#818CF8", "#38BDF8", "#93C5FD"], blobOp: 0.55,
            barBg: rgba(255, 255, 255, 0.42), barSolid: "#F8FAFC", barBorder: rgba(255, 255, 255, 0.55), barText: "#0F172A", barHeight: 30,
            popBg: rgba(255, 255, 255, 0.64), popSolid: "#FFFFFF", popBorder: rgba(255, 255, 255, 0.7), popRadius: 10,
            cardBg: rgba(255, 255, 255, 0.75), cardBorder: rgba(15, 23, 42, 0.08), divider: rgba(15, 23, 42, 0.1),
            fieldBg: rgba(255, 255, 255, 0.92), fieldBorder: rgba(15, 23, 42, 0.1), fieldText: "#0F172A",
            dockBg: rgba(255, 255, 255, 0.45), dockSolid: "#EEF2F7", dockBorder: rgba(255, 255, 255, 0.7), dockRadius: 16,
            tileRadius: 11, tileBorder: rgba(15, 23, 42, 0.07), tileGloss: false, iconMono: false,
            hover: rgba(15, 23, 42, 0.06), press: rgba(15, 23, 42, 0.12),
            pBg: "", pBg2: "", pText: "#FFFFFF", pBorder: "transparent", pRadius: 6,
            sBg: "#FFFFFF", sBg2: "#FFFFFF", sText: "#0F172A", sBorder: rgba(15, 23, 42, 0.15),
            tOff: rgba(15, 23, 42, 0.06), tOffBorder: "transparent", danger: "#DC2626",
            segBg: rgba(15, 23, 42, 0.07), segBorder: "transparent", segSelBg: "#FFFFFF", segSelText: "#0F172A", segText: "#475569",
            okDot: "#16A34A", warnDot: "#F59E0B", pillBg: "#FEE2E2", pillText: "#991B1B",
            ovBg: rgba(15, 23, 42, 0.28), shadow: rgba(15, 23, 42, 0.16),
            gloss: false, bevel: false, bevelLight: "#FFFFFF", bevelDark: "#888888", hardShadow: false, barGrad: [],
            winRadius: 6
        }
        const glass = Object.assign({}, frosted, {
            style: "glass", dark: true,
            text: "#FFFFFF", muted: rgba(255, 255, 255, 0.8), accent: "#60A5FA", onAccent: "#0B1220",
            wall: "#0B3B66", wall2: "#0B3B66", blobs: ["#0EA5E9", "#6366F1", "#22D3EE", "#2563EB"], blobOp: 0.75,
            barBg: rgba(15, 30, 55, 0.38), barSolid: "#1E3A5F", barBorder: rgba(255, 255, 255, 0.3), barText: "#FFFFFF",
            popBg: rgba(15, 30, 55, 0.5), popSolid: "#1E3A5F", popBorder: rgba(255, 255, 255, 0.4),
            cardBg: rgba(255, 255, 255, 0.10), cardBorder: rgba(255, 255, 255, 0.18), divider: rgba(255, 255, 255, 0.2),
            fieldBg: rgba(255, 255, 255, 0.14), fieldBorder: rgba(255, 255, 255, 0.35), fieldText: "#FFFFFF",
            dockBg: rgba(15, 30, 55, 0.35), dockSolid: "#1E3A5F", dockBorder: rgba(255, 255, 255, 0.45),
            tileBorder: rgba(255, 255, 255, 0.25),
            hover: rgba(255, 255, 255, 0.12), press: rgba(255, 255, 255, 0.2),
            pBg: "#3B82F6", pBg2: "#1E3A8A", pText: "#FFFFFF", pBorder: rgba(255, 255, 255, 0.35),
            sBg: rgba(255, 255, 255, 0.14), sBg2: rgba(255, 255, 255, 0.14), sText: "#FFFFFF", sBorder: rgba(255, 255, 255, 0.35),
            tOff: rgba(255, 255, 255, 0.12), danger: "#EF4444",
            segBg: rgba(255, 255, 255, 0.12), segSelBg: rgba(255, 255, 255, 0.92), segSelText: "#0B1220", segText: rgba(255, 255, 255, 0.88),
            okDot: "#4ADE80", warnDot: "#FBBF24", pillBg: rgba(239, 68, 68, 0.25), pillText: "#FFFFFF",
            ovBg: rgba(2, 10, 25, 0.45), shadow: rgba(0, 0, 0, 0.45), gloss: true, winRadius: 8
        })
        const gel = Object.assign({}, frosted, {
            style: "gel",
            text: "#111827", muted: "#4B5563", accent: "#1E6FE0",
            wallKind: "gradient", wall: "#3D7BE0", wall2: "#0E2F7A", blobs: ["#7FB2FF", "#A5D0FF", "#5B9BFF", "#C9E2FF"], blobOp: 0.35,
            barBg: "#F1F3F6", barSolid: "#EEF1F5", barBorder: "#A9B1BD", barText: "#111827", barGrad: ["#FFFFFF", "#F1F3F6", "#E4E8EE"],
            popBg: rgba(250, 251, 253, 0.97), popSolid: "#FAFBFD", popBorder: "#B9C0CB", popRadius: 8,
            cardBg: "#FFFFFF", cardBorder: "#D5DAE1", divider: "#D5DAE1",
            fieldBg: "#FFFFFF", fieldBorder: "#9AA4B2", fieldText: "#111827",
            dockBg: rgba(255, 255, 255, 0.4), dockSolid: "#C9D6EA", dockBorder: rgba(255, 255, 255, 0.7), dockRadius: 12,
            tileRadius: 14, tileBorder: rgba(0, 0, 0, 0.1), tileGloss: true,
            pBg: "#A8CCFF", pBg2: "#2A6BD8", pText: "#FFFFFF", pBorder: "#2458B8", pRadius: 14,
            sBg: "#FFFFFF", sBg2: "#E1E6ED", sText: "#111827", sBorder: "#9AA4B2",
            tOff: "#E8ECF2", tOffBorder: "#C3CAD4",
            segBg: "#DDE2EA", segBorder: "#B9C0CB", segSelBg: "#4C8DF0", segSelText: "#FFFFFF", segText: "#374151",
            ovBg: rgba(8, 25, 70, 0.4), shadow: rgba(0, 0, 0, 0.35), gloss: true, winRadius: 8
        })
        const unix = Object.assign({}, frosted, {
            style: "unix", font: "IBM Plex Sans",
            text: "#111111", muted: "#2F3440", accent: "#5D6F99", onAccent: "#FFFFFF",
            wallKind: "stripes", wall: "#4E7480", wall2: "#4A6F7B", blobs: [], blobOp: 0,
            barBg: "#B4B8C5", barSolid: "#B4B8C5", barBorder: "#2A2D38", barText: "#111111",
            popBg: "#B4B8C5", popSolid: "#B4B8C5", popBorder: "#2A2D38", popRadius: 0,
            cardBg: "#C3C7D2", cardBorder: "#5E6373", divider: "#5E6373",
            fieldBg: "#D3D6DE", fieldBorder: "#9EA3B2", fieldText: "#111111",
            dockBg: "#B4B8C5", dockSolid: "#B4B8C5", dockBorder: "#2A2D38", dockRadius: 0,
            tileRadius: 0, tileBorder: "#5E6373",
            hover: rgba(0, 0, 0, 0.08), press: rgba(0, 0, 0, 0.16),
            pBg: "#B4B8C5", pBg2: "#B4B8C5", pText: "#111111", pBorder: "#111111", pRadius: 0,
            sBg: "#B4B8C5", sBg2: "#B4B8C5", sText: "#111111", sBorder: "#2A2D38",
            tOff: "#B4B8C5", tOffBorder: "#2A2D38", danger: "#9B2335",
            segBg: "#9EA3B2", segBorder: "#2A2D38", segSelBg: "#B4B8C5", segSelText: "#111111", segText: "#1F2330",
            okDot: "#2F7D32", warnDot: "#C27C0E", pillBg: "#9B2335", pillText: "#FFFFFF",
            ovBg: rgba(20, 30, 40, 0.45), shadow: rgba(0, 0, 0, 0.35),
            bevel: true, bevelLight: "#E6E8EE", bevelDark: "#5E6373", hardShadow: true, winRadius: 0
        })
        const gray = Object.assign({}, frosted, {
            style: "gray", font: "Chivo",
            text: "#000000", muted: "#3A3A3A", accent: "#4A4AC4",
            wallKind: "stripes", wall: "#7B80C9", wall2: "#7277C0", blobs: [], blobOp: 0,
            barBg: "#E3E3E3", barSolid: "#E3E3E3", barBorder: "#000000", barText: "#000000",
            popBg: "#E3E3E3", popSolid: "#E3E3E3", popBorder: "#000000", popRadius: 0,
            cardBg: "#EEEEEE", cardBorder: "#888888", divider: "#999999",
            fieldBg: "#FFFFFF", fieldBorder: "#000000", fieldText: "#000000",
            dockBg: "#DDDDDD", dockSolid: "#DDDDDD", dockBorder: "#000000", dockRadius: 0,
            tileRadius: 2, tileBorder: "#888888",
            hover: rgba(0, 0, 0, 0.08), press: rgba(0, 0, 0, 0.16),
            pBg: "#F4F4F4", pBg2: "#CFCFCF", pText: "#000000", pBorder: "#000000", pRadius: 4,
            sBg: "#F4F4F4", sBg2: "#CFCFCF", sText: "#000000", sBorder: "#000000",
            tOff: "#D0D0D0", tOffBorder: "#888888",
            segBg: "#C8C8C8", segBorder: "#888888", segSelBg: "#4A4AC4", segSelText: "#FFFFFF", segText: "#000000",
            okDot: "#1E7B1E", warnDot: "#C27C0E",
            ovBg: rgba(30, 30, 60, 0.4), shadow: rgba(0, 0, 0, 0.3),
            bevel: true, bevelLight: "#FFFFFF", bevelDark: "#888888", hardShadow: true, winRadius: 0
        })
        const mono = Object.assign({}, frosted, {
            style: "mono", font: "Pixelify Sans",
            text: "#000000", muted: "#000000", accent: "#000000", onAccent: "#FFFFFF",
            wallKind: "checker", wall: "#000000", wall2: "#FFFFFF", blobs: [], blobOp: 0,
            barBg: "#FFFFFF", barSolid: "#FFFFFF", barBorder: "#000000", barText: "#000000",
            popBg: "#FFFFFF", popSolid: "#FFFFFF", popBorder: "#000000", popRadius: 0,
            cardBg: "#FFFFFF", cardBorder: "#000000", divider: "#000000",
            fieldBg: "#FFFFFF", fieldBorder: "#000000", fieldText: "#000000",
            dockBg: "#FFFFFF", dockSolid: "#FFFFFF", dockBorder: "#000000", dockRadius: 0,
            tileRadius: 0, tileBorder: "#000000", iconMono: true,
            hover: rgba(0, 0, 0, 0.1), press: rgba(0, 0, 0, 0.22),
            pBg: "#FFFFFF", pBg2: "#FFFFFF", pText: "#000000", pBorder: "#000000", pRadius: 8,
            sBg: "#FFFFFF", sBg2: "#FFFFFF", sText: "#000000", sBorder: "#000000",
            tOff: "#FFFFFF", tOffBorder: "#000000", danger: "#000000",
            segBg: "#FFFFFF", segBorder: "#000000", segSelBg: "#000000", segSelText: "#FFFFFF", segText: "#000000",
            okDot: "#000000", warnDot: "#000000", pillBg: "#000000", pillText: "#FFFFFF",
            ovBg: rgba(0, 0, 0, 0.35), shadow: "#000000", hardShadow: true, winRadius: 0
        })
        const all = { "Frosted": frosted, "Glass": glass, "Gel": gel, "Unix Classic": unix, "Gray Classic": gray, "Mono": mono }
        const t = Object.assign({}, all[name] || frosted, appTokens(name))
        if (name === "Frosted" && accentOverride !== "") t.accent = accentOverride
        if (t.pBg === "") { t.pBg = t.accent; t.pBg2 = t.accent }
        // Selection colours that follow the accent (the design's accent + 1F).
        if (t.selBg === "") t.selBg = Qt.rgba(Qt.color(t.accent).r, Qt.color(t.accent).g, Qt.color(t.accent).b, 0.12)
        if (t.selIcon === "") t.selIcon = t.accent
        if (t.cSelBg === "") t.cSelBg = Qt.rgba(Qt.color(t.accent).r, Qt.color(t.accent).g, Qt.color(t.accent).b, 0.14)
        if (level === "Basic") {
            // No translucency without a GPU: the compositor would have to blur.
            t.barBg = t.barSolid; t.popBg = t.popSolid; t.dockBg = t.dockSolid
        }
        return t
    }

    // Tokens for app windows (Files and the other Ferrix apps), from the
    // design's window markup: sidebar, toolbar, content, selection, file
    // icons and the window buttons (which match the frames Wayfire draws).
    function appTokens(name) {
        const base = {
            appRadius: 6, winOutline: rgba(15, 23, 42, 0.16), appDrawsOutline: true,
            sideBg: rgba(241, 245, 249, 0.68), sideSolid: "#F1F5F9", sideGrad: [], sideGloss: false,
            sideText: "#0F172A", sideMuted: "#475569", sideBorder: rgba(15, 23, 42, 0.08), sideBorderWidth: 1, sideHover: rgba(15, 23, 42, 0.08),
            toolBg: "#FFFFFF", toolGrad: [], toolText: "#0F172A", toolMuted: "#94A3B8", toolBorder: rgba(15, 23, 42, 0.08),
            toolInputBg: rgba(15, 23, 42, 0.05), toolInputBorder: "transparent", toolInputInset: false, toolInputText: "#0F172A",
            stripeA: "", stripeB: "",
            cBg: "#FFFFFF", cText: "#0F172A", cMuted: "#475569", cHover: rgba(15, 23, 42, 0.06),
            selBg: "", selGrad: [], selText: "#0F172A", selIcon: "", cSelBg: "", cSelText: "#0F172A",
            folderC1: "#60A5FA", folderC2: "#93C5FD", folderStroke: "transparent", docStroke: "#94A3B8",
            imageC1: "#BAE6FD", imageC2: "#0284C7", imageStroke: "transparent", sunFill: "#FDE68A", pkgC1: "#FDE68A", pkgC2: "#B45309",
            wbSize: 13, wbShape: "circle", wbRadius: 0, wbKind: "solid", wbFill: ["#CBD5E1"], wbFillOff: ["#E2E8F0"],
            wbBorder: "", wbBorderOff: "", wbBevel: false, wbGloss: false, wbGlyph: "#334155", wbGlyphOff: "#94A3B8", wbGap: 8
        }
        const over = {
            "Glass": {
                appRadius: 8, winOutline: rgba(255, 255, 255, 0.35),
                sideBg: rgba(15, 30, 55, 0.42), sideSolid: "#1E3A5F", sideGloss: true,
                sideText: "#FFFFFF", sideMuted: rgba(255, 255, 255, 0.8), sideBorder: rgba(255, 255, 255, 0.2), sideHover: rgba(255, 255, 255, 0.18),
                toolBg: "#F8FAFC",
                selBg: rgba(255, 255, 255, 0.22), selText: "#FFFFFF", selIcon: "#FFFFFF",
                wbSize: 14, wbShape: "rounded", wbRadius: 4, wbKind: "vertical", wbFill: [rgba(255, 255, 255, 0.95), rgba(203, 213, 225, 0.9)],
                wbBorder: rgba(15, 23, 42, 0.25), wbBorderOff: rgba(15, 23, 42, 0.2), wbGlyph: "#0F172A"
            },
            "Gel": {
                appRadius: 8, winOutline: rgba(0, 0, 0, 0.25),
                sideGrad: ["#E9EEF5", "#DCE3EC"], sideBg: "#E3E9F1", sideSolid: "#E3E9F1",
                sideText: "#111827", sideMuted: "#4B5563", sideBorder: "#B9C0CB",
                toolGrad: ["#F7F8FA", "#E3E7ED"], toolText: "#111827", toolMuted: "#9CA3AF", toolBorder: "#B9C0CB",
                toolInputBg: "#FFFFFF", toolInputBorder: "#9AA4B2", toolInputText: "#111827",
                cText: "#111827", cMuted: "#4B5563",
                selBg: "#2F72DA", selGrad: ["#6AA4F0", "#2F72DA"], selText: "#FFFFFF", selIcon: "#FFFFFF",
                cSelBg: "#2F72DA", cSelText: "#FFFFFF",
                folderC1: "#5AA0F2", folderC2: "#9CCBFF",
                wbSize: 14, wbShape: "circle", wbKind: "radial", wbFill: ["#DCEBFF", "#6FA5EE", "#1E5FC9"], wbFillOff: ["#F3F4F6", "#D1D5DB", "#9CA3AF"],
                wbBorder: "#1A4E9E", wbBorderOff: "#7B8494", wbGloss: true, wbGlyph: "#0B2E66", wbGlyphOff: "#4B5563"
            },
            "Unix Classic": {
                appRadius: 0, winOutline: "#2A2D38", appDrawsOutline: false,
                sideBg: "#B4B8C5", sideSolid: "#B4B8C5", sideText: "#111111", sideMuted: "#2F3440", sideBorder: "#5E6373", sideBorderWidth: 2, sideHover: rgba(0, 0, 0, 0.08),
                toolBg: "#5D6F99", toolText: "#FFFFFF", toolMuted: rgba(255, 255, 255, 0.6), toolBorder: "#2A2D38",
                toolInputBg: "#D3D6DE", toolInputBorder: "#9EA3B2", toolInputInset: true, toolInputText: "#111111",
                cBg: "#D3D6DE", cText: "#111111", cMuted: "#2F3440", cHover: rgba(0, 0, 0, 0.08),
                selBg: "#5D6F99", selText: "#FFFFFF", selIcon: "#FFFFFF", cSelBg: "#5D6F99", cSelText: "#FFFFFF",
                folderC1: "#7F8CB0", folderC2: "#A3AECB", folderStroke: "#2A2D38", docStroke: "#2A2D38", imageStroke: "#2A2D38",
                wbSize: 16, wbShape: "square", wbFill: ["#B4B8C5"], wbFillOff: ["#B4B8C5"], wbBorder: "#2A2D38", wbBorderOff: "#2A2D38",
                wbBevel: true, wbGlyph: "#111111", wbGlyphOff: "#2F3440", wbGap: 6
            },
            "Gray Classic": {
                appRadius: 0, winOutline: "#000000", appDrawsOutline: false,
                sideBg: "#DDDDDD", sideSolid: "#DDDDDD", sideText: "#000000", sideMuted: "#3A3A3A", sideBorder: "#888888", sideHover: rgba(0, 0, 0, 0.08),
                toolBg: "#E4E4E4", toolText: "#000000", toolMuted: "#8A8A8A", toolBorder: "#000000",
                toolInputBg: "#FFFFFF", toolInputBorder: "#000000", toolInputText: "#000000",
                stripeA: "#E4E4E4", stripeB: "#A8A8A8",
                cBg: "#FFFFFF", cText: "#000000", cMuted: "#3A3A3A", cHover: rgba(0, 0, 0, 0.08),
                selBg: "#4A4AC4", selText: "#FFFFFF", selIcon: "#FFFFFF", cSelBg: "#4A4AC4", cSelText: "#FFFFFF",
                folderC1: "#9DA6E0", folderC2: "#C3C8F0", folderStroke: "#000000", docStroke: "#000000", imageStroke: "#000000",
                wbSize: 13, wbShape: "square", wbKind: "diagonal", wbFill: ["#FFFFFF", "#BBBBBB"], wbFillOff: ["#E4E4E4"],
                wbBorder: "#000000", wbBorderOff: "#A8A8A8", wbGlyph: "#000000", wbGlyphOff: "#A8A8A8", wbGap: 6
            },
            "Mono": {
                appRadius: 0, winOutline: "#000000", appDrawsOutline: false,
                sideBg: "#FFFFFF", sideSolid: "#FFFFFF", sideText: "#000000", sideMuted: "#000000", sideBorder: "#000000", sideHover: "#D4D4D4",
                toolBg: "#FFFFFF", toolText: "#000000", toolMuted: "#000000", toolBorder: "#000000",
                toolInputBg: "#FFFFFF", toolInputBorder: "#000000", toolInputText: "#000000",
                stripeA: "#FFFFFF", stripeB: "#000000",
                cBg: "#FFFFFF", cText: "#000000", cMuted: "#000000", cHover: "#D4D4D4",
                selBg: "#000000", selText: "#FFFFFF", selIcon: "#FFFFFF", cSelBg: "#000000", cSelText: "#FFFFFF",
                folderC1: "#FFFFFF", folderC2: "#FFFFFF", folderStroke: "#000000", docStroke: "#000000",
                imageC1: "#FFFFFF", imageC2: "#000000", imageStroke: "#000000", sunFill: "#FFFFFF", pkgC1: "#FFFFFF", pkgC2: "#000000",
                wbSize: 13, wbShape: "square", wbFill: ["#FFFFFF"], wbFillOff: ["#FFFFFF"], wbBorder: "#000000", wbBorderOff: "#000000",
                wbGlyph: "#000000", wbGlyphOff: "#000000", wbGap: 6
            }
        }
        return Object.assign(base, over[name] || {})
    }

    readonly property var themeList: [
        { name: "Frosted", desc: "Light frosted glass. The default." },
        { name: "Glass", desc: "Clear, glossy glass with a dark tint." },
        { name: "Gel", desc: "Glossy, bubbly buttons. Early-2000s feel." },
        { name: "Unix Classic", desc: "Beveled panels in the spirit of Motif." },
        { name: "Gray Classic", desc: "Crisp beveled gray. Late-90s feel." },
        { name: "Mono", desc: "One-bit black and white. Early-90s feel." }
    ]
    readonly property var accents: ["#2563EB", "#7C3AED", "#DB2777", "#DC2626", "#EA580C", "#16A34A", "#0D9488", "#475569"]
}
