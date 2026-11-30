import QtQuick
import Ferrix.Ui
import Ferrix.Shell

// Calendar and notifications. Notifications arrive with a later milestone;
// until then this says so instead of pretending.
Item {
    id: panel
    readonly property var t: Theme.t
    width: 320
    height: col.implicitHeight + 28
    property date shown: new Date()

    Column {
        id: col
        x: 14; y: 14
        width: parent.width - 28
        spacing: 10

        Text { text: Shell.longDateText; color: panel.t.text; font.family: panel.t.font; font.pixelSize: 16; font.weight: Font.DemiBold }

        Row {
            width: parent.width
            Text { width: parent.width - 60; text: Qt.formatDate(panel.shown, "MMMM yyyy"); color: panel.t.muted; font.family: panel.t.font; font.pixelSize: 12; font.weight: Font.Medium }
            Repeater {
                model: ["‹", "›"]
                delegate: Rectangle {
                    required property var modelData
                    required property int index
                    width: 26; height: 22; radius: 5
                    color: navMouse.containsMouse ? panel.t.hover : "transparent"
                    Text { anchors.centerIn: parent; text: modelData; color: panel.t.text; font.family: panel.t.font; font.pixelSize: 16 }
                    MouseArea { id: navMouse; anchors.fill: parent; hoverEnabled: true; onClicked: { const d = new Date(panel.shown); d.setMonth(d.getMonth() + (index === 0 ? -1 : 1)); panel.shown = d } }
                }
            }
        }
        Grid {
            columns: 7; columnSpacing: 2; rowSpacing: 2
            Repeater {
                model: ["M", "T", "W", "T", "F", "S", "S"]
                delegate: Text { required property var modelData; width: 40; horizontalAlignment: Text.AlignHCenter; text: modelData; color: panel.t.muted; font.family: panel.t.font; font.pixelSize: 11 }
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
                        font.family: panel.t.font; font.pixelSize: 13; font.weight: modelData.today ? Font.DemiBold : Font.Normal
                    }
                }
            }
        }

        Rectangle { width: parent.width; height: 1; color: panel.t.divider }
        Text { text: "Notifications"; color: panel.t.muted; font.family: panel.t.font; font.pixelSize: 11; font.weight: Font.Medium }
        Text { width: parent.width; text: "Apps can't send notifications yet. That arrives with the app milestone."; color: panel.t.muted; font.family: panel.t.font; font.pixelSize: 12; wrapMode: Text.Wrap }
    }
}
