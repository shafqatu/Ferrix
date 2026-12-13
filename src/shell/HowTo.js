.pragma library
.import "SearchSettings.js" as Settings
.import "CpItems.js" as CpItems
.import "help/Pages.js" as Pages

// What the professor knows by heart (ProfessorPanel.qml): the pages of Ferrix
// Help (src/help/pages, where each is written once), in one line to do (say),
// one line worth knowing (note), and a button that opens the place (open).
// They are answered at once, with the built-in assistant on or off; it gets
// the questions these don't cover.

// The ones on his card before anything is typed
var first = ["install", "printer", "phone-file", "bigger"]
var list = Pages.list

var small = ("a an the my me i you your it its is are be do does did how to can could would should will what whats where when why which who " +
             "on in of for from with at by and or this that these please want need like help into about out so if am not t s").split(" ")

function words(text) {
    return String(text).toLowerCase().replace(/wi-fi/g, "wifi").replace(/[’']/g, "").split(/[^a-z0-9]+/).filter(function (w) { return w.length > 0 })
}
function content(text) { return words(text).filter(function (w) { return small.indexOf(w) < 0 }) }

// "printing" and "printer" both mean print: the same beginning is enough for longer words
function same(a, b) {
    if (a === b) return true
    if (a.length < 4 || b.length < 4) return false
    var n = Math.min(a.length, b.length)
    if (a.slice(0, n) === b.slice(0, n)) return true
    var k = Math.max(5, n - 2)
    return n >= 5 && a.slice(0, k) === b.slice(0, k)
}

// The how-to a question is about, or null. Most of the question's own words
// have to be among the how-to's: a question about something else goes to the
// assistant rather than to a near miss.
function answer(question) {
    var want = content(question)
    if (!want.length) return null
    var best = null, score = 0
    for (var i = 0; i < list.length; ++i) {
        var have = content(list[i].q), also = words(list[i].words), s = 0, hit = 0
        for (var j = 0; j < want.length; ++j) {
            var w = want[j]
            if (have.indexOf(w) >= 0) { s += 1.5; ++hit }
            else if (have.some(function (h) { return same(w, h) })) { s += 1.3; ++hit }
            else if (also.some(function (h) { return same(w, h) })) { s += 1; ++hit }
        }
        var share = hit / want.length
        if (share < 0.7 || (hit < 2 && want.length > 1)) continue
        // (one word alone is a question too: "printer")
        s = s * share - have.length * 0.01
        if (s > score) { score = s; best = list[i] }
    }
    if (best) return best
    for (var k = 0; k < list.length; ++k)
        if (list[k].sure && words(list[k].sure).some(function (h) { return want.indexOf(h) >= 0 })) return list[k]
    return null
}

function byId(id) { return Pages.byId(id) }
function starters() { return first.map(byId).filter(Boolean) }
// Has a place he can ring on the screen ("Show me")
function canShow(p) { return !!p && p.steps !== undefined && Pages.shown(p).length > 0 }

// A Control Panel page for the words, when nothing else answers, with what it's for
function page(question) {
    var p = nearest(question)
    if (!p) return null
    var it = p.inPlace ? null : CpItems.byId(p.id)
    return { label: p.label, page: p.page, app: p.app, detail: it && it.long ? it.long : p.detail }
}
function nearest(question) {
    var all = Settings.find(content(question).join(" "), 1)
    if (all.length) return all[0]
    // Else the page whose name has one of the words, or that knows half of them
    var want = content(question), best = null, top = 0
    for (var i = 0; i < want.length; ++i) {
        if (want[i].length < 4) continue
        var found = Settings.find(want[i], 3)
        for (var j = 0; j < found.length; ++j) {
            var f = found[j], named = f.score >= 20
            if (!named && f.inPlace) continue
            var hits = want.filter(function (w) { return Settings.find(w, 12).some(function (g) { return g.id === f.id }) }).length
            if (!named && hits * 2 < want.length) continue
            if (f.score + hits * 10 > top) { top = f.score + hits * 10; best = f }
        }
    }
    return best
}
