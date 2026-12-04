.pragma library
// Line icons from the design (24-unit SVG paths, drawn by PathIcon).

var key = "M15 7a4 4 0 1 1-3.9 4.9L4 19v2h3v-2h2v-2h2l1.1-1.1A4 4 0 0 1 15 7z M16 9h.01"
var code = "M12 3v4 M12 17v4 M3 12h4 M17 12h4 M12 8a4 4 0 1 0 0 8a4 4 0 1 0 0-8z"
var note = "M5 4h10l4 4v12H5z M9 12h6 M9 16h4"
var wifi = "M2 9a15 15 0 0 1 20 0 M5 12.5a10 10 0 0 1 14 0 M8.5 16a5 5 0 0 1 7 0 M12 19.5h.01"
var shield = "M12 3l8 3v6c0 4.5-3.4 8.3-8 9-4.6-.7-8-4.5-8-9V6z M12 9v4 M12 16h.01"
var trash = "M4 7h16 M9 7V4h6v3 M6 7l1 13h10l1-13"
var lock = "M6 11h12v9H6z M8 11V8a4 4 0 0 1 8 0v3"
var open = "M6 11h12v9H6z M8 11V8a4 4 0 0 1 7.5-2"
var check = "M5 12l5 5L20 7"
var warn = "M12 3l9 16H3z M12 10v4 M12 17h.01"
var info = "M12 3a9 9 0 1 0 0 18a9 9 0 1 0 0-18z M12 11v5 M12 8h.01"
var search = "M11 4a7 7 0 1 0 0 14a7 7 0 1 0 0-14z M16 16l4.5 4.5"
var plus = "M12 5v14 M5 12h14"
var refresh = "M20 11a8 8 0 1 0-2.3 5.7 M20 4v7h-7"
// A passkey's key (as on the board): the site keeps a lock, the key stays here
var passkey = "M8 14a4 4 0 1 1 3.5-6h9.5v3h-2v3h-3v-3h-4.5A4 4 0 0 1 8 14z M6.5 10h.01"
var globe = "M12 3a9 9 0 1 0 0 18a9 9 0 1 0 0-18z M3 12h18 M12 3c2.5 2.6 3.8 5.6 3.8 9s-1.3 6.4-3.8 9c-2.5-2.6-3.8-5.6-3.8-9s1.3-6.4 3.8-9z"

// The groups in the sidebar: id, label, icon, tile colour (from the design)
var groups = [
    { id: "all", label: "All", icon: key, color: "#2563EB" },
    { id: "passkeys", label: "Passkeys", icon: passkey, color: "#4F46E5" },
    { id: "codes", label: "Codes", icon: code, color: "#0F766E" },
    { id: "notes", label: "Notes", icon: note, color: "#B45309" },
    { id: "wifi", label: "Wi-Fi", icon: wifi, color: "#0891B2" },
    { id: "security", label: "Security", icon: shield, color: "#DC2626" },
    { id: "deleted", label: "Deleted", icon: trash, color: "#64748B" }
]
