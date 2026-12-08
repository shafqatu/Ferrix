import QtQuick
import Ferrix.Ui
import Ferrix.Shell

// The top bar's status items with this computer's live facts.
StatusRow {
    // Ferrix's VPN, hotspot and metered networks, from the security service
    // (NetExtras), beside the network item (barmodel.js: net.vpnState…)
    readonly property var netSigns: {
        if (!NetExtras.present) return ({})
        const v = NetExtras.vpn, h = NetExtras.hotspot, n = NetExtras.network
        const list = v.list || []
        let name = ""
        for (let i = 0; i < list.length; ++i) if (list[i].id === v.active) name = list[i].name || ""
        // Tailscale (an add-on) and its exit node, by the device's name
        const ts = NetExtras.tailscale || {}
        let exitName = ""
        const peers = ts.peers || []
        for (let i = 0; i < peers.length; ++i) if (peers[i].id === ts.exitNode) exitName = peers[i].name || ""
        return {
            vpnState: v.state || "off", vpnName: name, vpnBlocked: v.blocked === true,
            // Post-quantum keys (Rosenpass) of the VPN on: on|starting|plain|waiting, "" off
            vpnPq: (v.pqLive && v.pqLive.state !== "off") ? v.pqLive.state : "",
            tsState: ts.state || "", tsTailnet: ts.tailnet || "", tsExit: exitName,
            hotspotOn: h.on === true, hotspotDevices: (h.devices || []).filter(x => !x.blocked).length,
            metered: n.metered === true, meteredName: n.name || ""
        }
    }
    // The built-in assistant's light (Ai, src/common/aiclient.h): only while
    // it's on; whom it works for comes from the service (the app that asked,
    // or the file it reads)
    readonly property var aiLight: {
        if (!Ai.present || !Ai.on) return ({ show: false })
        const s = Ai.status
        const w = s.working || {}
        const handed = w.handed || []
        let who = w.source || ""
        if (w.kind === "file" && handed.length > 0 && handed[0].label) who = handed[0].label
        let min = 0
        if (s.state === "paused" && (s.pausedUntil || 0) > 0) {
            void Shell.timeText   // once a minute
            min = Math.max(1, Math.ceil((s.pausedUntil - Date.now() / 1000) / 60))
        }
        return { show: true, state: s.state || "ready", who: who, pausedMin: min }
    }
    input: ({
        style: Shell.topBar.style, size: Shell.topBar.size, activity: Shell.topBar.activity,
        meters: Shell.topBar.meters || {}, custom: Shell.topBar.custom || {},
        net: Object.assign({}, Shell.network, netSigns), sound: Shell.sound, bat: Shell.battery, bt: Shell.bluetooth || {}, sec: Shell.security,
        privacy: Shell.privacy || {}, act: Shell.activity,
        remote: ({
            on: !!(Security.status.remote && (Security.status.remote.login.on || Security.status.remote.desktop.on)),
            count: (Security.status.remote ? Security.status.remote.login.sessions.length : 0) + RemoteDesktop.sessions.length,
            shared: RemoteDesktop.sessions.length
        }), notes: Notifications.unread, notesPresent: true, updates: 0,
        time: Shell.timeText, date: Shell.dateText, longDate: Shell.longDateText,
        week: Shell.weekText, longWeek: Shell.longWeekText,
        day: Shell.dateText !== "" ? new Date().getDate() : 1,
        ai: aiLight,
        // An alarm within the next 24 hours (Ferrix Clocks, clocks.h): the bar's small alarm clock
        alarm: Clocks.nextAlarm.at ? ({ on: true, time: Qt.formatTime(new Date(Clocks.nextAlarm.at), "HH:mm"),
                                       tip: Clocks.nextAlarm.snoozed ? qsTr("Alarm snoozed until %1").arg(Qt.formatTime(new Date(Clocks.nextAlarm.at), "HH:mm"))
                                                                   : qsTr("Alarm at %1").arg(Qt.formatDateTime(new Date(Clocks.nextAlarm.at), "ddd HH:mm"))
                                                                     + (Clocks.nextAlarm.name ? " · " + Clocks.nextAlarm.name : "") }) : ({ on: false }),
        // Ferrix Weather beside the clock (weather.h; Desktop & Dock › bar.weather)
        weather: Object.assign({ on: Shell.prefs["bar.weather"] !== false, dark: Theme.t.dark === true || Theme.t.barText === "#FFFFFF" }, Weather.bar)
    })
}
