.pragma library
.import "CpItems.js" as CpItems

// Settings the search box finds (canvas board Search, "Settings, working in
// place"): every Control Panel page (Control Panel's own list, Items.js,
// built into the shell as CpItems.js) and the switches that work right in
// the box's preview. A switch here changes at once, as in Control Panel;
// anything that needs the administrator's password opens its page instead.
//
// inPlace: what the preview's switch is
//   night    Shell.nightLight          dark     Shell.dark
//   dnd      Notifications.doNotDisturb
//   wifi     Network.powered           bt       Bluetooth.powered
//   motion   Shell.reduceMotion

var inPlace = [
    { id: "night", label: "Night light", detail: "Displays · warmer colours after sunset", page: "displays", where: "Control Panel › Displays",
      words: "night light warm warmer colours colors blue light evening sunset eyes", icon: "displays" },
    { id: "dark", label: "Dark look", detail: "Appearance · every look has one", page: "appearance", where: "Control Panel › Appearance",
      words: "dark night mode theme black look appearance", icon: "appearance" },
    { id: "dnd", label: "Do Not Disturb", detail: "Notifications · quiet banners and sounds", page: "notifications", where: "Control Panel › Notifications",
      words: "do not disturb dnd quiet focus silence notifications night", icon: "notifications" },
    { id: "wifi", label: "Wi-Fi", detail: "Network · on or off", page: "network", where: "Control Panel › Network",
      words: "wifi wi-fi wireless wlan internet network", icon: "network" },
    { id: "bt", label: "Bluetooth", detail: "Bluetooth · on or off", page: "bluetooth", where: "Control Panel › Bluetooth",
      words: "bluetooth headphones pair wireless", icon: "bluetooth" },
    { id: "motion", label: "Reduce motion", detail: "Appearance · fewer animations", page: "appearance", where: "Control Panel › Appearance",
      words: "reduce motion animations animation accessibility", icon: "appearance" }
]

// The words of a text, as search compares them: with fold (Say.fold, given by
// SearchView) Urdu, Pashto and Arabic words stay words and their letter forms
// match; letters from U+00C0 on are word letters, punctuation splits
var currentFold = null
function words(text) {
    var t = currentFold ? currentFold(text) : text.toLowerCase()
    return t.replace(/[-'’]/g, "").split(/[^0-9a-z\u00C0-\u1FFF\u3040-\uFFEF]+|[\u060C\u061B\u061F\u06D4]/)
            .filter(function (w) { return w.length > 0 })
}

// How well the words match (0: not at all); the label counts most
function score(label, more, want) {
    if (!want.length) return 0
    var l = words(label), m = words(more)
    var s = 0
    for (var i = 0; i < want.length; ++i) {
        var w = want[i], hit = 0
        for (var j = 0; j < l.length; ++j) if (l[j].indexOf(w) === 0) { hit = j === 0 ? 30 : 20; break }
        if (!hit) for (var k = 0; k < m.length; ++k) if (m[k].indexOf(w) === 0) { hit = 6; break }
        if (!hit) return 0
        s += hit
    }
    return s
}

// Settings for the words typed: in-place switches first, then pages
function find(text, limit, fold) {
    currentFold = fold || null
    var want = words(text)
    if (!want.length) return []
    var out = []
    for (var i = 0; i < inPlace.length; ++i) {
        var it = inPlace[i]
        var s = score(it.label, it.detail + " " + it.words, want)
        if (s > 0) out.push({ kind: "setting", id: it.id, label: it.label, detail: it.detail, page: it.page, where: it.where, inPlace: it.id, icon: it.icon, score: s + 4 })
    }
    for (var p = 0; p < CpItems.items.length; ++p) {
        var c = CpItems.items[p]
        var t = score(c.label, c.desc + " " + (c.long || "") + " " + (CpItems.keywords[c.id] || ""), want)
        if (t > 0) out.push({ kind: "setting", id: c.id, label: c.label, detail: c.desc, page: c.app ? "" : c.id, app: c.app || "",
                              where: "Control Panel › " + c.group, inPlace: "", icon: c.id, score: t })
    }
    out.sort(function (a, b) { return b.score - a.score })
    return out.slice(0, limit || 4)
}

function count() { return inPlace.length + CpItems.items.length }
