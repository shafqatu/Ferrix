import QtQuick
import Ferrix.Ui
import Ferrix.Installer

// A Linux box's tag: its letter on its colour (the badge Lockers puts on its
// apps), D for the Debian apps box, F for the Fedora box.
Rectangle {
    id: tag
    property string letter: "D"
    property color hue: "#BE123C"
    property int size: 20
    width: size; height: size
    radius: Theme.c.square ? 0 : Math.round(size * 0.28)
    color: Look.mono ? "#000000" : hue
    border.width: Look.mono ? 1 : 0
    border.color: "#FFFFFF"
    Text {
        anchors.centerIn: parent
        text: tag.letter
        color: "#FFFFFF"
        font.family: Theme.t.font; font.weight: Font.Black; font.pixelSize: Math.round(tag.size * 0.58)
    }
}
