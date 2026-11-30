import QtQuick
import Ferrix.Ui
import Ferrix.Shell

// Security status: only what is true on this computer right now. The full
// Security Center, with controls, arrives with milestone M5.
Item {
    id: panel
    readonly property var t: Theme.t
    width: 340
    height: col.implicitHeight + 28

    readonly property var rows: [
        { label: "Verified system", ok: Shell.security.verifiedBoot === true, hint: Shell.security.verifiedBoot ? "Every file checked at boot" : "Not yet: image signing is a later milestone" },
        { label: "Disk encryption", ok: Shell.security.diskEncrypted === true, hint: Shell.security.diskEncrypted ? "Your data is encrypted at rest" : "Not yet: arrives with the installer" },
        { label: "Firewall", ok: Shell.security.firewall === true, hint: Shell.security.firewall ? "Incoming connections are blocked" : "Not installed yet (milestone M5)" },
        { label: "App network control", ok: Shell.security.appFirewall === true, hint: Shell.security.appFirewall ? "Apps ask before going online" : "Not installed yet (milestone M5)" },
        { label: "USB device control", ok: Shell.security.usbGuard === true, hint: Shell.security.usbGuard ? "New devices need your approval" : "Not installed yet (milestone M5)" },
        { label: "No X11", ok: Shell.security.x11 === false, hint: "Apps can't read each other's windows or keystrokes" }
    ]

    Column {
        id: col
        x: 14; y: 14
        width: parent.width - 28
        spacing: 8
        Text { text: "Security"; color: panel.t.text; font.family: panel.t.font; font.pixelSize: 15; font.weight: Font.DemiBold }
        Rectangle {
            visible: Shell.security.developmentBuild === true
            width: parent.width; height: 48
            radius: panel.t.popRadius > 0 ? 7 : 0
            color: panel.t.pillBg
            Text {
                anchors.fill: parent; anchors.margins: 10
                text: "Development build. It has a test account and no protections yet. Never use it with real data."
                color: panel.t.pillText; font.family: panel.t.font; font.pixelSize: 11; wrapMode: Text.Wrap
                verticalAlignment: Text.AlignVCenter
            }
        }
        Repeater {
            model: panel.rows
            delegate: Row {
                required property var modelData
                width: col.width
                spacing: 10
                Rectangle { y: 6; width: 8; height: 8; radius: 4; color: modelData.ok ? panel.t.okDot : panel.t.warnDot }
                Column {
                    width: parent.width - 18
                    Text { text: modelData.label; color: panel.t.text; font.family: panel.t.font; font.pixelSize: 13; font.weight: Font.Medium }
                    Text { width: parent.width; text: modelData.hint; color: panel.t.muted; font.family: panel.t.font; font.pixelSize: 11; wrapMode: Text.Wrap }
                }
            }
        }
    }
}
