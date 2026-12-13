.pragma library
.import "PagesStart.js" as Start
.import "PagesFiles.js" as Files
.import "PagesApps.js" as Apps
.import "PagesNet.js" as Net
.import "PagesLook.js" as Look
.import "PagesMedia.js" as Media
.import "PagesSafe.js" as Safe
.import "PagesFix.js" as Fix

// Ferrix Help's pages, one list for everything that uses them: the Help app
// (src/help/app), the professor's card in the top bar (ProfessorPanel.qml),
// "Show me on my screen" and Files' guide (src/shell/guide.h). One question a
// page, three steps at most, each with a picture of the place. Keep every
// line true when the thing it describes changes: src/help/tests/check.mjs
// looks each label up in the program it belongs to.
//
// A page, in Pages<Topic>.js:
//   id     short name, never changed ("phone-file")
//   q      the question, as the list shows it: a thing to do ("Send a file to a phone")
//   words  how else people ask for it, without q's own words
//   sure   words that mean this page even among others nobody knows ("install spotify")
//   steps  [{ t: what to do, at: the place }]; a step without "at" keeps the picture before it
//   note   one thing worth knowing
//   say    all of it in one line, for his card
//   open   what the card's button opens: { page } a Control Panel page · { app } ·
//          { panel } one of the top bar's panels · { search: true } · null
//   label  the button's words, "" without one
//   about  what F1 and the question marks show this page for: app ids
//          ("org.ferrix.Files") and Control Panel pages ("page:displays")
//   also   ids of two pages to see too
//
// A place ("at") is what the picture shows and what his pen goes around:
//   { bar: "start" | "over" | "app" | "signs" | "clock" | "face" | "power" }
//   { dock: "org.ferrix.Store" | "trash" | "all" }
//   { start: "disk", hit: "Disks", icon: "org.ferrix.DiskUsage" }   the start menu, those letters typed
//   { quick: "Cast" }                     a switch in the quick panel, by its label
//   { cp: "displays" }                    a tile on Control Panel's first page, by its id (Items.js)
//   { page: "displays", rows: [[title, line under it, control]…], n: 0, find: ["Bigger"] }
//          a Control Panel page. rows: up to four for the picture; control: "sw" a switch that's
//          off, "on" one that's on, "" nothing, else a button's words. n: the row that's marked.
//          find: the words on the real thing, as the page's QML has them, most exact first.
//   { files: "menu", item: "Rename…", on: "doc" | "pic" | "tab" | "exe" | "dir" | "room" }
//          Files with the menu open on a letter, a picture, a table, a program, a folder or an empty place
//   { files: "item", on: "exe" }          a file in Files
//   { files: "trash", item: "Put Back" }  the Trash with a file's menu open
//   { files: "side", item: "Trash" }      a place in Files' sidebar
//   { files: "tool", item: "Search" }     something in Files' toolbar
//   { app: "org.ferrix.Notes", tools: ["Format", "Export"], n: 1, find: ["Export"], body: "text" }
//          an app's window: up to five things from its toolbar and what's under it: "text", "list",
//          "grid", "table", "picture", "page", "calendar", "chat", "blank"; or rows and n as a page has
//   { over: "Notes" }                     all windows side by side, one marked
//   { snap: "left" }                      a window taken to the screen's edge
//   { keys: ["Super", "V"] }              keys pressed together

var topics = [
    { id: "start", name: "Getting around", line: "Menus, windows, shortcuts", icon: "allapps", pages: Start.pages },
    { id: "files", name: "Files and folders", line: "Find, send, undo, back up", icon: "org.ferrix.Files", pages: Files.pages },
    { id: "apps", name: "Apps", line: "Add, remove, Windows programs", icon: "org.ferrix.Store", pages: Apps.pages },
    { id: "net", name: "Internet and devices", line: "Wi-Fi, printers, phones", icon: "cp:network", pages: Net.pages },
    { id: "look", name: "Screen and comfort", line: "Text size, looks, quiet time", icon: "cp:appearance", pages: Look.pages },
    { id: "media", name: "Pictures and sound", line: "Screenshots, recording, speakers", icon: "org.ferrix.Pictures", pages: Media.pages },
    { id: "safe", name: "Passwords and people", line: "Accounts, locking, sharing", icon: "cp:security", pages: Safe.pages },
    { id: "fix", name: "When something’s wrong", line: "Stuck apps, updates, going back", icon: "cp:updates", pages: Fix.pages }
]

// Help's first page offers these before anything is typed
var starters = ["install", "phone-file", "bigger", "lost"]

var list = []
var index = {}
topics.forEach(function (tp) { tp.pages.forEach(function (p) { p.topic = tp.id; list.push(p); index[p.id] = p }) })

function byId(id) { return index[id] || null }
function topic(id) { for (var i = 0; i < topics.length; ++i) if (topics[i].id === id) return topics[i]; return null }
/** The pages about an app ("org.ferrix.Files") or a Control Panel page ("page:displays"), the most about it first. */
function about(what) {
    what = String(what)
    if (what.indexOf("page:") === 0) what = what.split("/")[0]
    return list.map(function (p) { return { p: p, at: (p.about || []).indexOf(what) } })
               .filter(function (x) { return x.at >= 0 })
               .sort(function (a, b) { return a.at - b.at }).map(function (x) { return x.p })
}
/** The steps "Show me on my screen" can point at (a place, not keys). */
function shown(p) { return p.steps.map(function (s, i) { return s.at && !s.at.keys ? i : -1 }).filter(function (i) { return i >= 0 }) }

// ---- finding a page in plain words ----
var small = ("a an the my me i you your it its is are be do does did how to can could would should will what whats where when why which who " +
             "on in of for from with at by and or this that these please want need like help into about so if am t s get make").split(" ")
function words(text) {
    return String(text).toLowerCase().replace(/wi-fi/g, "wifi").replace(/e-?mail/g, "mail").replace(/[’']/g, "").split(/[^a-z0-9]+/).filter(function (w) { return w.length > 0 })
}
function meant(text) {
    var all = words(text), w = all.filter(function (x) { return small.indexOf(x) < 0 })
    return w.length ? w : all
}
// The word begins with what's typed, or is nearly it ("printing", "printer")
function near(have, typed) {
    if (have === typed) return 1
    if (have.indexOf(typed) === 0) return 0.9
    return typed.length > 4 && have.length > 3 && typed.indexOf(have.slice(0, Math.max(4, have.length - 2))) === 0 ? 0.4 : 0
}
var known = null
function wordsOf(p) {
    return { q: words(p.q), w: words(p.words), s: words(p.say).concat(words(p.note)), k: words(p.sure || "") }
}
/** Pages for what's typed, the best first, at most `limit` (7). */
function find(text, limit) {
    var want = meant(text)
    if (!want.length) return []
    if (!known) known = list.map(wordsOf)
    var hit = want.map(function (x) {
        return known.map(function (k) {
            function m(l) { return l.reduce(function (n, y) { return Math.max(n, near(y, x)) }, 0) }
            return Math.max(2 * m(k.q), 1.4 * m(k.w), 0.5 * m(k.s)) + (k.k.indexOf(x) >= 0 ? 1 : 0)
        })
    })
    // A word few pages have says more
    var rare = hit.map(function (r) { return 1 / Math.sqrt(Math.max(1, r.filter(Boolean).length)) })
    var out = []
    for (var i = 0; i < list.length; ++i) {
        var n = 0, s = 0
        for (var j = 0; j < want.length; ++j) if (hit[j][i]) { ++n; s += hit[j][i] * rare[j] }
        if (n / want.length >= 0.5) out.push({ p: list[i], s: s * (0.6 + 0.4 * n / want.length) - i * 1e-6 })
    }
    return out.sort(function (a, b) { return b.s - a.s }).slice(0, limit || 7).map(function (x) { return x.p })
}
