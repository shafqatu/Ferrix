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
        Grid {
            columns: 7; columnSpacing: 2; rowSpacing: 2
            Repeater {
                model: ["M", "T", "W", "T", "F", "S", "S"]
                delegate: Text { required property var modelData; width: 40; horizontalAlignment: Text.AlignHCenter; text: modelData; color: panel.t.muted; font.family: panel.t.font; font.pixelSize: Theme.fs(11) }
            }
            Repeater {
                model: Shell.calendarDays(panel.shown.getFullYear(), panel.shown.getMonth() + 1)
                delegate: Rectangle {
                    required property var modelData
                    width: 40; height: 30; radius: panel.t.popRadius > 0 ? 6 : 0
                    color: modelData.today ? panel.t.accent : "transparent"
                    Text {
                        anchors.centerIn: parent
                        text: modelData.day
                        color: modelData.today ? panel.t.onAccent : (modelData.inMonth ? panel.t.text : panel.t.muted)
                        opacity: modelData.inMonth ? 1 : 0.5
                        font.family: panel.t.font; font.pixelSize: Theme.fs(13); font.weight: modelData.today ? Font.DemiBold : Font.Normal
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
