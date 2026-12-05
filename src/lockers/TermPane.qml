import QtQuick
import Ferrix.Ui
import Ferrix.Lockers
import "TerminalLooks.js" as Looks

// A terminal inside a container or box, in Ferrix Terminal's look for the
// theme (its colours, type and cursor), with a line saying what "root" means
// in there, and a way to open the same in Ferrix Terminal.
Rectangle {
    id: pane
    property var command: []
    property string title: ""
    property string note: ""
    signal closeAsked()
    readonly property var look: Looks.look(Theme.name, Theme.level, Theme.t.accent, Theme.night)
    radius: Look.ir
    color: look.bg
    border.width: 1
    border.color: Look.mono || Look.gray ? Look.ink : Qt.rgba(1, 1, 1, Look.dark ? 0.12 : 0)
    clip: true

    Rectangle {
        id: bar
        width: parent.width; height: 30
        color: Look.lightTerm ? (Look.mono ? Look.paper : "#E4E4E4") : Qt.rgba(1, 1, 1, 0.05)
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Look.lightTerm ? Look.ink : Qt.rgba(1, 1, 1, 0.08) }
        Row {
            x: 10; anchors.verticalCenter: parent.verticalCenter
            spacing: 8
            Text { anchors.verticalCenter: parent.verticalCenter; text: pane.title; color: pane.look.fg; font.family: Theme.t.font; font.pixelSize: Theme.fs(12); font.weight: Font.DemiBold }
            Rectangle {
                visible: pane.note !== ""
                anchors.verticalCenter: parent.verticalCenter
                width: noteText.implicitWidth + 14; height: 18
                radius: Look.pillR
                color: Look.mono ? Look.ink : (Look.gray ? "#FFF7D6" : Qt.rgba(251 / 255, 191 / 255, 36 / 255, 0.16))
                border.width: Look.gray ? 1 : 0; border.color: "#000000"
                Text { id: noteText; anchors.centerIn: parent; text: pane.note; color: Look.mono ? Look.paper : (Look.gray ? "#7A4B00" : "#FCD34D"); font.family: Theme.t.font; font.pixelSize: Theme.fs(10.5) }
            }
        }
        Row {
            anchors.right: parent.right; anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            spacing: 12
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Open in Ferrix Terminal")
                color: Look.lightTerm ? Look.ink : Qt.rgba(1, 1, 1, 0.7); font.family: Theme.t.font; font.pixelSize: Theme.fs(11); font.underline: openMouse.containsMouse
                Accessible.role: Accessible.Button
                Accessible.name: text
                MouseArea { id: openMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: Lockers.openTerminal(pane.command) }
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: "✕"
                color: Look.lightTerm ? Look.ink : Qt.rgba(1, 1, 1, 0.7); font.pixelSize: Theme.fs(12)
                MouseArea { anchors.fill: parent; anchors.margins: -6; cursorShape: Qt.PointingHandCursor; onClicked: pane.closeAsked() }
                Accessible.role: Accessible.Button; Accessible.name: qsTr("Close the terminal")
            }
        }
    }
    TerminalView {
        id: term
        anchors.top: bar.bottom; anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
        anchors.rightMargin: 4
        focus: true
        fillBackground: true
        monochrome: Theme.name === "Mono"
        background: pane.look.bg
        foreground: pane.look.fg
        palette: pane.look.palette
        cursorColor: pane.look.cursor
        cursorText: pane.look.cursorText
        cursorShape: pane.look.cursorShape
        selectionColor: pane.look.selection
        selectionText: pane.look.selectionText !== "" ? pane.look.selectionText : "transparent"
        fontFamily: Theme.t.monoFont
        fontSize: Math.round((pane.look.size - 1) * Theme.textScale)
        lineHeight: pane.look.lineHeight
        padding: 10
        Component.onCompleted: { start("", pane.command); forceActiveFocus() }
        onRunningChanged: if (!running) pane.closeAsked()
    }
}
