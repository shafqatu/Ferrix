import QtQuick
import QtQuick.Window
import Ferrix.Ui
import Ferrix.Shell

// The security questions (Security, src/shell/security.cpp) and notifications'
// banners, top right below the bar. Questions: an app going online, an app that changed since it was allowed, an
// app that wants to accept connections, a USB device plugged in. Designed on
// the canvas boards "Security" and "Network Monitor".
//
// The surface never takes the keyboard, so typing in a window can't answer a
// question by accident: answers are clicks. Like the other surfaces it stays
// mapped at full size; only the cards take pointer input.
Window {
    id: win
    color: "transparent"
    flags: Qt.FramelessWindowHint
    visible: false
    width: 456
    height: Screen.height
    readonly property var t: Theme.t
    readonly property var list: Security.questions
    // Notifications' banners show under the questions (Notifications, notifications.h)
    // (not while the clock's panel is open: they're listed there)
    readonly property var banners: Shell.openPanel === "clock" ? [] : Notifications.banners
    readonly property bool square: t.popRadius === 0

    Component.onCompleted: {
        Layer.setup(win, Layer.Overlay, Layer.AnchorTop | Layer.AnchorRight | Layer.AnchorBottom,
                    -1, Layer.KeyboardNone, "ferrix-security")
        updateInput()
        visible = true
    }
    function updateInput() {
        if (list.length === 0 && banners.length === 0) Layer.setInputRect(win, 0, 0, 1, 1)
        else Layer.setInputRect(win, Math.round(cards.x), Math.round(cards.y), Math.ceil(cards.width), Math.ceil(cards.height))
    }
    onListChanged: { Qt.callLater(updateInput); repaint.kick() }
    onBannersChanged: { Qt.callLater(updateInput); repaint.kick() }

    Repainter { id: repaint }
    Connections { target: Shell; function onRepaintRequested() { repaint.kick() } }

    // The clock the countdowns read
    property real now: Date.now() / 1000
    Timer { interval: 1000; repeat: true; running: win.list.length > 0; onTriggered: win.now = Date.now() / 1000 }

    function site(q) { return q.host || q.ip || "" }
    function appName(q) { return q.app ? q.app.name : (q.name || "") }
    function dateWords(secs) {
        if (!secs) return ""
        const d = new Date(secs * 1000), today = new Date()
        if (d.toDateString() === today.toDateString()) return qsTr("today at %1").arg(Qt.formatTime(d, "hh:mm"))
        return Qt.formatDate(d, "d MMM")
    }
    function sizeWords(b) {
        if (!b) return ""
        return b >= 1048576 ? Math.round(b / 1048576) + " MB" : Math.max(1, Math.round(b / 1024)) + " KB"
    }
    function title(q) {
        if (q.source === "screen") return q.can === "see" ? qsTr("Someone wants to see your screen") : qsTr("Someone wants to use your screen")
        if (q.source === "usb") {
            if (q.whileLocked) return qsTr("Plugged in while the screen was locked")
            if (q.kind === "keyboard") return qsTr("A keyboard was plugged in")
            if (q.kind === "network") return qsTr("A network adapter was plugged in")
            return qsTr("A USB device was plugged in")
        }
        if (q.kind === "changed") return qsTr("%1 changed since you allowed it").arg(appName(q))
        if (q.kind === "in") return qsTr("%1 wants to accept connections").arg(appName(q))
        if (q.app && q.app.kind === "program") return qsTr("A program wants to go online")
        return qsTr("%1 wants to go online").arg(appName(q))
    }
    function sub(q) {
        if (q.source === "screen") return qsTr("Remote desktop · from %1").arg(q.address)
        if (q.source === "usb") {
            if (q.whileLocked) return qsTr("It was kept blocked while you were away")
            if (q.kind === "keyboard") return qsTr("It can’t type anything until you allow it")
            if (q.kind === "network") return qsTr("It can’t carry any traffic until you allow it")
            return qsTr("It stays blocked until you allow it")
        }
        if (q.kind === "changed") return qsTr("It stays offline until you answer")
        if (q.kind === "in") return qsTr("So other devices on this network can reach it")
        if (q.app.kind === "program")
            return q.app.from ? qsTr("Started from %1 · it has no window of its own").arg(q.app.from) : qsTr("It runs in the background, with no window of its own")
        if (Security.status.level === "strict" && q.app.origin === "Came with Ferrix") return qsTr("Came with Ferrix · at Strict every app asks first")
        return q.app.origin || qsTr("Going online for the first time")
    }
    function lines(q) {
        if (q.source === "screen") return [
            { k: qsTr("From"), v: qsTr("%1, on %2").arg(q.address).arg(q.network || qsTr("this network")) },
            { k: qsTr("Then"), v: qsTr("They still need this account’s password to sign in.") }
        ]
        if (q.source === "usb") {
            const out = [{ k: qsTr("Device"), v: q.name || qsTr("A device that doesn’t give its name") }]
            if (q.whileLocked) out.push({ k: qsTr("If unsure"), v: qsTr("If you didn’t plug it in, choose Block and unplug it. Nothing on it was opened.") })
            else if (q.kind === "keyboard") out.push({ k: qsTr("Why ask"), v: qsTr("A keyboard can type commands as if it were you. Allow it only if you just plugged it in yourself.") })
            else if (q.kind === "network") out.push({ k: qsTr("Why ask"), v: qsTr("A network adapter can reroute this computer’s traffic. Allow it only if you just plugged it in yourself.") })
            else if (q.kind === "unknown") out.push({ k: qsTr("Why ask"), v: qsTr("It doesn’t say what kind of device it is. Some network adapters and other risky devices work this way.") })
            else out.push({ k: qsTr("Why ask"), v: qsTr("At the Strict level every new device asks first.") })
            return out
        }
        if (q.kind === "changed") {
            const ch = q.changed || {}
            const was = sizeWords(ch.oldSize), now = sizeWords(ch.newSize)
            return [
                { k: qsTr("Changed"), v: qsTr("Its file was replaced %1").arg(dateWords(ch.when)) + (was && now ? " (" + was + ", " + qsTr("now") + " " + now + ")" : "") },
                { k: qsTr("You said"), v: (ch.scope === "site" && ch.host ? qsTr("Always, for %1 only").arg(ch.host) : qsTr("Always, any site")) + (ch.since ? ", " + qsTr("on %1").arg(dateWords(ch.since)) : "") },
                { k: qsTr("If unsure"), v: qsTr("Did you just update %1? If not, keep it offline and look in Applications.").arg(appName(q)) }
            ]
        }
        if (q.kind === "in") {
            const net = q.network ? q.network.name : qsTr("this network")
            return [
                { k: qsTr("From"), v: qsTr("Devices on %1, the network you’re on now").arg(net) },
                { k: qsTr("Opens"), v: qsTr("One way in for %1 only (port %2). Everything else stays blocked.").arg(appName(q)).arg(q.port) }
            ]
        }
        const out = []
        if (q.app.kind === "program") out.push({ k: qsTr("Program"), v: q.app.name + (q.app.file ? " · " + q.app.file : "") })
        out.push({ k: qsTr("To"), v: site(q) + " · " + q.what })
        return out
    }

    Item {
        anchors.fill: parent
        opacity: win.width > 1 && win.height > 1 ? 1 : 0   // see Popup.qml
        Column {
            id: cards
            x: 8
            y: Shell.barHeight + 10
            width: win.width - 24
            spacing: 10
            onHeightChanged: win.updateInput()
            onYChanged: win.updateInput()

            Repeater {
                model: win.list.slice(0, 3)
                delegate: Rectangle {
                    id: card
                    required property var modelData
                    readonly property var q: modelData
                    readonly property bool usb: q.source === "usb"
                    readonly property bool screen: q.source === "screen"
                    property string can: q.can === "see" ? "see" : "use"
                    readonly property bool changed: q.kind === "changed"
                    readonly property bool incoming: q.kind === "in"
                    // The person's choices, before Allow or Block
                    property string scope: "site"
                    property string duration: "always"
                    property string network: "this"
                    property bool remember: true
                    readonly property real secondsLeft: q.deadline ? Math.max(0, q.deadline - win.now) : -1

                    width: cards.width
                    height: body.implicitHeight + 36
                    radius: win.t.popRadius
                    color: win.t.popSolid
                    border.width: 1
                    border.color: win.t.popBorder
                    Accessible.role: Accessible.AlertMessage
                    Accessible.name: win.title(q)

                    Column {
                        id: body
                        x: 18; y: 18
                        width: parent.width - 36
                        spacing: 12

                        Row {
                            spacing: 12
                            width: parent.width
                            Rectangle {
                                width: 46; height: 46
                                radius: win.square ? 0 : 11
                                readonly property bool hasApp: !card.usb && !card.screen && card.q.app && card.q.app.kind === "app"
                                color: hasApp ? "transparent" : Qt.alpha(win.t.text, 0.07)
                                border.width: win.square && !hasApp ? 1 : 0
                                border.color: win.t.popBorder
                                // The app's own icon, illustrated for the theme when it's one of Ferrix's
                                AppTile {
                                    id: appIcon
                                    anchors.fill: parent
                                    visible: parent.hasApp
                                    size: 46
                                    appId: parent.hasApp ? card.q.app.key.replace(/^app:/, "") : ""
                                    icon: parent.hasApp ? (card.q.app.icon || "") : ""
                                }
                                PathIcon {
                                    anchors.centerIn: parent
                                    visible: !parent.hasApp
                                    size: 26
                                    color: win.t.text
                                    path: card.screen ? "M3 4h18v12H3z M8 20h8 M12 16v4"
                                        : card.usb ? (card.q.kind === "keyboard" ? "M3 7h18v10H3z M6.5 10.5h.01 M9.5 10.5h.01 M12.5 10.5h.01 M15.5 10.5h.01 M18 10.5h.01 M7.5 14h9"
                                                      : card.q.kind === "network" ? "M5 3h14v12H5z M9 19h6 M12 15v4 M8 7h8 M8 11h5"
                                                      : "M9 3h6v5H9z M7 8h10v9a4 4 0 0 1-4 4h-2a4 4 0 0 1-4-4z M11 5v1 M13 5v1")
                                          : card.q.app && card.q.app.kind === "program" ? "M4 5h16v14H4z M7.5 9.5l3 2.5-3 2.5 M12.5 15h4"
                                          : "M12 3a9 9 0 1 0 0 18a9 9 0 1 0 0-18z M3 12h18 M12 3c2.5 2.7 3.8 5.7 3.8 9s-1.3 6.3-3.8 9 M12 3c-2.5 2.7-3.8 5.7-3.8 9s1.3 6.3 3.8 9"
                                }
                            }
                            Column {
                                width: parent.width - 58
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 2
                                Text { width: parent.width; text: win.title(card.q); color: win.t.text; wrapMode: Text.Wrap
                                       font.family: win.t.font; font.pixelSize: Theme.fs(16); font.weight: Font.DemiBold }
                                Text { width: parent.width; text: win.sub(card.q); color: win.t.muted; wrapMode: Text.Wrap
                                       font.family: win.t.font; font.pixelSize: Theme.fs(12) }
                            }
                        }

                        // Label and value, side by side
                        Repeater {
                            model: win.lines(card.q)
                            delegate: Row {
                                required property var modelData
                                width: body.width
                                spacing: 10
                                Text { width: 70; text: modelData.k; color: win.t.muted; font.family: win.t.font; font.pixelSize: Theme.fs(12.5) }
                                Text { width: parent.width - 80; text: modelData.v; color: win.t.text; wrapMode: Text.Wrap; lineHeight: 1.1
                                       font.family: win.t.font; font.pixelSize: Theme.fs(12.5) }
                            }
                        }

                        // Where and for how long (going online)
                        // What they may do (remote desktop)
                        Row {
                            visible: card.screen
                            width: parent.width
                            spacing: 10
                            Text { width: 70; anchors.verticalCenter: parent.verticalCenter; text: qsTr("Let them"); color: win.t.muted; font.family: win.t.font; font.pixelSize: Theme.fs(12.5) }
                            Segmented {
                                itemHeight: 26; fontSize: 12
                                options: [{ label: qsTr("See and use the screen"), value: "use" }, { label: qsTr("Only see it"), value: "see" }]
                                current: card.can
                                onPicked: (v) => card.can = v
                            }
                        }
                        Row {
                            visible: !card.usb && !card.screen && !card.changed && !card.incoming
                            width: parent.width
                            spacing: 10
                            Text { width: 70; anchors.verticalCenter: parent.verticalCenter; text: qsTr("Allow"); color: win.t.muted; font.family: win.t.font; font.pixelSize: Theme.fs(12.5) }
                            Segmented {
                                itemHeight: 26; fontSize: 12
                                options: [{ label: qsTr("Only %1").arg(win.site(card.q).length > 26 ? "…" + win.site(card.q).slice(-24) : win.site(card.q)), value: "site" },
                                          { label: qsTr("Any site"), value: "any" }]
                                current: card.scope
                                onPicked: (v) => card.scope = v
                            }
                        }
                        Row {
                            visible: !card.usb && !card.screen && !card.changed && !card.incoming
                            width: parent.width
                            spacing: 10
                            Text { width: 70; anchors.verticalCenter: parent.verticalCenter; text: qsTr("For"); color: win.t.muted; font.family: win.t.font; font.pixelSize: Theme.fs(12.5) }
                            Segmented {
                                itemHeight: 26; fontSize: 12
                                options: [{ label: qsTr("This time"), value: "once" },
                                          { label: card.q.app && card.q.app.kind !== "program" ? qsTr("Until %1 quits").arg(win.appName(card.q)) : qsTr("Until it quits"), value: "quit" },
                                          { label: qsTr("Always"), value: "always" }]
                                current: card.duration
                                onPicked: (v) => card.duration = v
                            }
                        }
                        // Which networks (accepting connections)
                        Row {
                            visible: card.incoming
                            width: parent.width
                            spacing: 10
                            Text { width: 70; anchors.verticalCenter: parent.verticalCenter; text: qsTr("Where"); color: win.t.muted; font.family: win.t.font; font.pixelSize: Theme.fs(12.5) }
                            Segmented {
                                itemHeight: 26; fontSize: 12
                                options: [{ label: qsTr("Only on this network"), value: "this" }, { label: qsTr("On any network"), value: "any" }]
                                current: card.network
                                onPicked: (v) => card.network = v
                            }
                        }
                        // Remember the device, or only for now
                        Row {
                            visible: card.usb
                            width: parent.width
                            spacing: 10
                            Text { width: 70; anchors.verticalCenter: parent.verticalCenter; text: qsTr("Answer"); color: win.t.muted; font.family: win.t.font; font.pixelSize: Theme.fs(12.5) }
                            Segmented {
                                itemHeight: 26; fontSize: 12
                                options: [{ label: qsTr("Remember this device"), value: true }, { label: qsTr("Until it’s unplugged"), value: false }]
                                current: card.remember
                                onPicked: (v) => card.remember = v
                            }
                        }

                        Row {
                            width: parent.width
                            spacing: 8
                            Column {
                                width: parent.width - blockButton.width - allowButton.width - 16
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 5
                                Text {
                                    width: parent.width
                                    wrapMode: Text.Wrap
                                    color: win.t.muted
                                    font.family: win.t.font; font.pixelSize: Theme.fs(11.5)
                                    text: card.screen ? (card.secondsLeft >= 0 ? qsTr("No answer in %1 s means no").arg(Math.ceil(card.secondsLeft)) : "")
                                        : card.usb ? qsTr("It stays blocked until you answer")
                                        : card.incoming ? qsTr("It stays closed until you answer")
                                        : card.secondsLeft >= 0 ? qsTr("No answer in %1 s: offline this time").arg(Math.ceil(card.secondsLeft)) : ""
                                }
                                Rectangle {
                                    visible: !card.usb && !card.incoming && card.secondsLeft >= 0
                                    width: parent.width; height: 3; radius: win.square ? 0 : 2
                                    color: Qt.alpha(win.t.text, 0.12)
                                    Rectangle { height: 3; radius: parent.radius; color: win.t.muted; width: parent.width * Math.min(1, card.secondsLeft / (card.screen ? 30 : 24)) }
                                }
                            }
                            PushButton {
                                id: blockButton
                                text: card.screen ? qsTr("Turn away") : card.changed ? qsTr("Keep offline") : qsTr("Block")
                                onClicked: Security.answer(card.q.id, { verdict: "deny", scope: card.scope, duration: card.duration, network: card.network, remember: card.remember, can: card.can })
                            }
                            PushButton {
                                id: allowButton
                                primary: true
                                text: card.changed ? qsTr("Allow new %1").arg(win.appName(card.q)) : qsTr("Allow")
                                onClicked: Security.answer(card.q.id, { verdict: "allow", scope: card.scope, duration: card.duration, network: card.network, remember: card.remember, can: card.can })
                            }
                        }

                        // What exactly is asking (going online)
                        Rectangle { visible: details.visible; width: parent.width; height: 1; color: win.t.divider !== undefined ? win.t.divider : Qt.alpha(win.t.text, 0.12) }
                        Text {
                            id: details
                            visible: !card.usb && !card.incoming && !card.changed
                            width: parent.width
                            wrapMode: Text.Wrap
                            color: win.t.muted
                            font.family: win.t.font; font.pixelSize: Theme.fs(11)
                            text: card.screen ? qsTr("This question never takes the keyboard, so nobody can answer it by typing from the other computer. While they’re connected, the top bar says Screen shared.")
                                : card.q.app ? qsTr("Details: %1 · %2, port %3, %4 · Change your answer later in Security Center.")
                                                   .arg(card.q.app.file || card.q.app.name).arg(card.q.ip || "").arg(card.q.port).arg((card.q.proto || "").toUpperCase()) : ""
                        }
                    }
                }
            }

            Rectangle {
                visible: win.list.length > 3
                width: cards.width; height: 34
                radius: win.t.popRadius
                color: win.t.popSolid
                border.width: 1; border.color: win.t.popBorder
                Text {
                    anchors.centerIn: parent
                    text: qsTr("%n more question(s) after these", "", win.list.length - 3)
                    color: win.t.muted; font.family: win.t.font; font.pixelSize: Theme.fs(12)
                }
            }

            // Notifications, for a few seconds (urgent ones until dismissed)
            Repeater {
                model: win.banners.slice(0, 3)
                delegate: NotificationCard {
                    required property var modelData
                    width: cards.width
                    banner: true
                    note: modelData
                }
            }
        }
    }
}
