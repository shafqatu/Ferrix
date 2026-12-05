.pragma library

// Cloud drives in Files (src/clouds; the canvas board "Cloud drives in
// Files", v172): the words and drawings the sidebar, the folder's banner,
// the details pane and the All drives page share.

// Each service's own colour (no company artwork: a folder with a cloud, in that colour)
var hues = { google: "#16A34A", microsoft: "#2563EB", dropbox: "#4F46E5", nextcloud: "#0D9488", webdav: "#475569", icloud: "#0EA5E9" }
function hue(kind) { return hues[kind] || "#475569" }
// The light tile under a service's drawing (IconTile's Frosted colours; the other themes paint from the hue)
function pastel(kind) {
    var h = hue(kind), out = "#"
    for (var i = 1; i < 7; i += 2) {
        var v = parseInt(h.slice(i, i + 2), 16)
        out += ("0" + Math.round(v + (255 - v) * 0.84).toString(16)).slice(-2)
    }
    return out
}

var icon = {
    cloud: "M6.5 18a4 4 0 0 1-.6-8A6 6 0 0 1 17.4 8.6a4.6 4.6 0 0 1 .8 9.4z",
    folderCloud: "M3 7a2 2 0 0 1 2-2h4l2 2h8a2 2 0 0 1 2 2v8a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z M9.5 16a2.2 2.2 0 0 1-.3-4.4 3.3 3.3 0 0 1 6.3.9 2 2 0 0 1 .2 3.5z",
    check: "M5 12.5l4.5 4.5L19 7.5",
    up: "M12 19V6 M6.5 11.5L12 6l5.5 5.5",
    down: "M12 5v13 M6.5 12.5L12 18l5.5-5.5",
    pause: "M8 5v14 M16 5v14",
    play: "M7 5l12 7-12 7z",
    warn: "M12 4l9 16H3z M12 10v4 M12 17h.01",
    link: "M10 14a4 4 0 0 0 5.7 0l3-3a4 4 0 0 0-5.7-5.7l-1 1 M14 10a4 4 0 0 0-5.7 0l-3 3a4 4 0 0 0 5.7 5.7l1-1",
    globe: "M12 3a9 9 0 1 0 0 18a9 9 0 1 0 0-18z M3 12h18 M12 3c2.5 2.5 3.5 5.5 3.5 9s-1 6.5-3.5 9 M12 3c-2.5 2.5-3.5 5.5-3.5 9s1 6.5 3.5 9",
    bin: "M4 7h16 M9 7V4h6v3 M6 7l1 13h10l1-13 M10 11v6 M14 11v6",
    undo: "M9 14L4 9l5-5 M4 9h11a5 5 0 0 1 0 10h-3",
    computer: "M3 4h18v12H3z M8 20h8 M12 16v4",
    offline: "M3 3l18 18 M8.5 16.5a3 3 0 0 1-.4-6 M12 6.6A4.5 4.5 0 0 1 16.8 9a3.4 3.4 0 0 1 2 5.6",
    copy: "M8 8h11v12H8z M5 16V4h11",
    more: "M6 12h.01 M12 12h.01 M18 12h.01"
}

// Bytes in words: "12.4 GB", "160 MB", "4 KB"
function size(b) {
    b = Number(b || 0)
    if (b < 1000) return Math.round(b) + " B"
    var u = ["KB", "MB", "GB", "TB"], i = -1
    do { b /= 1000; i++ } while (b >= 1000 && i < u.length - 1)
    return (b < 10 && i > 0 ? b.toFixed(1) : Math.round(b)) + " " + u[i]
}

function ago(seconds) {
    if (!seconds) return ""
    var d = Date.now() / 1000 - seconds
    if (d < 60) return qsTr("just now")
    if (d < 3600) { var m = Math.round(d / 60); return m === 1 ? qsTr("a minute ago") : qsTr("%1 minutes ago").arg(m) }
    if (d < 86400) { var h = Math.round(d / 3600); return h === 1 ? qsTr("an hour ago") : qsTr("%1 hours ago").arg(h) }
    var days = Math.round(d / 86400)
    return days === 1 ? qsTr("yesterday") : qsTr("%1 days ago").arg(days)
}

// How full: 0..1 (0 when the service doesn't say)
function used(d) {
    var q = d && d.quota ? d.quota : {}
    return q.total > 0 ? Math.min(1, (q.used || 0) / q.total) : 0
}
function freeBytes(d) {
    var q = d && d.quota ? d.quota : {}
    if (q.free !== undefined) return q.free
    return q.total > 0 ? Math.max(0, q.total - (q.used || 0)) : -1
}
function almostFull(d) { var f = freeBytes(d); var q = d.quota || {}; return q.total > 0 && f >= 0 && (f < 500e6 || used(d) > 0.95) }

function queuedCount(d) { return d && d.queue ? d.queue.length : 0 }
function fetching(d) {
    var list = d && d.kept ? d.kept : []
    for (var i = 0; i < list.length; ++i) if (list[i].state === "fetching") return list[i]
    return null
}

// The sidebar's line under a drive's name
function statusLine(d, state) {
    if (!d) return ""
    if (!d.on) return qsTr("Turned off")
    if (d.status === "error") return d.problem || qsTr("Needs you")
    if (d.status === "needs") return qsTr("Sign in again")
    var f = fetching(d)
    if (f) return f.total > 0 ? qsTr("Fetching %1 of %2").arg(size(f.done)).arg(size(f.total)) : qsTr("Fetching %1…").arg(f.path.split("/").pop())
    var n = queuedCount(d)
    if (n > 0) {
        if (state && (state.paused)) return qsTr("%1 waiting · paused").arg(n)
        if (state && state.metered) return qsTr("%1 waiting · metered").arg(n)
        return n === 1 ? qsTr("Uploading 1 file") : qsTr("Uploading %1 files").arg(n)
    }
    if (d.conflicts && d.conflicts.length) return d.conflicts.length === 1 ? qsTr("1 file needs you") : qsTr("%1 files need you").arg(d.conflicts.length)
    if (state && !state.online) return qsTr("Offline · kept files open")
    if (d.status === "offline") return qsTr("Can’t reach it now")
    if (d.status === "starting") return qsTr("Opening…")
    if (almostFull(d)) return qsTr("Almost full: %1 free").arg(size(freeBytes(d)))
    var q = d.quota || {}
    if (q.total > 0) return qsTr("%1 free · up to date").arg(size(freeBytes(d)))
    return qsTr("Up to date")
}

// "Google · alex@example.com" for the banner
function whoLine(d) {
    var who = d.email || (d.user && d.server ? d.user + " · " + hostOf(d.server) : hostOf(d.server))
    return (d.label || "") + (who ? " · " + who : "")
}
function hostOf(s) {
    var m = String(s || "").match(/^[a-z]+:\/\/([^\/:?#]+)/i)
    return m ? m[1] : String(s || "")
}

// What a service's bin does, for the Recently deleted page
function binWords(kind) {
    if (kind === "google") return qsTr("Google keeps deleted files 30 days. Putting one back puts it where it was, here and on every device.")
    if (kind === "nextcloud") return qsTr("Your server keeps deleted files at least 30 days, and removes them sooner when it needs room.")
    if (kind === "microsoft") return qsTr("OneDrive keeps deleted files 30 days (personal) or 93 days (work). Microsoft lets other apps put things back but not list them, so its bin is on its web page.")
    if (kind === "dropbox") return qsTr("Dropbox keeps deleted files for as long as your plan says. Its bin is on its web page.")
    if (kind === "icloud") return qsTr("iCloud Drive keeps deleted files 30 days in Recently Deleted on icloud.com.")
    return qsTr("This server has no bin: deleting removes files at once.")
}
