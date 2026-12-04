.pragma library
// Nearby Share's line drawings (24-unit boxes, drawn with PathIcon)
var radar = "M10 12a2 2 0 1 0 4 0a2 2 0 1 0-4 0z M7.8 7.8a6 6 0 0 0 0 8.4 M16.2 7.8a6 6 0 0 1 0 8.4 M4.9 4.9a10 10 0 0 0 0 14.2 M19.1 4.9a10 10 0 0 1 0 14.2"
var inbox = "M3 13l3-8h12l3 8v6H3z M3 13h5l1 2h6l1-2h5"
var devices = "M3 6h11v9H3z M1.5 18h14 M17 8h4v12h-4z"
var people = "M9 11a3.5 3.5 0 1 0 0-7a3.5 3.5 0 1 0 0 7z M2.5 20a6.5 6.5 0 0 1 13 0 M16 4.5a3.5 3.5 0 0 1 0 6.5 M18 14a6 6 0 0 1 3.5 6"
var book = "M4 5a2 2 0 0 1 2-2h13v16H6a2 2 0 0 0-2 2z M4 19V5 M8 7h7"
var wifi = "M2 9a15 15 0 0 1 20 0 M5 12.5a10 10 0 0 1 14 0 M8.5 16a5 5 0 0 1 7 0 M12 19.5h.01"
var wired = "M4 8h16v9H4z M8 17v-3 M12 17v-3 M16 17v-3 M9 8V5.5h6V8"
var laptop = "M5 5h14v10H5z M2 19h20l-2-4H4z"
var phone = "M8 2h8a2 2 0 0 1 2 2v16a2 2 0 0 1-2 2H8a2 2 0 0 1-2-2V4a2 2 0 0 1 2-2z M11 18h2"
var tablet = "M5 3h14a1 1 0 0 1 1 1v16a1 1 0 0 1-1 1H5a1 1 0 0 1-1-1V4a1 1 0 0 1 1-1z M11 18h2"
var desktop = "M3 4h18v12H3z M8 20h8 M12 16v4"
var browser = "M3 5h18v14H3z M3 9h18 M6 7h.01 M9 7h.01"
var send = "M4 12l16-8-6 16-3-7z M11 13l9-9"
var link = "M10 14a4 4 0 0 0 5.7 0l3-3a4 4 0 0 0-5.7-5.7l-1 1 M14 10a4 4 0 0 0-5.7 0l-3 3a4 4 0 0 0 5.7 5.7l1-1"
var pkg = "M4 8l8-4 8 4v8l-8 4-8-4z M4 8l8 4 8-4 M12 12v8"
var folder = "M3 7a2 2 0 0 1 2-2h4l2 2h8a2 2 0 0 1 2 2v8a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z"
var key = "M8 12a4 4 0 1 0 0 0.01z M12 12h9 M18 12v3 M21 12v2"
var lock = "M6 11V8a6 6 0 0 1 12 0v3 M5 11h14v10H5z"
var clock = "M12 3a9 9 0 1 0 0 18a9 9 0 1 0 0-18z M12 7v5l3 2"
var up = "M12 19V5 M6 11l6-6 6 6"
var down = "M12 5v14 M6 13l6 6 6-6"
var plus = "M12 5v14 M5 12h14"
var text = "M5 6h14 M5 11h14 M5 16h9"
var door = "M6 3h12v18H6z M14 12h.01 M3 21h18"
var shield = "M12 3l8 3v6c0 4.5-3.4 8.3-8 9-4.6-.7-8-4.5-8-9V6z"
var check = "M5 12.5l4.5 4.5L19 7.5"
var close = "M6 6l12 12 M18 6L6 18"
var trash = "M4 7h16 M9 7V4h6v3 M6 7l1 13h10l1-13"
var image = "M4 5h16v14H4z M4 16l5-5 4 4 3-3 4 4 M15.5 8.5h.01"
var video = "M4 6h16v12H4z M10 9.5l5 2.5-5 2.5z"
var doc = "M6 3h9l4 4v14H6z M14 3v5h5"
var home = "M4 11l8-7 8 7v9H4z M10 20v-6h4v6"
var copy = "M8 8h11v11H8z M5 16V5h11"
var search = "M10.5 4a6.5 6.5 0 1 0 0 13a6.5 6.5 0 1 0 0-13z M15.5 15.5L20 20"

function device(type, kind) {
    if (kind === "tablet") return tablet
    if (type === "mobile" || kind === "phone") return phone
    if (type === "web" || kind === "browser") return browser
    if (kind === "computer" && type === "desktop") return laptop
    return desktop
}
function fileGlyph(mime, dir) {
    if (dir) return folder
    if (/^image\//.test(mime)) return image
    if (/^video\//.test(mime)) return video
    return doc
}
// A colour per kind of device (tiles and the room's bubbles)
function hueOf(type, kind) {
    if (kind === "tablet") return "#6366F1"
    if (type === "mobile" || kind === "phone") return "#0D9488"
    if (type === "web") return "#7C3AED"
    if (kind === "computer") return "#0284C7"
    return "#64748B"
}
