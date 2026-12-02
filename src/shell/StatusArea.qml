import QtQuick
import Ferrix.Ui
import Ferrix.Shell

// The top bar's status items with this computer's live facts.
StatusRow {
    input: ({
        style: Shell.topBar.style, size: Shell.topBar.size, activity: Shell.topBar.activity,
        meters: Shell.topBar.meters || {}, custom: Shell.topBar.custom || {},
        net: Shell.network, sound: Shell.sound, bat: Shell.battery, bt: Shell.bluetooth || {}, sec: Shell.security,
        privacy: Shell.privacy || {}, act: Shell.activity,
        remote: ({
            on: !!(Security.status.remote && (Security.status.remote.login.on || Security.status.remote.desktop.on)),
            count: (Security.status.remote ? Security.status.remote.login.sessions.length : 0) + RemoteDesktop.sessions.length,
            shared: RemoteDesktop.sessions.length
        }), notes: Notifications.unread, notesPresent: true, updates: 0,
        time: Shell.timeText, date: Shell.dateText, longDate: Shell.longDateText,
        day: Shell.dateText !== "" ? new Date().getDate() : 1
    })
}
