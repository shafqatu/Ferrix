import QtQuick
import Ferrix.Ui
import Ferrix.Shell
import "HowTo.js" as HowTo

// Ask Professor: the card under his face in the top bar. Ask something, or pick
// one of the everyday things. What he knows by heart (Ferrix Help's pages,
// HowTo.js) he answers at once, and Show me rings the place on the screen; anything else goes to the built-in assistant on this computer, if it's
// on, and the answer is written into the card. With the assistant off he points
// to the settings page that fits, and says where to turn it on.
//
// The panel starts at its tallest (the list) and never grows past that: a
// shown surface isn't resized (Popup.qml). A long answer scrolls.
Item {
    id: panel
    objectName: "professorPanel"        // (pictures ask it something: main.cpp)
    readonly property var t: Theme.t
    readonly property bool mono: t.style === "mono"
    readonly property bool open: Shell.openPanel === "professor"
    width: 460
    height: top.height + foot.height

    // ask: the question and the list; think: looking it up; answer
    property string step: "ask"
    property string question: ""
    property string title: ""
    property string body: ""
    property var place: null            // what the button opens
    property string placeLabel: ""
    property bool fromAi: false
    property string source: ""          // the line under the assistant's answer
    property string helpId: ""          // the page of Help the answer is from
    readonly property string shownQ: helpId !== "" ? HowTo.byId(helpId).q : ""
    readonly property bool canShow: helpId !== "" && HowTo.canShow(HowTo.byId(helpId))
    readonly property string move: step === "ask" ? "hello" : step === "think" ? "thinking" : fromAi || place !== null || title !== "" ? "idea" : "calm"

    // The list's own height, the panel's tallest
    readonly property real tall: 174 + topics.implicitHeight + 25
    readonly property real footAnswer: 63

    readonly property string aiState: Ai.status.state || ""
    readonly property bool canAsk: Ai.present && Ai.on && ["asleep", "ready", "working", "starting"].includes(aiState)

    onOpenChanged: {
        if (open) { field.text = ""; if (step === "ask") focusSoon.restart() }
        else if (aiId === "") reset()
    }
    Timer { id: focusSoon; interval: 60; onTriggered: field.input.forceActiveFocus() }

    function reset() { step = "ask"; question = ""; title = ""; body = ""; place = null; placeLabel = ""; fromAi = false; source = ""; helpId = "" }
    function again() { stopAi(); reset(); field.text = ""; focusSoon.restart() }
    function tell(h) {
        question = h.q
        title = h.say; body = h.note
        helpId = h.id
        place = h.open; placeLabel = h.label
        fromAi = false; source = ""
        step = "answer"
    }
    function ask(text) {
        const q = String(text).trim()
        if (q === "") return
        question = q
        const h = HowTo.answer(q)
        if (h) { tell(h); question = q; return }
        if (canAsk) { askAi(q); return }
        fallBack(q)
    }
    function fallBack(q) {
        fromAi = false; source = ""; helpId = ""
        const p = HowTo.page(q)
        if (p) {
            title = qsTr("%1 may be what you’re looking for.").arg(p.label)
            body = p.detail
            place = p.app ? { app: p.app } : { page: p.page }
            placeLabel = qsTr("Open %1").arg(p.label)
        } else {
            title = qsTr("I don’t know that one.")
            body = Ai.present && !Ai.on ? qsTr("The assistant on this computer could answer it. It’s switched off.") : qsTr("Try it in other words, or search for it.")
            place = Ai.present && !Ai.on ? { page: "ai" } : { search: true }
            placeLabel = Ai.present && !Ai.on ? qsTr("Turn it on") : qsTr("Open the search box")
        }
        step = "answer"
    }
    function go() {
        const p = place
        if (!p) return
        if (p.page) Shell.openSettingsPage(p.page)
        else if (p.panel) Shell.openPanel = p.panel
        else if (p.search) { Shell.closePanels(); Shell.openSearch() }
        else if (p.app) { Shell.closePanels(); Shell.launchOrFocus(p.app) }
    }

    // Ferrix Help's "Ask Professor" hands its question over
    Connections {
        target: Guide
        function onAsked(q) {
            panel.reset()
            Shell.openPanel = "professor"
            if (q !== "") panel.ask(q)
        }
    }

    // ---- the assistant ----
    property string aiId: ""
    property double started: 0
    function stopAi() { if (aiId !== "") { const id = aiId; aiId = ""; Ai.stop(id) } }
    function askAi(q) {
        stopAi()
        title = ""; body = ""; place = null; placeLabel = ""; source = ""; helpId = ""
        fromAi = true
        step = "think"
        started = Date.now()
        aiId = Ai.ask({ source: "Ask Professor", kind: "typed", purpose: "chat", handed: [],
                        messages: [{ role: "user", content: q }], suggest: Ai.suggestCatalog() })
    }
    function plain(s) { return String(s).replace(/<think>[\s\S]*?(<\/think>|$)/g, "").trim() }
    Connections {
        target: Ai
        function onToken(id, text) {
            if (id !== panel.aiId) return
            panel.body += text
            if (panel.step === "think" && panel.plain(panel.body) !== "") panel.step = "answer"
        }
        function onDone(id, r) {
            if (id !== panel.aiId) return
            panel.aiId = ""
            const words = panel.plain(r.text || panel.body)
            if (words === "") { panel.fallBack(panel.question); return }
            panel.body = words
            panel.step = "answer"
            // A page or an app it points to, from the list of what Ferrix has
            for (const s of (r.suggestions || [])) {
                const d = Ai.describe(s)
                if (!d || !d.label || (s.do !== "page" && s.do !== "app")) continue
                panel.place = s.do === "page" ? { page: s.id } : { app: s.id }
                panel.placeLabel = d.label
                break
            }
            panel.source = qsTr("Answered on this computer. It can be wrong.")
            if (!r.stopped && AiHistory.keepDays > 0)
                AiHistory.add({ source: "Ask Professor", kind: "typed", question: panel.question, handed: [], answer: words, model: r.model || Ai.status.model || "",
                                modelName: r.modelName || "", ms: r.ms !== undefined ? r.ms : Date.now() - panel.started, suggestions: r.suggestions || [] })
            if (!panel.open) panel.reset()
        }
        function onFailed(id, why) {
            if (id !== panel.aiId) return
            panel.aiId = ""
            panel.fallBack(panel.question)
        }
    }

    Item {
        id: top
        width: parent.width
        height: panel.step === "ask" ? 174 : Math.max(174, Math.min(panel.tall - panel.footAnswer, words.implicitHeight + 32))
        Professor {
            x: -2
            anchors.bottom: parent.bottom
            anchors.bottomMargin: -1
            width: 176; height: 176
            active: panel.open
            move: panel.move
            loop: panel.step === "think"
            description: qsTr("The professor. Press to see his move again.")
        }
        Flickable {
            id: view
            x: 176; y: 16
            width: parent.width - x - 34
            height: parent.height - 32
            contentHeight: words.implicitHeight
            clip: contentHeight > height
            interactive: contentHeight > height
            boundsBehavior: Flickable.StopAtBounds
            WheelHandler {
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                onWheel: (ev) => view.contentY = Math.max(0, Math.min(view.contentHeight - view.height, view.contentY - (ev.pixelDelta.y || ev.angleDelta.y / 2)))
            }
            Column {
                id: words
                width: parent.width
                y: Math.max(0, (view.height - implicitHeight) / 2)
                spacing: 5
                Text {
                    visible: text !== ""
                    width: parent.width; wrapMode: Text.Wrap
                    text: panel.step === "ask" ? qsTr("Ask Professor") : panel.step === "think" || panel.fromAi ? panel.question : panel.title
                    maximumLineCount: panel.step === "answer" && !panel.fromAi ? 6 : 3; elide: Text.ElideRight
                    color: panel.t.text; font.family: panel.t.font; font.pixelSize: Theme.fs(17); font.weight: Font.Bold
                }
                Text {
                    width: parent.width; wrapMode: Text.Wrap; lineHeight: 1.15
                    textFormat: Text.PlainText
                    text: panel.step === "ask" ? qsTr("What would you like to do?") : panel.step === "think" ? qsTr("Looking it up…")
                        : panel.fromAi ? panel.plain(panel.body).replace(/\*\*/g, "") : panel.body
                    color: panel.t.muted; font.family: panel.t.font; font.pixelSize: Theme.fs(14.5)
                }
                Text {
                    visible: panel.step === "answer" && panel.source !== ""
                    width: parent.width; wrapMode: Text.Wrap
                    text: panel.source
                    color: panel.t.muted; opacity: 0.85; font.family: panel.t.font; font.pixelSize: Theme.fs(12)
                }
                // What he knew by heart wasn't it: the assistant then
                Text {
                    visible: panel.step === "answer" && panel.helpId !== "" && panel.canAsk && panel.question !== panel.shownQ
                    width: parent.width; wrapMode: Text.Wrap
                    text: qsTr("Not it? I’ll think it over.")
                    color: panel.mono ? panel.t.text : panel.t.accent
                    font.family: panel.t.font; font.pixelSize: Theme.fs(13.5); font.underline: thinkMouse.containsMouse || activeFocus || panel.mono
                    activeFocusOnTab: true
                    Accessible.role: Accessible.Button
                    Accessible.name: text
                    Keys.onReturnPressed: panel.askAi(panel.question)
                    Keys.onSpacePressed: panel.askAi(panel.question)
                    MouseArea { id: thinkMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: panel.askAi(panel.question) }
                }
                Item { visible: panel.step === "ask"; width: 1; height: 2 }
                Field {
                    id: field
                    visible: panel.step === "ask"
                    width: parent.width; height: 42
                    input.font.pixelSize: Theme.fs(14.5)
                    name: qsTr("Your question")
                    placeholder: qsTr("Type a question")
                    onAccepted: panel.ask(text)
                }
            }
        }
        ScrollBar { flickable: view; anchors.right: parent.right; anchors.rightMargin: 8; y: 40; height: parent.height - 56 }
    }

    Rectangle {
        id: foot
        anchors.top: top.bottom
        width: parent.width
        height: panel.step === "ask" ? topics.implicitHeight + 25 : panel.footAnswer
        color: panel.mono ? "transparent" : Qt.alpha(panel.t.text, 0.04)
        bottomLeftRadius: Math.max(0, panel.t.popRadius - 1)
        bottomRightRadius: Math.max(0, panel.t.popRadius - 1)
        Rectangle { width: parent.width; height: 1; color: panel.mono ? panel.t.text : panel.t.divider }
        Column {
            id: topics
            visible: panel.step === "ask"
            x: 13; y: 12
            width: parent.width - 26
            spacing: 6
            Repeater {
                // (the last one opens Help itself: 120 pages, in the person's own words)
                model: HowTo.starters().concat([{ q: qsTr("Everything else is in Ferrix Help"), help: true }])
                delegate: Rectangle {
                    id: topic
                    required property var modelData
                    width: topics.width; height: 40
                    radius: Math.min(panel.t.pRadius, 7)
                    border.width: activeFocus ? 2 : 1
                    border.color: activeFocus ? Theme.c.accent : Theme.c.sBorder
                    gradient: Gradient { GradientStop { position: 0; color: Theme.c.sBg } GradientStop { position: 1; color: Theme.c.sBg2 } }
                    activeFocusOnTab: true
                    Accessible.role: Accessible.Button
                    Accessible.name: modelData.q
                    function go() { if (modelData.help) Guide.openHelp(""); else panel.tell(modelData) }
                    Keys.onReturnPressed: go()
                    Keys.onSpacePressed: go()
                    Rectangle { anchors.fill: parent; radius: parent.radius; color: topicMouse.pressed ? Qt.rgba(0, 0, 0, 0.12) : topicMouse.containsMouse ? Theme.c.hover : "transparent" }
                    Text { x: 14; anchors.verticalCenter: parent.verticalCenter; text: topic.modelData.q; color: Theme.c.sText; font.family: panel.t.font; font.pixelSize: Theme.fs(14) }
                    MouseArea { id: topicMouse; anchors.fill: parent; hoverEnabled: true; onClicked: topic.go() }
                }
            }
        }
        Row {
            visible: panel.step !== "ask"
            x: 13; y: 12
            spacing: 8
            PushButton {
                id: placeButton
                visible: panel.step === "answer" && panel.place !== null && !(panel.canShow && (panel.placeLabel === "Show me" || panel.placeLabel === qsTr("Show me")))   // (Help's label comes translated)
                primary: true; fontSize: 14; padding: 16; height: 38
                text: panel.placeLabel
                onClicked: panel.go()
            }
            // His pen, around the place itself (GuideHost.qml)
            PushButton {
                visible: panel.step === "answer" && panel.canShow
                primary: !placeButton.visible
                fontSize: 14; padding: 16; height: 38
                text: qsTr("Show me")
                onClicked: { const id = panel.helpId; Shell.closePanels(); Guide.showRequested(id, 0) }
            }
            PushButton {
                primary: panel.step === "answer" && panel.place === null && !panel.canShow
                fontSize: 14; padding: 16; height: 38
                text: panel.aiId !== "" ? qsTr("Stop") : panel.canShow ? qsTr("Something else") : qsTr("Ask something else")
                onClicked: panel.again()
            }
        }
    }

    Rectangle {
        anchors.right: parent.right; anchors.top: parent.top; anchors.margins: 6
        width: 28; height: 28; radius: panel.t.popRadius === 0 ? 0 : 6
        color: closeMouse.containsMouse ? panel.t.hover : "transparent"
        PathIcon { anchors.centerIn: parent; size: 13; lineWidth: 2.2; color: panel.t.muted; path: "M5 5l14 14 M19 5L5 19" }
        MouseArea { id: closeMouse; anchors.fill: parent; hoverEnabled: true; Accessible.role: Accessible.Button; Accessible.name: qsTr("Close"); onClicked: Shell.closePanels() }
    }
}
