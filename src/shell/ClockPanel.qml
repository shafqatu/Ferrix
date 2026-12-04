import QtQuick
import Ferrix.Ui
import Ferrix.Shell

// Calendar and notifications (the desktop mockup's clock panel): the month,
// then what apps have told you, newest first, each with its buttons. Opening
// the panel counts as having seen them (the bell's number goes).
Item {
    id: panel
    readonly property var t: Theme.t
    width: 340
    height: col.implicitHeight + 28
    property date shown: new Date()
    // Seen once the panel is open (Popup shows it while Shell.openPanel is "clock")
    readonly property bool open: Shell.openPanel === "clock"
    onOpenChanged: if (open) Notifications.markRead()

    Column {
        id: col
        x: 14; y: 14
        width: parent.width - 28
        spacing: 10

        Text { text: Shell.longDateText; color: panel.t.text; font.family: panel.t.font; font.pixelSize: Theme.fs(16); font.weight: Font.DemiBold }

        Row {
            width: parent.width
            Text { width: parent.width - 60; text: Qt.formatDate(panel.shown, "MMMM yyyy"); color: panel.t.muted; font.family: panel.t.font; font.pixelSize: Theme.fs(12); font.weight: Font.Medium }
            Repeater {
                model: ["‹", "›"]
                delegate: Rectangle {
                    required property var modelData
                    required property int index
                    width: 26; height: 22; radius: 5
                    color: navMouse.containsMouse ? panel.t.hover : "transparent"
                    Text { anchors.centerIn: parent; text: modelData; color: panel.t.text; font.family: panel.t.font; font.pixelSize: Theme.fs(16) }
                    MouseArea { id: navMouse; anchors.fill: parent; hoverEnabled: true; onClicked: { const d = new Date(panel.shown); d.setMonth(d.getMonth() + (index === 0 ? -1 : 1)); panel.shown = d } }
                }
            }
        }
        // The month, Monday first, with each row's ISO week number in front
        // (the same number the top bar shows as "W49")
        Grid {
            id: calGrid
            columns: 8; columnSpacing: 2; rowSpacing: 2
            readonly property var days: Shell.calendarDays(panel.shown.getFullYear(), panel.shown.getMonth() + 1)
            Repeater {
                model: [qsTr("Wk"), "M", "T", "W", "T", "F", "S", "S"]
                delegate: Text {
                    required property var modelData
                    required property int index
                    width: index === 0 ? 28 : 37; horizontalAlignment: Text.AlignHCenter; text: modelData
                    color: panel.t.muted; opacity: index === 0 ? 0.7 : 1
                    font.family: panel.t.font; font.pixelSize: Theme.fs(index === 0 ? 10 : 11)
                }
            }
            Repeater {
                model: {
                    const out = []
                    const days = calGrid.days
                    for (let i = 0; i < days.length; ++i) {
                        if (i % 7 === 0) out.push({ isWeek: true, week: days[i].week, now: days.slice(i, i + 7).some((d) => d.today) })
                        out.push(days[i])
                    }
                    return out
                }
                delegate: Rectangle {
                    required property var modelData
                    readonly property bool isWeek: modelData.isWeek === true
                    readonly property bool thisWeek: isWeek && modelData.now === true
                    width: isWeek ? 28 : 37; height: 30; radius: panel.t.popRadius > 0 ? 6 : 0
                    color: !isWeek && modelData.today ? panel.t.accent : "transparent"
                    Accessible.role: Accessible.StaticText
                    Accessible.name: isWeek ? qsTr("Week %1").arg(modelData.week) : String(modelData.day)
                    Text {
                        anchors.centerIn: parent
                        text: parent.isWeek ? modelData.week : modelData.day
                        color: parent.isWeek ? (parent.thisWeek ? panel.t.accent : panel.t.muted)
                             : modelData.today ? panel.t.onAccent : (modelData.inMonth ? panel.t.text : panel.t.muted)
                        opacity: parent.isWeek ? (parent.thisWeek ? 1 : 0.7) : (modelData.inMonth ? 1 : 0.5)
                        font.family: panel.t.font
                        font.pixelSize: Theme.fs(parent.isWeek ? 10.5 : 13)
                        font.weight: !parent.isWeek && modelData.today || parent.thisWeek ? Font.DemiBold : Font.Normal
                        font.underline: parent.thisWeek && panel.t.style === "mono"   // Mono has no colour to mark it with
                    }
                }
            }
        }

        Rectangle { width: parent.width; height: 1; color: panel.t.divider }
        Row {
            width: parent.width
            Text { width: parent.width - clearAll.width; text: qsTr("Notifications"); color: panel.t.muted; font.family: panel.t.font; font.pixelSize: Theme.fs(11); font.weight: Font.Medium }
            Text {
                id: clearAll
                visible: Notifications.items.length > 0
                text: qsTr("Clear all"); color: panel.t.accent; font.family: panel.t.font; font.pixelSize: Theme.fs(11)
                MouseArea { anchors.fill: parent; anchors.margins: -4; Accessible.role: Accessible.Button; Accessible.name: qsTr("Clear all notifications"); onClicked: Notifications.clearAll() }
            }
        }
        Text {
            visible: Notifications.quiet
            width: parent.width; wrapMode: Text.Wrap
            text: {
                const why = Notifications.quietReason
                const s = Notifications.settings
                return why === "schedule" ? qsTr("Do Not Disturb is on until %1. Security questions still come through.").arg(s.to)
                     : why === "sharing" ? qsTr("Do Not Disturb is on while the screen is shared or recorded. Security questions still come through.")
                     : why === "fullscreen" ? qsTr("Do Not Disturb is on while an app is full screen. Security questions still come through.")
                     : qsTr("Do Not Disturb is on. Security questions still come through.")
            }
            color: panel.t.muted; font.family: panel.t.font; font.pixelSize: Theme.fs(12)
        }
        Text {
            visible: Notifications.items.length === 0
            width: parent.width; wrapMode: Text.Wrap
            text: qsTr("Nothing new.")
            color: panel.t.muted; font.family: panel.t.font; font.pixelSize: Theme.fs(12)
        }
        Repeater {
            model: Notifications.items.slice(0, 6)
            delegate: NotificationCard { width: col.width; note: modelData; required property var modelData }
        }
        Text {
            visible: Notifications.items.length > 6
            text: qsTr("%n more", "", Notifications.items.length - 6)
            color: panel.t.muted; font.family: panel.t.font; font.pixelSize: Theme.fs(11)
        }
    }
}
