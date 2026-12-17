import QtQuick
import Ferrix.Ui
import Ferrix.Shell
import "HowTo.js" as HowTo
import "ProfessorFacts.js" as Facts

// The professor's card under his face in the top bar: one helper (16 Dec 2026,
// "the AI and Ask Professor are kind of mixed"). He answers, knows Ferrix and
// does what he's asked:
//
//   - With the AI on, a question goes to it with what Ferrix looked up first
//     (ProfessorFacts.js: Ferrix Help's pages; AiClient: the settings now;
//     ferrix-aid: the Control Panel pages and apps it's about). A plain
//     how-to question he knows by heart (HowTo.js) is answered at once.
//   - Asked to do something, ferrix-aid picks it from Ferrix's own list and
//     he does it at once (Acts, professoracts.h), each thing with a tick and
//     an Undo; anything that can't be undone asks first (the shell's own
//     question); passwords, protections and commands he never touches.
//   - The card and the Ask Professor window are one conversation
//     (professorchat.h): "Open in a window" carries on.
//   - What the AI is doing, Stop, Pause and Sleep are in his ⋯ menu; his
//     face in the bar has a ring while he works (TopBar.qml).
//
// The card is one size from the start: a shown surface isn't resized
// (Popup.qml). The conversation scrolls.
Item {
    id: panel
    objectName: "professorPanel"        // (pictures ask it something: main.cpp)
    readonly property var t: Theme.t
    readonly property bool mono: t.style === "mono"
    readonly property bool open: Shell.openPanel === "professor"
    readonly property real radius: Math.min(10, Math.max(0, t.popRadius) * 1.4)
    width: 460
    height: 600

    // ---- the AI's state ----
    readonly property var s: Ai.status
    readonly property string aiState: !Ai.present ? "absent" : !Ai.on ? "off" : (s.state || "off")
    readonly property bool canAsk: Ai.present && Ai.on && ["asleep", "ready", "working", "starting", "broken"].includes(aiState)
    readonly property string modelName: {
        for (const m of (s.models || [])) if (m.id === s.model) return m.name
        return ""
    }
    readonly property bool busy: aiId !== ""
    readonly property string stateWords: {
        if (busy) return aiState === "starting" ? qsTr("Waking up…") : qsTr("Thinking…")
        switch (aiState) {
        case "absent": return qsTr("Answers from Ferrix Help")
        case "off": return qsTr("Answers from Ferrix Help · the AI is off")
        case "nomodel": return qsTr("Answers from Ferrix Help · no AI model yet")
        case "working": return qsTr("Busy with %1").arg((s.working || {}).source || qsTr("another question"))
        case "starting": return qsTr("Waking up…")
        case "ready": return qsTr("Ready, on this computer")
        case "asleep": return qsTr("Asleep · wakes when you ask")
        case "paused": {
            void Shell.timeText   // once a minute
            const min = Math.max(1, Math.ceil(((s.pausedUntil || 0) - Date.now() / 1000) / 60))
            return (s.pausedUntil || 0) > 0 ? qsTr("Paused for %1 min · Help still answers").arg(min) : qsTr("Paused · Help still answers")
        }
        case "broken": return qsTr("Couldn’t start last time · asking tries again")
        }
        return ""
    }

    // ---- the conversation (professorchat.h) ----
    property var turns: []
    property string convId: ""
    property double savedAt: 0
    property string aiId: ""
    property int asking: -1          // the turn being answered
    property double started: 0
    property bool menuOpen: false

    onOpenChanged: {
        menuOpen = false
        if (open) { load(); focusSoon.restart(); bottomSoon.restart() }
    }
    Timer { id: focusSoon; interval: 60; onTriggered: field.input.forceActiveFocus() }
    Timer { id: bottomSoon; interval: 30; onTriggered: view.toBottom() }

    function newId() { return Date.now().toString(36) + Math.floor(Math.random() * 1e6).toString(36) }
    function setTurn(i, patch) {
        if (i < 0 || i >= turns.length) return
        const list = turns.slice()
        list[i] = Object.assign({}, list[i], patch)
        turns = list
    }
    function setDid(i, j, patch) {
        if (i < 0 || i >= turns.length) return
        const did = (turns[i].did || []).slice()
        if (j < 0 || j >= did.length) return
        did[j] = Object.assign({}, did[j], patch)
        setTurn(i, { did: did })
    }
    // What's kept: settled turns only, as the window reads them
    function save() {
        if (convId === "") convId = newId()
        savedAt = Date.now()
        Acts.saveConversation({ id: convId, at: savedAt, from: "card",
                                turns: turns.filter(x => x.state !== "think" && !x.failedAi).map(x => ({ q: x.q, a: x.a, help: x.help || "", src: x.src || "",
                                                                                          model: x.model || "", at: x.at, fromAi: !!x.fromAi,
                                                                                          did: (x.did || []).filter(d => d.state === "done" || d.state === "undone"),
                                                                                          buttons: x.buttons || [], place: x.place || null, placeLabel: x.placeLabel || "",
                                                                                          paint: !!x.paint, paintNow: !!x.paintNow })) })
    }
    // The window may have carried it on since
    function load() {
        if (busy) return
        const c = Acts.conversation()
        if (!c.at || c.at <= savedAt) return
        convId = c.id || ""
        savedAt = c.at
        turns = (c.turns || []).map(x => Object.assign({ state: "answer" }, x))
    }
    function fresh() {
        stopAi()
        turns = []
        convId = newId()
        save()
        menuOpen = false
        focusSoon.restart()
    }

    // English questions that ask how, where or what: Help's page answers them at
    // once. Anything else (an order, another language) goes to the AI when it's on.
    function howQuestion(q) { return /^\s*(how|where|what|why|which|can i|could i|do i|should i|is there|are there)\b/i.test(q) }

    function ask(text) {
        const q = String(text).trim()
        if (q === "") return
        menuOpen = false
        field.text = ""
        stopAi()
        const h = HowTo.answer(q)
        turns = turns.concat([{ q: q, a: "", state: "think", at: Date.now(), did: [], buttons: [] }])
        const i = turns.length - 1
        bottomSoon.restart()
        if (h && (!canAsk || howQuestion(q))) { tell(i, h); return }
        if (canAsk) { askAi(i); return }
        fallBack(i)
    }
    // One of the everyday things on his card: its page of Help
    function tellPage(h) {
        stopAi()
        turns = turns.concat([{ q: h.q, a: "", state: "think", at: Date.now(), did: [], buttons: [] }])
        tell(turns.length - 1, h)
        bottomSoon.restart()
    }
    // A page of Help, at once
    function tell(i, h) {
        setTurn(i, { a: h.say + (h.note ? "\n" + h.note : ""), state: "answer", help: h.id, src: h.q, fromAi: false,
                     place: h.open, placeLabel: h.label, model: "" })
        save()
    }
    function fallBack(i, why) {
        const q = turns[i].q
        const p = HowTo.page(q)
        let a, place = null, label = ""
        if (p) {
            a = qsTr("%1 may be what you’re looking for.").arg(p.label) + (p.detail ? "\n" + p.detail : "")
            place = p.app ? { app: p.app } : { page: p.page }
            label = qsTr("Open %1").arg(p.label)
        } else if (Ai.present && !Ai.on) {
            a = qsTr("I don’t know that one by heart. The AI on this computer could answer it; it’s switched off.")
            place = { page: "ai" }; label = qsTr("Turn it on")
        } else {
            // The AI said why already ("…ask again, perhaps in other words"): no second telling
            a = why ? "" : qsTr("I don’t know that one. Try it in other words, or search for it.")
            place = { search: true }; label = qsTr("Open the search box")
        }
        setTurn(i, { a: (why ? why + (a ? "\n\n" : "") : "") + a, state: "answer", fromAi: false, place: place, placeLabel: label, failedAi: !!why && !p })
        save()
    }
    function go(place) {
        if (!place) return
        if (place.page) Shell.openSettingsPage(place.page)
        else if (place.panel) Shell.openPanel = place.panel
        else if (place.search) { Shell.closePanels(); Shell.openSearch() }
        else if (place.app) { Shell.closePanels(); Shell.launchOrFocus(place.app) }
    }

    // ---- the AI ----
    function stopAi() {
        if (aiId === "") return
        const id = aiId
        aiId = ""
        Ai.stop(id)
        if (asking >= 0 && asking < turns.length && turns[asking].state === "think")
            setTurn(asking, { state: "answer", a: plain(turns[asking].a) !== "" ? turns[asking].a : qsTr("Stopped."), stopped: true })
        asking = -1
    }
    function askAi(i) {
        const q = turns[i].q
        const looked = Facts.forQuestion(q)
        // The conversation so far, the newest six turns
        const messages = []
        for (let k = Math.max(0, i - 6); k < i; ++k) {
            const x = turns[k]
            if (!x.a) continue
            messages.push({ role: "user", content: x.q })
            messages.push({ role: "assistant", content: plain(x.a).slice(0, 1500) })
        }
        messages.push({ role: "user", content: q })
        setTurn(i, { fromAi: true, help: looked.help, src: looked.help !== "" ? Facts.page(looked.help).q : "", model: modelName })
        asking = i
        started = Date.now()
        aiId = Ai.ask({ source: "Professor", kind: "typed", purpose: "chat", handed: [], messages: messages,
                        facts: looked.facts, suggest: Ai.suggestCatalog() })
    }
    // Try again: in here, as the turn's row is made anew (and its button gone) by the first step
    // Paint it (the professor's pictures): painted in his window, where the
    // picture has room and Save, Open in Paint and Copy
    function paintInWindow(i) {
        setTurn(i, { paintNow: true })
        save()
        setTurn(i, { paintNow: false })
        Acts.openWindow()
    }
    function askAgain(i) {
        setTurn(i, { state: "think", a: "", why: "", help: "", src: "", place: null, placeLabel: "", retry: false, failedAi: false })
        askAi(i)
    }
    function plain(s) { return String(s || "").replace(/<think>[\s\S]*?(<\/think>|$)/g, "").trim() }

    // ---- doing things (Acts) ----
    function doIt(i, action) {
        const d = Ai.describe(action)
        const ticket = Acts.run(action)
        const row = { a: action, ticket: ticket, state: "pend", said: d.done || d.label || qsTr("Doing it…"), sub: d.sub || "", undo: null, why: "" }
        setTurn(i, { did: (turns[i].did || []).concat([row]) })
    }
    function undo(i, j) {
        const row = turns[i].did[j]
        if (!row.undo) return
        setDid(i, j, { ticket: Acts.run(row.undo), state: "undoing" })
    }
    function redo(i, j) {
        const row = turns[i].did[j]
        setDid(i, j, { ticket: Acts.run(row.a), state: "pend" })
    }
    Connections {
        target: Acts
        function onDone(ticket, r) {
            for (let i = 0; i < panel.turns.length; ++i) {
                const did = panel.turns[i].did || []
                for (let j = 0; j < did.length; ++j) {
                    if (did[j].ticket !== ticket) continue
                    const was = did[j].state
                    if (!r.ok) panel.setDid(i, j, { state: was === "undoing" ? "done" : "failed", why: r.why || qsTr("That didn’t work.") })
                    else if (was === "undoing") panel.setDid(i, j, { state: "undone", why: "" })
                    else panel.setDid(i, j, { state: "done", said: r.said || did[j].said, sub: r.sub || did[j].sub, undo: Object.keys(r.undo || {}).length ? r.undo : null, why: "" })
                    if (panel.turns[i].state !== "think") panel.save()
                    return
                }
            }
        }
    }
    Connections {
        target: Ai
        function onChose(id, picks) {
            if (id !== panel.aiId || panel.asking < 0) return
            for (const a of (picks.do || [])) panel.doIt(panel.asking, a)
        }
        function onToken(id, text) {
            if (id !== panel.aiId || panel.asking < 0) return
            panel.setTurn(panel.asking, { a: panel.turns[panel.asking].a + text })
            if (view.atEnd) bottomSoon.restart()
        }
        function onDone(id, r) {
            if (id !== panel.aiId) return
            const i = panel.asking
            panel.aiId = ""
            panel.asking = -1
            if (i < 0 || i >= panel.turns.length) return
            const words = panel.plain(r.text || panel.turns[i].a)
            if (words === "" && !(panel.turns[i].did || []).length) { panel.fallBack(i); return }
            const buttons = []
            for (const sg of (r.suggestions || [])) {
                const d = Ai.describe(sg)
                if (d && d.label) buttons.push({ s: sg, d: d })
            }
            panel.setTurn(i, { a: words, state: "answer", buttons: buttons, paint: !r.stopped && r.paint === true })
            if (!r.stopped && AiHistory.keepDays > 0)
                AiHistory.add({ source: "Professor", kind: "typed", question: panel.turns[i].q, handed: [], answer: words, model: r.model || Ai.status.model || "",
                                modelName: r.modelName || "", ms: r.ms !== undefined ? r.ms : Date.now() - panel.started, suggestions: r.suggestions || [] })
            panel.save()
            bottomSoon.restart()
        }
        function onFailed(id, why) {
            if (id !== panel.aiId) return
            const i = panel.asking
            panel.aiId = ""
            panel.asking = -1
            if (i < 0 || i >= panel.turns.length) return
            // What he knows by heart, if anything, under why the AI couldn't;
            // "Try again" asks the AI once more (not when something was done: twice)
            const retry = !(panel.turns[i].did || []).length
            const h = HowTo.answer(panel.turns[i].q)
            if (h) { panel.tell(i, h); panel.setTurn(i, { why: why, retry: retry }); panel.save(); return }
            panel.fallBack(i, why)
            panel.setTurn(i, { retry: retry })
            panel.save()
        }
    }

    // Ferrix Help's "Ask Professor", the launcher's row and Super+F1 hand him a question
    Connections {
        target: Guide
        function onAsked(q) {
            Shell.openPanel = "professor"
            if (q !== "") panel.ask(q)
        }
    }

    // ---- his face, his name, what he's doing, his menu ----
    Item {
        id: head
        width: parent.width
        height: 96
        Professor {
            x: 6; y: 6
            width: 86; height: 86
            active: panel.open
            move: panel.busy ? "thinking" : panel.turns.length === 0 ? "hello"
                : (panel.turns[panel.turns.length - 1].did || []).some(d => d.state === "done") ? "happy" : "idea"
            loop: panel.busy
            description: qsTr("The professor. Press to see his move again.")
        }
        Column {
            x: 100; anchors.verticalCenter: parent.verticalCenter
            width: parent.width - x - 80
            spacing: 3
            Text { text: qsTr("Professor"); color: panel.t.text; font.family: panel.t.font; font.pixelSize: Theme.fs(17); font.weight: Font.Bold }
            Row {
                spacing: 7
                width: parent.width
                Rectangle {
                    id: dot
                    anchors.verticalCenter: parent.verticalCenter
                    width: 8; height: 8; radius: panel.t.popRadius === 0 ? 0 : 4
                    color: panel.busy || panel.aiState === "starting" ? (panel.mono ? panel.t.text : Theme.c.accent)
                         : panel.aiState === "ready" ? AiLook.okInk : panel.aiState === "broken" ? "#D97706" : Qt.alpha(panel.t.muted, 0.6)
                    SequentialAnimation on opacity {
                        running: (panel.busy || panel.aiState === "starting") && panel.open && !Theme.reduceMotion
                        loops: Animation.Infinite
                        alwaysRunToEnd: true
                        NumberAnimation { to: 0.3; duration: 600 }
                        NumberAnimation { to: 1; duration: 600 }
                    }
                }
                Text {
                    width: parent.width - 15; elide: Text.ElideRight
                    text: panel.stateWords
                    color: panel.t.muted; font.family: panel.t.font; font.pixelSize: Theme.fs(13)
                }
            }
        }
        // ⋯: Stop, Pause, Sleep, a new conversation, past answers, his settings
        IconSquare {
            id: moreButton
            anchors.right: closeButton.left; anchors.rightMargin: 2; y: 8
            path: "M5 12h.01M12 12h.01M19 12h.01"
            weight: 3.4
            name: qsTr("More: Stop, Pause, Sleep, past answers, settings")
            on: panel.menuOpen
            onClicked: panel.menuOpen = !panel.menuOpen
        }
        IconSquare {
            id: closeButton
            anchors.right: parent.right; anchors.rightMargin: 6; y: 8
            path: "M6 6l12 12 M18 6L6 18"
            name: qsTr("Close")
            onClicked: Shell.closePanels()
        }
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: panel.mono ? panel.t.text : panel.t.divider }
    }

    // ---- the conversation ----
    Flickable {
        id: view
        anchors { top: head.bottom; bottom: foot.top; left: parent.left; right: parent.right }
        contentHeight: talk.implicitHeight + 24
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        readonly property bool atEnd: contentY >= contentHeight - height - 40
        function toBottom() { contentY = Math.max(0, contentHeight - height) }
        WheelHandler {
            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
            onWheel: (ev) => view.contentY = Math.max(0, Math.min(view.contentHeight - view.height, view.contentY - (ev.pixelDelta.y || ev.angleDelta.y / 2)))
        }
        Column {
            id: talk
            x: 14; y: 12
            width: view.width - 34
            spacing: 14

            // Nothing asked yet: what he does, and the everyday things
            Column {
                visible: panel.turns.length === 0
                width: parent.width
                spacing: 8
                Text {
                    width: parent.width; wrapMode: Text.Wrap
                    text: panel.canAsk ? qsTr("Ask me anything, or tell me what to do: “turn on night light”, “set a timer for 10 minutes”, “put the dock on the left”. I do it at once, and Undo is right there.")
                                       : qsTr("Ask me how to do something on Ferrix. I know Ferrix Help by heart.")
                    color: panel.t.text; font.family: panel.t.font; font.pixelSize: Theme.fs(14); lineHeight: 1.15
                }
                Repeater {
                    // (the last one opens Help itself: 120 pages, in the person's own words)
                    model: HowTo.starters().concat([{ q: qsTr("Everything else is in Ferrix Help"), help: true }])
                    delegate: Rectangle {
                        id: topic
                        required property var modelData
                        width: talk.width; height: 38
                        radius: Math.min(panel.t.pRadius, 7)
                        border.width: activeFocus ? 2 : 1
                        border.color: activeFocus ? Theme.c.accent : Theme.c.sBorder
                        gradient: Gradient { GradientStop { position: 0; color: Theme.c.sBg } GradientStop { position: 1; color: Theme.c.sBg2 } }
                        activeFocusOnTab: true
                        Accessible.role: Accessible.Button
                        Accessible.name: modelData.q
                        function go() { if (modelData.help) Guide.openHelp(""); else panel.tellPage(modelData) }
                        Keys.onReturnPressed: go()
                        Keys.onSpacePressed: go()
                        Rectangle { anchors.fill: parent; radius: parent.radius; color: topicMouse.pressed ? Qt.rgba(0, 0, 0, 0.12) : topicMouse.containsMouse ? Theme.c.hover : "transparent" }
                        Text { x: 14; anchors.verticalCenter: parent.verticalCenter; width: parent.width - 28; elide: Text.ElideRight; text: topic.modelData.q; color: Theme.c.sText; font.family: panel.t.font; font.pixelSize: Theme.fs(13.5) }
                        MouseArea { id: topicMouse; anchors.fill: parent; hoverEnabled: true; onClicked: topic.go() }
                    }
                }
            }

            Repeater {
                model: panel.turns
                delegate: Column {
                    id: turn
                    required property var modelData
                    required property int index
                    readonly property var it: modelData
                    readonly property bool thinking: it.state === "think"
                    // Something was done: the Help page and Show me are beside the point then
                    readonly property bool didSome: (it.did || []).some(d => d.state === "done" || d.state === "pend" || d.state === "undoing")
                    width: talk.width
                    spacing: 8

                    // What the person said
                    Item {
                        width: parent.width
                        height: bubble.height
                        Rectangle {
                            id: bubble
                            anchors.right: parent.right
                            width: Math.min(parent.width * 0.86, said.implicitWidth + 24)
                            height: said.height + 16
                            color: panel.mono ? "transparent" : Qt.alpha(panel.t.text, 0.07)
                            border.width: panel.mono ? 1 : 0
                            border.color: panel.t.text
                            radius: panel.radius + 2
                            bottomRightRadius: Math.min(3, radius)
                            Text {
                                id: said
                                x: 12; y: 8
                                width: Math.min(implicitWidth, turn.width * 0.86 - 24)
                                wrapMode: Text.Wrap; textFormat: Text.PlainText
                                text: turn.it.q
                                color: panel.t.text; font.family: panel.t.font; font.pixelSize: Theme.fs(14)
                            }
                        }
                    }

                    // His answer
                    Text {
                        width: parent.width; wrapMode: Text.Wrap; lineHeight: 1.15
                        textFormat: Text.PlainText
                        visible: text !== ""
                        text: turn.thinking && panel.plain(turn.it.a) === ""
                              ? ((turn.it.did || []).length ? qsTr("Done. A word about it…") : panel.aiState === "starting" ? qsTr("Waking up the AI…") : qsTr("Looking it up…"))
                              : panel.plain(turn.it.a).replace(/\*\*/g, "")
                        color: turn.thinking && panel.plain(turn.it.a) === "" ? panel.t.muted : panel.t.text
                        font.family: panel.t.font; font.pixelSize: Theme.fs(14)
                    }
                    // Why the AI couldn't, above what Help says
                    Text {
                        visible: !!turn.it.why
                        width: parent.width; wrapMode: Text.Wrap
                        text: turn.it.why || ""
                        color: panel.t.muted; font.family: panel.t.font; font.pixelSize: Theme.fs(12.5)
                    }

                    // Each thing done: a tick, what it is now, Undo
                    Repeater {
                        model: turn.it.did || []
                        delegate: Rectangle {
                            id: row
                            required property var modelData
                            required property int index
                            readonly property var d: modelData
                            readonly property bool good: d.state === "done"
                            width: turn.width
                            height: Math.max(46, rowText.implicitHeight + 16)
                            radius: panel.radius
                            color: good && !panel.mono ? Qt.alpha(AiLook.okInk, 0.09) : "transparent"
                            border.width: 1
                            border.color: panel.mono ? panel.t.text : d.state === "failed" ? Qt.alpha("#DC2626", 0.5) : panel.t.divider
                            opacity: d.state === "undone" ? 0.75 : 1
                            Rectangle {
                                id: tick
                                x: 10; anchors.verticalCenter: parent.verticalCenter
                                width: 22; height: 22; radius: panel.t.popRadius === 0 ? 0 : 11
                                color: row.good ? (panel.mono ? panel.t.text : AiLook.okInk) : row.d.state === "failed" ? "#DC2626"
                                     : row.d.state === "undone" ? Qt.alpha(panel.t.muted, 0.8) : "transparent"
                                border.width: row.d.state === "pend" || row.d.state === "undoing" ? 2 : 0
                                border.color: panel.t.muted
                                PathIcon {
                                    anchors.centerIn: parent; size: 14; lineWidth: 3
                                    visible: row.d.state !== "pend" && row.d.state !== "undoing"
                                    color: panel.mono && row.good ? panel.t.popSolid : "#FFFFFF"
                                    path: row.good ? "M5 12.5l4.5 4.5L19 7.5" : row.d.state === "failed" ? "M7 7l10 10 M17 7L7 17" : "M7 12h10"
                                }
                            }
                            Column {
                                id: rowText
                                x: 42; anchors.verticalCenter: parent.verticalCenter
                                width: parent.width - x - undoText.width - 22
                                spacing: 1
                                Text {
                                    width: parent.width; wrapMode: Text.Wrap
                                    text: row.d.said
                                    font.strikeout: row.d.state === "undone"
                                    color: row.d.state === "undone" ? panel.t.muted : panel.t.text
                                    font.family: panel.t.font; font.pixelSize: Theme.fs(13.5); font.weight: Font.DemiBold
                                }
                                Text {
                                    visible: text !== ""
                                    width: parent.width; wrapMode: Text.Wrap
                                    text: row.d.state === "failed" ? row.d.why : row.d.state === "undone" ? qsTr("Undone, as it was before") : row.d.sub
                                    color: panel.t.muted; font.family: panel.t.font; font.pixelSize: Theme.fs(12)
                                }
                            }
                            LinkText {
                                id: undoText
                                anchors.right: parent.right; anchors.rightMargin: 12; anchors.verticalCenter: parent.verticalCenter
                                visible: (row.good && !!row.d.undo) || (row.d.state === "undone")
                                text: row.good ? qsTr("Undo") : qsTr("Redo")
                                onClicked: row.good ? panel.undo(turn.index, row.index) : panel.redo(turn.index, row.index)
                            }
                        }
                    }

                    // Where it came from, and what to do next
                    Flow {
                        width: parent.width
                        spacing: 8
                        visible: !turn.thinking
                        // From Help › …: Show me rings the place on the screen
                        Rectangle {
                            visible: (turn.it.src || "") !== "" && !turn.didSome
                            height: 28
                            width: Math.min(turn.width, srcRow.implicitWidth + 20)
                            radius: panel.t.popRadius === 0 ? 0 : 14
                            color: srcMouse.containsMouse ? Theme.c.hover : "transparent"
                            border.width: 1; border.color: panel.mono ? panel.t.text : panel.t.divider
                            Row {
                                id: srcRow
                                x: 10; anchors.verticalCenter: parent.verticalCenter
                                spacing: 6
                                PathIcon { anchors.verticalCenter: parent.verticalCenter; size: 14; color: panel.t.muted; path: "M5 4h9a4 4 0 0 1 4 4v12H9a4 4 0 0 1-4-4zM5 16a4 4 0 0 1 4-4h9" }
                                Text {
                                    width: Math.min(implicitWidth, turn.width - 46); elide: Text.ElideRight
                                    text: qsTr("From Help › %1").arg(turn.it.src || "")
                                    color: panel.t.muted; font.family: panel.t.font; font.pixelSize: Theme.fs(12.5)
                                }
                            }
                            MouseArea { id: srcMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: Guide.openHelp(turn.it.help) }
                        }
                    }
                    Flow {
                        width: parent.width
                        spacing: 8
                        visible: !turn.thinking
                        // The AI couldn't answer: once more
                        PushButton {
                            id: tryAgain
                            visible: turn.it.retry === true && panel.canAsk && panel.aiId === "" && turn.index === panel.turns.length - 1
                            // Help knew it by heart: its Show me stays the blue one
                            primary: !turn.it.help; fontSize: 13.5; padding: 14; height: 34
                            text: qsTr("Try again")
                            onClicked: panel.askAgain(turn.index)
                        }
                        PushButton {
                            id: paintIt
                            visible: turn.it.paint === true && !tryAgain.visible
                            primary: true; fontSize: 13.5; padding: 14; height: 34
                            icon: "M4 20c2 0 4-1 4-4 0-1.7 1.3-3 3-3s3 1.3 3 3M11 13l8.5-8.5a2.1 2.1 0 0 1 3 3L14 16"
                            text: qsTr("Paint it")
                            onClicked: panel.paintInWindow(turn.index)
                        }
                        PushButton {
                            visible: !!turn.it.help && !turn.didSome && HowTo.canShow(HowTo.byId(turn.it.help))
                            primary: true; fontSize: 13.5; padding: 14; height: 34
                            text: qsTr("Show me")
                            onClicked: { const id = turn.it.help; Shell.closePanels(); Guide.showRequested(id, 0) }
                        }
                        PushButton {
                            visible: !!turn.it.place && turn.it.placeLabel !== "" && turn.it.placeLabel !== "Show me" && turn.it.placeLabel !== qsTr("Show me")
                            primary: !tryAgain.visible && !paintIt.visible && !(!!turn.it.help && HowTo.canShow(HowTo.byId(turn.it.help)))
                            fontSize: 13.5; padding: 14; height: 34
                            text: turn.it.placeLabel || ""
                            onClicked: panel.go(turn.it.place)
                        }
                        Repeater {
                            model: turn.it.buttons || []
                            delegate: PushButton {
                                required property var modelData
                                fontSize: 13.5; padding: 14; height: 34
                                text: modelData.d.label
                                // A setting offered: pressing is asking, so it's done at once with an Undo
                                onClicked: {
                                    const sg = modelData.s
                                    if (sg.do === "set") panel.doIt(turn.index, sg)
                                    else if (sg.do === "page") Shell.openSettingsPage(sg.id)
                                    else if (sg.do === "app") { Shell.closePanels(); Shell.launchOrFocus(sg.id) }
                                }
                            }
                        }
                        // Help's page wasn't it: the AI then
                        PushButton {
                            visible: !turn.it.fromAi && !!turn.it.help && panel.canAsk && turn.index === panel.turns.length - 1
                            fontSize: 13.5; padding: 14; height: 34
                            text: qsTr("Not it? Ask the AI")
                            onClicked: panel.askAgain(turn.index)
                        }
                    }
                    Text {
                        visible: turn.it.fromAi === true && !turn.thinking
                        width: parent.width; wrapMode: Text.Wrap
                        text: turn.it.model ? qsTr("Answered by %1 on this computer. It can be wrong.").arg(turn.it.model) : qsTr("Answered on this computer. It can be wrong.")
                        color: panel.t.muted; opacity: 0.85; font.family: panel.t.font; font.pixelSize: Theme.fs(11.5)
                    }
                }
            }
        }
    }
    ScrollBar { flickable: view; anchors.right: parent.right; anchors.rightMargin: 4; anchors.top: view.top; anchors.topMargin: 6; height: view.height - 12 }

    // ---- asking ----
    Rectangle {
        id: foot
        anchors.bottom: parent.bottom
        width: parent.width
        height: 96
        color: panel.mono ? "transparent" : Qt.alpha(panel.t.text, 0.04)
        bottomLeftRadius: Math.max(0, panel.t.popRadius - 1)
        bottomRightRadius: Math.max(0, panel.t.popRadius - 1)
        Rectangle { width: parent.width; height: 1; color: panel.mono ? panel.t.text : panel.t.divider }
        Field {
            id: field
            x: 12; y: 12
            width: parent.width - 24 - send.width - 8; height: 40
            input.font.pixelSize: Theme.fs(14)
            name: qsTr("Ask, or tell me to do something")
            placeholder: panel.busy ? qsTr("Ask something else…") : qsTr("Ask, or tell me to do something…")
            onAccepted: panel.ask(text)
        }
        PushButton {
            id: send
            anchors.right: parent.right; anchors.rightMargin: 12; y: 12
            width: 76; height: 40
            primary: true; fontSize: 13.5; padding: 10
            text: panel.busy && field.text.trim() === "" ? qsTr("Stop") : qsTr("Ask")
            onClicked: panel.busy && field.text.trim() === "" ? panel.stopAi() : panel.ask(field.text)
        }
        Text {
            x: 14; y: 62
            width: parent.width - 28 - windowLink.width
            elide: Text.ElideRight
            text: panel.canAsk && panel.modelName !== "" ? qsTr("%1, on this computer · nothing leaves it").arg(panel.modelName) : qsTr("Ferrix Help, on this computer")
            color: panel.t.muted; font.family: panel.t.font; font.pixelSize: Theme.fs(12)
        }
        LinkText {
            id: windowLink
            anchors.right: parent.right; anchors.rightMargin: 14; y: 60
            visible: Ai.present
            text: qsTr("Open in a window")
            onClicked: { if (!panel.busy) panel.save(); Acts.openWindow() }
        }
    }

    // ---- his menu ----
    MouseArea { anchors.fill: parent; visible: panel.menuOpen; onClicked: panel.menuOpen = false }
    Rectangle {
        visible: panel.menuOpen
        anchors.right: parent.right; anchors.rightMargin: 10; y: 44
        width: 270
        height: menu.implicitHeight + 12
        radius: panel.radius
        color: panel.t.popSolid
        border.width: 1; border.color: panel.mono ? panel.t.text : panel.t.divider
        Column {
            id: menu
            x: 6; y: 6
            width: parent.width - 12
            Repeater {
                model: [
                    { id: "stop", text: qsTr("Stop"), show: panel.busy || panel.aiState === "working" },
                    { id: "pause", text: qsTr("Pause for an hour"), show: Ai.present && Ai.on && panel.aiState !== "paused" && panel.aiState !== "nomodel" },
                    { id: "resume", text: qsTr("Resume now"), show: panel.aiState === "paused" },
                    { id: "sleep", text: qsTr("Sleep now, and free its memory"), show: panel.aiState === "ready" },
                    { id: "new", text: qsTr("New conversation"), show: panel.turns.length > 0 },
                    { id: "past", text: qsTr("Past answers"), show: Ai.present },
                    { id: "settings", text: qsTr("The professor’s settings"), show: true },
                    { id: "help", text: qsTr("Ferrix Help"), show: true }
                ].filter(m => m.show)
                delegate: Rectangle {
                    required property var modelData
                    width: menu.width; height: 34
                    radius: Math.min(6, panel.radius)
                    color: itemMouse.containsMouse ? Theme.c.hover : "transparent"
                    Text { x: 10; anchors.verticalCenter: parent.verticalCenter; text: modelData.text; color: panel.t.text; font.family: panel.t.font; font.pixelSize: Theme.fs(13.5) }
                    MouseArea {
                        id: itemMouse
                        anchors.fill: parent; hoverEnabled: true
                        Accessible.role: Accessible.MenuItem; Accessible.name: modelData.text
                        onClicked: {
                            panel.menuOpen = false
                            switch (modelData.id) {
                            case "stop":
                                if (panel.busy) panel.stopAi()
                                else if (SecurityExplain.busy) SecurityExplain.stop()
                                else AiShell.stopAsk()
                                break
                            case "pause": panel.stopAi(); Ai.pause(60); break
                            case "resume": Ai.resume(); break
                            case "sleep": Ai.sleep(); break
                            case "new": panel.fresh(); break
                            case "past": Shell.closePanels(); AiShell.openHistory(); break
                            case "settings": Shell.openSettingsPage("ai"); break
                            case "help": Guide.openHelp(""); break
                            }
                        }
                    }
                }
            }
        }
    }

    // A small square button with a drawn sign (⋯, ×)
    component IconSquare: Rectangle {
        id: sq
        property string path: ""
        property string name: ""
        property real weight: 2.2
        property bool on: false
        signal clicked()
        width: 30; height: 30
        radius: Theme.t.popRadius === 0 ? 0 : 7
        color: sqMouse.containsMouse || on ? Theme.t.hover : "transparent"
        activeFocusOnTab: true
        border.width: activeFocus ? 2 : 0
        border.color: Theme.c.accent
        Accessible.role: Accessible.Button
        Accessible.name: name
        Keys.onReturnPressed: clicked()
        Keys.onSpacePressed: clicked()
        PathIcon { anchors.centerIn: parent; size: 15; lineWidth: sq.weight; color: Theme.t.muted; path: sq.path }
        MouseArea { id: sqMouse; anchors.fill: parent; hoverEnabled: true; onClicked: sq.clicked() }
    }
    // Words that act ("Undo", "Open in a window")
    component LinkText: Text {
        id: link
        signal clicked()
        color: (Theme.t.style === "mono") ? Theme.t.text : Theme.t.accent
        font.family: Theme.t.font; font.pixelSize: Theme.fs(13); font.weight: Font.DemiBold
        font.underline: linkMouse.containsMouse || activeFocus || (Theme.t.style === "mono")
        activeFocusOnTab: true
        Accessible.role: Accessible.Button
        Accessible.name: text
        Keys.onReturnPressed: clicked()
        Keys.onSpacePressed: clicked()
        MouseArea { id: linkMouse; anchors.fill: parent; anchors.margins: -6; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: link.clicked() }
    }
}
