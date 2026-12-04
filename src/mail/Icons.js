.pragma library

// Line icons in a 24-unit box, as the design draws them.
var inbox = "M3 13l3-8h12l3 8v6H3z M3 13h5l1 2h6l1-2h5"
var star = "M12 3l2.8 5.8 6.2.9-4.5 4.4 1 6.3L12 17.5 6.5 20.4l1-6.3L3 9.7l6.2-.9z"
var sent = "M4 12l16-8-6 16-3-7z"
var drafts = "M4 20h4L19 9l-4-4L4 16z"
var junk = "M5 7h14l-1 13H6z M9 7V4h6v3"
var trash = "M4 7h16 M9 7V4h6v3 M6 7l1 13h10l1-13"
var archive = "M3 4h18v4H3z M5 8v12h14V8 M10 12h4"
var all = "M4 6h16 M4 12h16 M4 18h16"
var folder = "M3 6h6l2 2h10v11H3z"
var important = "M6 4h12v16l-6-4-6 4z"
var lock = "M6 11h12v9H6z M8 11V8a4 4 0 0 1 8 0v3"
var seal = "M12 3l8 3v6c0 4.5-3.4 8.3-8 9-4.6-.7-8-4.5-8-9V6z M9 12l2 2 4-4"
var clip = "M21 11l-8.5 8.5a5 5 0 0 1-7-7L14 4a3.5 3.5 0 0 1 5 5l-8.5 8.5a2 2 0 0 1-3-3L15 7"
var alert = "M12 3l9 16H3z M12 10v4 M12 17h.01"
var doc = "M6 3h9l4 4v14H6z M9 11h7 M9 15h7"
var plus = "M12 5v14 M5 12h14"
var close = "M6 6l12 12 M18 6L6 18"
var search = "M11 4a7 7 0 1 0 0 14a7 7 0 1 0 0-14z M16 16l5 5"
var refresh = "M20 12a8 8 0 1 1-2.3-5.6 M20 4v4h-4"
var image = "M4 5h16v14H4z M4 15l5-5 4 4 3-3 4 4"
var at = "M16 12a4 4 0 1 1-8 0a4 4 0 1 1 8 0z M16 12v1.5a2.5 2.5 0 0 0 5 0V12a9 9 0 1 0-3.5 7.1"
var up = "M12 19V5 M6 11l6-6 6 6"
var unread = "M3 6h18v12H3z M3 6l9 7 9-7"
var download = "M12 4v11 M7 10l5 5 5-5 M5 20h14"
var home = "M4 11l8-7 8 7 M6 9v11h12V9"
var printer = "M6 9V3h12v6 M4 9h16v8h-2 M6 17H4V9 M7 14h10v7H7z"
var info = "M12 3a9 9 0 1 0 0 18a9 9 0 1 0 0-18z M12 11v6 M12 7.5h.01"

function forUse(use) {
    switch (use) {
    case "inbox": return inbox
    case "flagged": return star
    case "sent": return sent
    case "drafts": return drafts
    case "junk": return junk
    case "trash": return trash
    case "archive": return archive
    case "all": return all
    case "important": return important
    default: return folder
    }
}
function badge(kind) {
    return ({ "signed": seal, "encrypted": lock, "attachment": clip, "protected": lock })[kind] || ""
}
