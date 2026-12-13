import QtQuick
import Ferrix.Ui
import Ferrix.Shell
import "SearchSettings.js" as SearchSettings

// The launcher in search (canvas board Search): everything in one list on
// the left (a top hit, files by name, files by what's in them, apps,
// settings, a sum, Mail), and a preview of the one picked on the right; with
// nothing typed, recent things. Files come from Ferrix's own index
// (ferrix-search, through Search); apps and settings from the shell itself.
// Arrows move, Enter opens, Ctrl+Enter shows a file in Files, Tab narrows the
// search down (or hands the words to Ask Professor when that row shows).
Item {
    id: sv
    property var launcher: null
    readonly property var t: Theme.t
    readonly property bool mono: t.style === "mono"
    readonly property string query: launcher ? launcher.query.trim() : ""
    readonly property string fullQuery: launcher ? launcher.fullQuery : ""
    property int selected: 0
    property bool filtersOpen: false
    readonly property var settingsOn: (Search.status.settings || {}).find || {}
    readonly property bool findsApps: settingsOn.apps !== false
    readonly property bool findsSettings: settingsOn.settings !== false
    readonly property bool empty: query === "" && (!launcher || launcher.pickedChips.length === 0)

    // ---- rows ----------------------------------------------------------------------------
    readonly property var rows: buildRows()
    readonly property var current: rows[selected] && rows[selected].kind !== "header" ? rows[selected] : null
    onRowsChanged: { selected = firstSelectable(0, 1); }
    onCurrentChanged: loadPreview()
    function loadPreview() {
        const c = current
        if (c && (c.kind === "file" || c.kind === "inside")) Search.loadPreview(c.path, sv.fullQuery)
        else Search.loadPreview("", "")
    }

    function appMatches(q) {
        if (!findsApps || q === "") return []
        // As search compares text (Say.fold): no capitals or accents, Arabic and
        // Urdu letter forms alike, vowel marks left out
        const ql = Say.fold(q), starts = [], contains = []
        for (const a of Shell.apps) {
            const name = Say.fold(a.name)
            if (name.startsWith(ql) || name.split(/\s+/).some(w => w.startsWith(ql))) starts.push(a)
            else if (name.indexOf(ql) >= 0 || Say.fold(a.comment || "").indexOf(ql) >= 0) contains.push(a)
        }
        return starts.concat(contains)
    }
    function header(label, more, count) { return { kind: "header", label: label, more: more || "", count: count || 0 } }
    function buildRows() {
        const out = []
        const r = Search.results || {}
        if (empty) {
            const rec = Search.recent || {}
            if ((rec.files || []).length) { out.push(header(qsTr("Recent files"))); for (const f of rec.files) out.push(Object.assign({}, f, { kind: "file", label: f.kind, recent: true })) }
            const apps = (rec.apps || []).map(x => Shell.apps.find(a => a.id === x.key)).filter(a => !!a)
            if (apps.length) { out.push(header(qsTr("Recent apps"))); for (const a of apps.slice(0, 3)) out.push({ kind: "app", app: a, detail: qsTr("Opened %1").arg(sv.when((rec.apps.find(x => x.key === a.id) || {}).at)) }) }
            if ((rec.settings || []).length) {
                out.push(header(qsTr("Recent settings")))
                for (const s of rec.settings.slice(0, 2)) {
                    const found = SearchSettings.find(s.title, 1)[0]
                    out.push(found ? Object.assign({}, found, { detail: s.detail || found.detail }) : { kind: "setting", id: s.key, label: s.title, detail: s.detail, page: s.key, where: "Control Panel", inPlace: "" })
                }
            }
            return out
        }
        if (launcher && launcher.askShown) out.push({ kind: "ask" })
        if (r.sum) { out.push(header(qsTr("Sum"))); out.push(Object.assign({ kind: "sum" }, r.sum)) }
        const kinds = (launcher ? launcher.pickedKinds : [])
        const onlyFiles = kinds.length > 0 && !kinds.includes("app") && !kinds.includes("setting")
        const apps = onlyFiles ? [] : appMatches(query).slice(0, 4)
        const settings = onlyFiles || !findsSettings ? [] : SearchSettings.find(query, 4, Say.fold)
        const files = (r.files || []).map(f => Object.assign({}, f, { kind: "file", label: f.kind }))
        const inside = (r.inside || []).map(f => Object.assign({}, f, { kind: "inside", label: f.kind }))
        const drives = (r.drives || []).map(f => Object.assign({}, f, { kind: "file", label: f.kind, drive: true }))
        // The top hit: an app whose name starts so, a file named so, a setting, else what's inside
        let top = null
        const ql = Say.fold(query)
        // ("clocks" is Ferrix Clocks: nobody types its family name)
        const starts = name => Say.fold(name).startsWith(ql) || Say.fold(name).replace(/^ferrix /, "").startsWith(ql)
        if (apps.length && starts(apps[0].name) && ql.length > 0) top = { kind: "app", app: apps.shift() }
        else if (files.length && (files[0].score || 0) >= 100) top = files.shift()
        else if (settings.length && settings[0].score >= 30) top = settings.shift()
        else if (files.length) top = files.shift()
        else if (apps.length) top = { kind: "app", app: apps.shift() }
        else if (inside.length) top = inside.shift()
        else if (settings.length) top = settings.shift()
        if (top) { out.push(header(qsTr("Top hit"))); out.push(top) }
        if (files.length) { out.push(header(qsTr("Files"), (r.filesTotal || 0) > files.length + 1 ? qsTr("All %1 ›").arg(r.filesTotal) : "", r.filesTotal)); for (const f of files) out.push(f) }
        if (inside.length) { out.push(header(qsTr("Inside files"), (r.insideTotal || 0) > inside.length + 1 ? qsTr("All %1 ›").arg(r.insideTotal) : "", r.insideTotal)); for (const f of inside) out.push(f) }
        if (drives.length) { out.push(header(qsTr("On drives"))); for (const f of drives) out.push(f) }
        if (apps.length) { out.push(header(qsTr("Apps"))); for (const a of apps) out.push({ kind: "app", app: a }) }
        if (settings.length) { out.push(header(qsTr("Settings"))); for (const s of settings) out.push(s) }
        const found = out.some(x => x.kind !== "header" && x.kind !== "ask")
        if (!found && r.suggestion) {
            out.push(header(qsTr("Did you mean")))
            out.push({ kind: "suggest", text: r.suggestion.text, count: r.suggestion.count })
        }
        if (query !== "") {
            out.push(header(qsTr("Elsewhere")))
            out.push({ kind: "mail", text: query })
        }
        if (!found && (r.notSearched || []).length) {
            out.push(header(qsTr("Not searched")))
            for (const n of r.notSearched) out.push({ kind: "notsearched", what: n.kind, title: n.title, detail: n.detail, label: n.label || "" })
        }
        return out
    }
    function firstSelectable(from, step) {
        for (let i = from; i >= 0 && i < rows.length; i += step) if (rows[i].kind !== "header") return i
        return Math.max(0, Math.min(rows.length - 1, from))
    }
    function move(step) {
        const next = firstSelectable(selected + step, step)
        if (next >= 0 && next < rows.length && rows[next].kind !== "header") selected = next
        list.positionViewAtIndex(selected, ListView.Contain)
    }

    // ---- what Enter and Ctrl+Enter do ----------------------------------------------------------
    function activate(row, alt) {
        if (!row) return
        switch (row.kind) {
        case "file": case "inside":
            if (alt) Search.showInFiles(row.path)
            else Search.openFile(row.path, row.kind === "inside" ? sv.fullQuery : "")
            Shell.closePanels(); break
        case "app":
            Search.noteUsed("app", row.app.id, row.app.name, "")
            Shell.launch(row.app.id); Shell.closePanels(); break
        case "setting":
            Search.noteUsed("setting", row.id, row.label, row.detail || "")
            if (row.inPlace && !alt) { toggleInPlace(row.inPlace); break }
            if (row.app) Shell.launch(row.app)
            else Shell.openSettingsPage(row.page)
            Shell.closePanels(); break
        case "sum":
            if (row.refused) break
            if (alt) { Search.openCalculator(row.expr); Shell.closePanels() }
            else { Search.copy(row.copy || row.result); launcher.flash(qsTr("Copied %1").arg(row.copy || row.result)) }
            break
        case "mail": Search.searchMail(row.text); Shell.closePanels(); break
        case "suggest": launcher.typeText(row.text); break
        case "notsearched":
            // Left out: Control Panel › Search; a locked drive: Files unlocks it
            if (row.what === "leftOut") { Shell.openSettingsPage("search"); Shell.closePanels() }
            else if (row.what === "locked") { Shell.launch("org.ferrix.Files"); Shell.closePanels() }
            break
        case "ask": launcher.askFerrix(); break
        }
    }
    function inPlaceValue(id) {
        switch (id) {
        case "night": return Shell.nightLight
        case "dark": return Shell.dark
        case "dnd": return Notifications.doNotDisturb
        case "wifi": return Network.powered
        case "bt": return Bluetooth.powered
        case "motion": return Shell.reduceMotion
        }
        return false
    }
    function toggleInPlace(id) {
        switch (id) {
        case "night": Shell.nightLight = !Shell.nightLight; break
        case "dark": Shell.dark = !Shell.dark; break
        case "dnd": Notifications.doNotDisturb = !Notifications.doNotDisturb; break
        case "wifi": Network.setPowered(!Network.powered); break
        case "bt": Bluetooth.setPowered(!Bluetooth.powered); break
        case "motion": Shell.reduceMotion = !Shell.reduceMotion; break
        }
    }

    // ---- words and times -------------------------------------------------------------------------
    function when(secs) {
        if (!secs) return ""
        const d = new Date(secs * 1000), now = new Date()
        const day = 86400000
        const midnight = new Date(now.getFullYear(), now.getMonth(), now.getDate()).getTime()
        if (d.getTime() >= midnight) return Say.date(d, "HH:mm")
        if (d.getTime() >= midnight - day) return qsTr("yesterday")
        if (d.getFullYear() === now.getFullYear()) return Say.date(d, "d MMM")
        return Say.date(d, "d MMM yyyy")
    }
    function size(bytes) {
        if (bytes === undefined || bytes === null) return ""
        if (bytes < 1024) return qsTr("%1 bytes").arg(bytes)
        if (bytes < 1024 * 1024) return qsTr("%1 KB").arg(Math.round(bytes / 1024))
        if (bytes < 1024 * 1024 * 1024) return qsTr("%1 MB").arg((bytes / 1048576).toFixed(1))
        return qsTr("%1 GB").arg((bytes / 1073741824).toFixed(1))
    }
    function esc(s) { return String(s || "").replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;") }
    // Words found: \u0001…\u0002 from the index, or the typed words in a name
    function marked(s) {
        const on = mono ? "<b><u>" : "<span style=\"background-color:" + (t.dark ? "#78350F" : "#FDE68A") + "\">"
        const off = mono ? "</u></b>" : "</span>"
        return esc(s).replace(/\u0001/g, on).replace(/\u0002/g, off).replace(/\n/g, "<br>")
    }
    function markName(name) {
        const words = query.split(/\s+/).filter(w => w.length > 0)
        if (!words.length) return esc(name)
        // Where search found the words (Say.foldFind: كتاب marks کتاب, کتاب marks كِتَاب)
        const spans = Say.foldFind(name, words)
        let s = "", at = 0
        for (let i = 0; i + 1 < spans.length; i += 2) s += name.slice(at, spans[i]) + "\u0001" + name.slice(spans[i], spans[i + 1]) + "\u0002", at = spans[i + 1]
        s += name.slice(at)
        return marked(s)
    }

    // ---- the list ---------------------------------------------------------------------------------
    readonly property int listW: Math.round(width * 0.46)
    Rectangle {   // the line between the list and the preview
        x: sv.listW; y: 0; width: 1; height: footer.y
        color: sv.t.divider
    }
    ListView {
        id: list
        x: 0; y: 0
        width: sv.listW - 8
        height: footer.y - 6
        clip: true
        model: sv.rows
        currentIndex: sv.selected
        boundsBehavior: Flickable.StopAtBounds
        highlightFollowsCurrentItem: false
        delegate: SearchRow {
            width: list.width
            view: sv
            selected: index === sv.selected
            onPicked: { sv.selected = index }
            onOpened: (alt) => sv.activate(sv.rows[index], alt)
        }
        Text {
            anchors.centerIn: parent
            visible: sv.empty && sv.rows.length === 0
            width: parent.width - 40
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: Search.available ? qsTr("Type to search apps, settings, and your files by name and by what’s in them.")
                                   : qsTr("Type to search apps and settings. Search for files starts a moment after logging in.")
            color: sv.t.muted; font.family: sv.t.font; font.pixelSize: Theme.fs(12.5)
        }
    }

    // ---- the preview ------------------------------------------------------------------------------
    SearchPreview {
        id: preview
        x: sv.listW + 14; y: 0
        width: sv.width - x
        height: footer.y - 6
        view: sv
        row: sv.current
        visible: !sv.filtersOpen
    }
    SearchFilters {
        x: sv.listW + 14; y: 0
        width: sv.width - x
        height: footer.y - 6
        visible: sv.filtersOpen
        launcher: sv.launcher
    }

    // ---- what the keys do, and how the index is -----------------------------------------------------------
    Item {
        id: footer
        y: sv.height - 30; width: sv.width; height: 30
        Rectangle { width: parent.width; height: 1; color: sv.t.divider }
        Row {
            x: 2; anchors.verticalCenter: parent.verticalCenter; anchors.verticalCenterOffset: 2
            spacing: 14
            Repeater {
                model: {
                    const c = sv.current
                    if (c && c.kind === "sum") return [["Enter", qsTr("Copy")], ["Ctrl Enter", qsTr("Open in Calculator")], ["Esc", qsTr("Close")]]
                    if (c && c.kind === "setting") return [["↑↓", qsTr("Move")], ["Enter", c.inPlace ? qsTr("Switch it") : qsTr("Open its page")], ["Ctrl Enter", qsTr("Open its page")]]
                    if (launcher && launcher.askShown) return [["Tab", qsTr("Ask Professor")], ["↑↓", qsTr("Move")], ["Enter", qsTr("Open")]]
                    return [["↑↓", qsTr("Move")], ["Enter", qsTr("Open")], ["Ctrl Enter", qsTr("Show in Files")], ["Tab", qsTr("Filters")]]
                }
                delegate: Row {
                    required property var modelData
                    spacing: 5
                    Rectangle {
                        width: keyText.implicitWidth + 10; height: 17
                        radius: sv.t.popRadius > 0 ? 4 : 0
                        color: "transparent"; border.width: 1; border.color: sv.t.divider
                        Text { id: keyText; anchors.centerIn: parent; text: modelData[0]; color: sv.t.muted; font.family: sv.t.font; font.pixelSize: Theme.fs(10) }
                    }
                    Text { anchors.verticalCenter: parent.verticalCenter; text: modelData[1]; color: sv.t.muted; font.family: sv.t.font; font.pixelSize: Theme.fs(11) }
                }
            }
        }
        Row {
            anchors.right: parent.right; anchors.rightMargin: 2
            anchors.verticalCenter: parent.verticalCenter; anchors.verticalCenterOffset: 2
            spacing: 6
            readonly property var st: Search.status || {}
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width: 7; height: 7; radius: 3.5
                color: !Search.available ? sv.t.muted : (parent.st.state === "ready" ? (sv.mono ? "#000000" : "#16A34A")
                                                        : parent.st.state === "paused" || parent.st.state === "off" ? sv.t.muted : (sv.mono ? "#000000" : "#D97706"))
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: {
                    const st = parent.st
                    if (!Search.available) return qsTr("Search for files is starting")
                    if (st.state === "off") return qsTr("Search for files is off")
                    const n = Number(st.files || 0).toLocaleString(Qt.locale(), "f", 0)
                    if (st.state === "paused") return qsTr("%1 · %2 files").arg(st.reason || qsTr("Paused")).arg(n)
                    if (st.state === "first") return qsTr("First look · %1 files so far").arg(n)
                    if (st.state === "reading" || st.state === "looking") return qsTr("Reading new files · %1 to go").arg(Number(st.waiting || 0).toLocaleString(Qt.locale(), "f", 0))
                    return qsTr("Up to date · %1 files").arg(n)
                }
                color: sv.t.muted; font.family: sv.t.font; font.pixelSize: Theme.fs(11)
            }
        }
    }
}
