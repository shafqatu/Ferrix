import QtQuick
import QtQuick.Shapes
import Ferrix.Ui
import Ferrix.Shell

// The AI light's panel (canvas board AIDesktop "Panel"): what the assistant
// is doing and for whom, what it was given (the service shows that only to
// whoever asked), Stop, Ask Professor…, today's answers and its memory as small
// graphs, Pause for an hour, Put to sleep now, History and settings, and the
// line saying it has no internet. Read from Ai (src/common/aiclient.h), which
// follows the service's Changed signal: nothing here polls.
Item {
    id: panel
    readonly property var t: Theme.t
    readonly property var s: Ai.status
    readonly property bool mono: t.style === "mono"
    readonly property bool square: t.popRadius === 0
    readonly property bool dark: t.dark === true
    readonly property bool unix: t.style === "unix"
    readonly property bool gray: t.style === "gray"
    width: 370
    height: col.implicitHeight + 28

    // ---- the assistant's purple, as on the board (AiLook.qml) ----
    function rgba(h, a) { return AiLook.rgba(h, a) }
    readonly property color ai: AiLook.hue
    readonly property color aiInk: AiLook.ink
    readonly property color aiSoft: AiLook.soft
    readonly property color aiLine: AiLook.line
    readonly property color aiMid: AiLook.mid
    readonly property color tile: AiLook.tile
    readonly property color tileBorder: AiLook.tileBorder
    readonly property color line: AiLook.divider
    readonly property color track: AiLook.track
    readonly property color okInk: AiLook.okInk

    // ---- the state ----
    readonly property string state: !Ai.present ? "absent" : !Ai.on ? "off" : (s.state || "off")
    readonly property bool working: state === "working" || state === "starting"
    readonly property var w: s.working || ({})
    readonly property string modelName: {
        for (const m of (s.models || [])) if (m.id === s.model) return m.name
        return ""
    }
    readonly property string stateWords: ({ working: qsTr("Working"), starting: qsTr("Waking up"), ready: qsTr("Ready"), asleep: qsTr("Asleep"),
                                            paused: qsTr("Paused"), nomodel: qsTr("No model"), broken: qsTr("Can’t start"), off: qsTr("Off"),
                                            absent: qsTr("Not installed") })[state] || ""
    readonly property real memGB: ((s.engine || {}).memMB || 0) / 1024
    readonly property var today: s.today || ({ answers: 0, ms: 0, hours: [] })

    // The seconds of the answer under way, counted here from what the service said
    property real workStart: 0
    onWorkingChanged: workStart = Date.now() - (w.ms || 0)
    property real now: Date.now()
    Timer { interval: 1000; repeat: true; running: panel.working && Shell.openPanel === "ai"; onTriggered: panel.now = Date.now() }

    // Ask Professor keeps answers in its own process: read the history's count again when the panel opens
    Connections {
        target: Shell
        function onOpenPanelChanged() { if (Shell.openPanel === "ai") AiHistory.reload() }
    }

    // Memory over the last changes the service announced (no polling)
    property var memSamples: []
    Connections {
        target: Ai
        function onChanged() {
            const m = panel.memGB
            const list = panel.memSamples.concat([m])
            panel.memSamples = list.slice(-10)
        }
    }
    // The hours of today up to now, the last ten
    readonly property var hourCounts: {
        const h = (today.hours || []).slice(0, new Date().getHours() + 1)
        const out = h.slice(-10)
        while (out.length < 10) out.unshift(0)
        return out
    }

    function givenWords() {
        const h = w.handed
        if (h === undefined) return ""     // someone else asked: what they handed isn't shown
        if (h.length === 0) return qsTr("It was given only what was typed")
        const x = h[0]
        if (x.kind === "text") return qsTr("It was given: %1 you selected%2").arg(x.size === 1 ? qsTr("1 character") : qsTr("%1 characters").arg(x.size))
                                                                         .arg(w.source && w.source !== "Ask Professor" ? qsTr(" in %1").arg(w.source) : "")
        if (x.kind === "file") return qsTr("It was given: %1, %2").arg(x.label).arg(Ai.bytes(x.size))
        return qsTr("It was given: %1").arg(x.label)
    }
    function stop() {
        // An explanation the shell asked for stops here; Ask Professor stops its own
        if (SecurityExplain.busy) SecurityExplain.stop()
        else AiShell.stopAsk()
    }

    Column {
        id: col
        x: 14; y: 14
        width: parent.width - 28
        spacing: 10

        // ---- who, what model, which state ----
        Row {
            width: parent.width
            spacing: 10
            Item {
                width: 34; height: 34
                FxIcon { id: fx; anchors.fill: parent; size: 34; iconId: "ai" }
                Rectangle {
                    visible: !fx.available
                    anchors.fill: parent; radius: panel.square ? 0 : 8
                    color: panel.aiSoft; border.width: 1; border.color: panel.aiLine
                    PathIcon { anchors.centerIn: parent; size: 20; color: panel.aiInk; path: "M12 3l1.8 5.2L19 10l-5.2 1.8L12 17l-1.8-5.2L5 10l5.2-1.8z" }
                }
            }
            Column {
                width: parent.width - 44 - chip.width - 10
                anchors.verticalCenter: parent.verticalCenter
                Text { text: qsTr("AI Assistant"); color: panel.t.text; font.family: panel.t.font; font.pixelSize: Theme.fs(14); font.weight: Font.DemiBold }
                Text {
                    width: parent.width; elide: Text.ElideRight
                    text: panel.modelName !== "" ? qsTr("%1 · on this computer").arg(panel.modelName) : qsTr("On this computer only")
                    color: panel.t.muted; font.family: panel.t.font; font.pixelSize: Theme.fs(11.5)
                }
            }
            Rectangle {
                id: chip
                anchors.verticalCenter: parent.verticalCenter
                width: chipRow.implicitWidth + 18; height: 22
                radius: panel.square ? 0 : 11
                color: panel.working ? panel.aiSoft : Qt.alpha(panel.t.text, panel.mono ? 0 : 0.07)
                border.width: panel.working || panel.mono ? 1 : 0
                border.color: panel.working ? panel.aiLine : panel.t.text
                Row {
                    id: chipRow
                    anchors.centerIn: parent
                    spacing: 5
                    Shape {
                        visible: panel.working
                        width: 12; height: 12
                        anchors.verticalCenter: parent.verticalCenter
                        ShapePath {
                            strokeColor: panel.aiInk; fillColor: panel.aiInk; strokeWidth: 1; joinStyle: ShapePath.RoundJoin
                            scale: Qt.size(0.5, 0.5)
                            PathSvg { path: "M12 3l1.8 5.2L19 10l-5.2 1.8L12 17l-1.8-5.2L5 10l5.2-1.8z" }
                        }
                    }
                    Text { text: panel.stateWords; color: panel.working ? panel.aiInk : panel.t.muted; font.family: panel.t.font; font.pixelSize: Theme.fs(11.5); font.weight: Font.Bold }
                }
            }
        }

        // ---- the answer under way ----
        Rectangle {
            visible: panel.working
            width: parent.width
            height: workCol.implicitHeight + 22
            radius: panel.square ? 0 : 8
            color: panel.aiSoft
            border.width: 1
            border.color: panel.aiLine
            Column {
                id: workCol
                x: 12; y: 11
                width: parent.width - 24
                spacing: 7
                Row {
                    width: parent.width
                    spacing: 8
                    Text {
                        width: parent.width - stopButton.width - 8
                        anchors.verticalCenter: parent.verticalCenter
                        elide: Text.ElideRight
                        text: panel.state === "starting" ? qsTr("Waking up: loading the model")
                            : qsTr("Answering for %1 · %2 s").arg(panel.w.source || qsTr("someone")).arg(Math.max(0, Math.round((panel.now - panel.workStart) / 1000)))
                        color: panel.t.text; font.family: panel.t.font; font.pixelSize: Theme.fs(12.5); font.weight: Font.DemiBold
                    }
                    Rectangle {
                        id: stopButton
                        width: stopRow.implicitWidth + 18; height: 24
                        radius: Math.min(panel.t.pRadius, 6)
                        color: stopMouse.containsMouse ? Qt.tint(panel.t.sBg, panel.t.hover) : panel.t.sBg
                        border.width: 1; border.color: panel.t.sBorder
                        Row {
                            id: stopRow
                            anchors.centerIn: parent
                            spacing: 5
                            Rectangle { anchors.verticalCenter: parent.verticalCenter; width: 8; height: 8; color: panel.t.sText }
                            Text { text: qsTr("Stop"); color: panel.t.sText; font.family: panel.t.font; font.pixelSize: Theme.fs(11.5) }
                        }
                        MouseArea { id: stopMouse; anchors.fill: parent; hoverEnabled: true; Accessible.role: Accessible.Button; Accessible.name: qsTr("Stop"); onClicked: panel.stop() }
                    }
                }
                Row {
                    visible: panel.givenWords() !== ""
                    width: parent.width
                    spacing: 7
                    PathIcon { y: 1; size: 13; lineWidth: 2; color: panel.t.muted
                               path: (panel.w.kind === "file") ? "M6 3h8l4 4v14H6z M14 3v4h4" : "M5 6h14 M5 10h14 M5 14h10 M5 18h7" }
                    Text { width: parent.width - 20; wrapMode: Text.Wrap; maximumLineCount: 2; elide: Text.ElideRight; text: panel.givenWords(); color: panel.t.muted; font.family: panel.t.font; font.pixelSize: Theme.fs(11.5) }
                }
                // How long it has been at it (no end is known: a calm sweep, still with Reduce motion)
                Rectangle {
                    width: parent.width; height: 4; radius: panel.square ? 0 : 2
                    color: panel.track
                    clip: true
                    border.width: panel.mono ? 1 : 0; border.color: panel.t.text
                    Rectangle {
                        id: sweep
                        height: parent.height; radius: parent.radius
                        width: parent.width * 0.4
                        color: panel.aiMid
                        x: Theme.reduceMotion ? 0 : -width
                        NumberAnimation on x {
                            running: panel.working && !Theme.reduceMotion && Shell.openPanel === "ai"
                            loops: Animation.Infinite
                            from: -sweep.width; to: sweep.parent.width
                            duration: 1600
                        }
                    }
                }
            }
        }

        // ---- the assistant is off or can't answer ----
        Text {
            visible: ["off", "absent", "nomodel", "broken"].includes(panel.state)
            width: parent.width
            wrapMode: Text.Wrap
            text: panel.state === "absent" ? qsTr("The assistant isn’t installed on this computer.")
                : panel.state === "off" ? qsTr("The assistant is off. Control Panel › AI Assistant turns it on.")
                : panel.state === "nomodel" ? qsTr("It needs a model to answer with. Choose one in Control Panel › AI Assistant.")
                : (panel.s.brokenWhy || qsTr("Something stops it from starting. Control Panel › AI Assistant says more."))
            color: panel.t.muted; font.family: panel.t.font; font.pixelSize: Theme.fs(12)
        }

        // ---- Ask Professor… ----
        Rectangle {
            visible: !["off", "absent", "nomodel", "broken"].includes(panel.state)
            width: parent.width; height: 36
            radius: panel.square ? 0 : 7
            color: panel.t.fieldBg
            border.width: 1
            border.color: askMouse.containsMouse ? panel.aiLine : panel.t.fieldBorder
            PathIcon { x: 10; anchors.verticalCenter: parent.verticalCenter; size: 16; lineWidth: 1.9; color: panel.aiInk
                       path: "M12 3l1.8 5.2L19 10l-5.2 1.8L12 17l-1.8-5.2L5 10l5.2-1.8z M19 16l.8 2.2L22 19l-2.2.8L19 22l-.8-2.2L16 19l2.2-.8z" }
            Text { x: 34; anchors.verticalCenter: parent.verticalCenter; text: qsTr("Ask Professor…"); color: panel.t.muted; font.family: panel.t.font; font.pixelSize: Theme.fs(12.5) }
            Text { anchors.right: parent.right; anchors.rightMargin: 10; anchors.verticalCenter: parent.verticalCenter
                   text: qsTr("Super+Shift+Space"); color: panel.t.muted; font.family: panel.t.font; font.pixelSize: Theme.fs(11) }
            MouseArea { id: askMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                        Accessible.role: Accessible.Button; Accessible.name: qsTr("Ask Professor…"); onClicked: AiShell.open() }
        }

        // ---- today, and the memory it holds ----
        Row {
            visible: !["off", "absent", "nomodel"].includes(panel.state)
            width: parent.width
            spacing: 8
            Stat {
                label: qsTr("Today")
                value: panel.today.answers === 1 ? qsTr("1 answer") : qsTr("%1 answers").arg(panel.today.answers || 0)
                sub: (panel.today.answers || 0) > 0 ? qsTr("%1 s each, on average").arg((panel.today.ms / panel.today.answers / 1000).toFixed(1)) : qsTr("None yet today")
                points: panel.hourCounts
            }
            Stat {
                label: qsTr("Memory now")
                value: panel.memGB > 0.05 ? qsTr("%1 GB").arg(panel.memGB.toFixed(1)) : qsTr("Nothing")
                sub: panel.memGB > 0.05 ? ((panel.s.idleMinutes || 0) > 0 ? qsTr("Given back after %1 min idle").arg(panel.s.idleMinutes) : qsTr("Kept until you put it to sleep"))
                                        : qsTr("Asleep: it loads when asked")
                points: panel.memSamples.length > 1 ? panel.memSamples : [panel.memGB, panel.memGB]
            }
        }

        // ---- what you can do ----
        Column {
            width: parent.width
            spacing: 1
            Repeater {
                model: {
                    const st = panel.state
                    const rows = []
                    if (st === "paused") rows.push({ id: "resume", d: "M7 5l12 7-12 7z", label: qsTr("Resume"), hint: "" })
                    else if (!["off", "absent", "nomodel", "broken"].includes(st)) rows.push({ id: "pause", d: "M8 5v14 M16 5v14", label: qsTr("Pause for an hour"), hint: "" })
                    if (["ready", "working", "starting", "paused"].includes(st) && panel.memGB > 0.05)
                        rows.push({ id: "sleep", d: "M12 3v8 M6.4 6.4a8 8 0 1 0 11.2 0", label: qsTr("Put to sleep now"), hint: qsTr("frees %1 GB").arg(panel.memGB.toFixed(1)) })
                    rows.push({ id: "history", d: "M4 12a8 8 0 1 0 2.3-5.6 M4 4v4.5h4.5 M12 8v4l3 2", label: qsTr("History"),
                                hint: AiHistory.keepDays === 0 ? qsTr("not kept") : qsTr("%1 · %2").arg(AiHistory.count === 1 ? qsTr("1 answer") : qsTr("%1 answers").arg(AiHistory.count))
                                                                                     .arg(AiHistory.keepDays === 1 ? qsTr("a day") : AiHistory.keepDays === 7 ? qsTr("a week") : qsTr("%1 days").arg(AiHistory.keepDays)) })
                    rows.push({ id: "settings", d: "M12 9a3 3 0 1 0 0 6a3 3 0 1 0 0-6z M12 2v3 M12 19v3 M4.9 4.9l2.1 2.1 M17 17l2.1 2.1 M2 12h3 M19 12h3 M4.9 19.1L7 17 M17 7l2.1-2.1",
                                label: qsTr("AI Assistant settings…"), hint: "" })
                    return rows
                }
                delegate: Item {
                    required property var modelData
                    width: col.width; height: 30
                    Rectangle { anchors.fill: parent; radius: panel.square ? 0 : 6; color: rowMouse.containsMouse ? panel.t.hover : "transparent" }
                    PathIcon { x: 8; anchors.verticalCenter: parent.verticalCenter; size: 15; lineWidth: 2; color: panel.t.muted; path: modelData.d }
                    Text { x: 33; anchors.verticalCenter: parent.verticalCenter; text: modelData.label; color: panel.t.text; font.family: panel.t.font; font.pixelSize: Theme.fs(12.5) }
                    Text { anchors.right: parent.right; anchors.rightMargin: 8; anchors.verticalCenter: parent.verticalCenter
                           text: modelData.hint; color: panel.t.muted; font.family: panel.t.font; font.pixelSize: Theme.fs(11) }
                    MouseArea {
                        id: rowMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        Accessible.role: Accessible.Button
                        Accessible.name: modelData.label
                        onClicked: {
                            if (modelData.id === "pause") Ai.pause(60)
                            else if (modelData.id === "resume") Ai.resume()
                            else if (modelData.id === "sleep") Ai.sleep()
                            else if (modelData.id === "history") AiShell.openHistory()
                            else if (modelData.id === "settings") Shell.openSettingsPage("ai")
                        }
                    }
                }
            }
        }

        // ---- the wall ----
        Rectangle { width: parent.width; height: 1; color: panel.line }
        Row {
            width: parent.width
            spacing: 7
            PathIcon { y: 1; size: 13; lineWidth: 2.2; color: panel.okInk; path: "M6 11V8a6 6 0 0 1 12 0v3 M5 11h14v10H5z" }
            Text {
                width: parent.width - 20
                wrapMode: Text.Wrap
                text: (panel.s.wallsChecked || 0) > 0
                      ? qsTr("No internet, checked %1 · nothing it sees leaves this computer").arg(Say.date(new Date(panel.s.wallsChecked * 1000), "hh:mm"))
                      : qsTr("No internet: the system cuts it off · nothing it sees leaves this computer")
                color: panel.t.muted; font.family: panel.t.font; font.pixelSize: Theme.fs(11.5)
            }
        }
    }

    // A small figure with a line graph (answers per hour, memory)
    component Stat: Rectangle {
        id: stat
        property string label: ""
        property string value: ""
        property string sub: ""
        property var points: []
        width: (col.width - 8) / 2
        height: statCol.implicitHeight + 16
        radius: panel.square ? 0 : 8
        color: panel.tile
        border.width: 1
        border.color: panel.tileBorder
        Column {
            id: statCol
            x: 10; y: 8
            width: parent.width - 20
            spacing: 3
            Text { text: stat.label; color: panel.t.muted; font.family: panel.t.font; font.pixelSize: Theme.fs(11) }
            Text { text: stat.value; color: panel.t.text; font.family: panel.t.font; font.pixelSize: Theme.fs(14); font.weight: Font.Bold }
            Shape {
                id: graph
                width: parent.width; height: 22
                readonly property real peak: Math.max(0.0001, ...stat.points) * 1.25
                readonly property var pts: stat.points.map((v, i) => Qt.point(stat.points.length > 1 ? i * width / (stat.points.length - 1) : 0,
                                                                              height - 2 - v / peak * (height - 4)))
                ShapePath {
                    strokeColor: "transparent"
                    fillColor: panel.mono ? "transparent" : panel.rgba(panel.ai, panel.dark ? 0.25 : 0.14)
                    PathPolyline { path: graph.pts.length ? graph.pts.concat([Qt.point(graph.width, graph.height), Qt.point(0, graph.height)]) : [] }
                }
                ShapePath {
                    strokeColor: panel.aiInk; strokeWidth: 1.6; fillColor: "transparent"
                    joinStyle: ShapePath.RoundJoin; capStyle: ShapePath.RoundCap
                    PathPolyline { path: graph.pts }
                }
            }
            Text { width: parent.width; elide: Text.ElideRight; text: stat.sub; color: panel.t.muted; font.family: panel.t.font; font.pixelSize: Theme.fs(10.5) }
        }
    }
}
