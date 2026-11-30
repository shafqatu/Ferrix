import QtQuick
import Ferrix.Ui

// An app icon on a tinted tile, as in the design. The tint comes from the
// app's id so each app keeps its colour.
Item {
    id: tile
    property string appId: ""
    property string icon: ""
    property int size: 48
    property int radius: Theme.t.tileRadius
    readonly property var t: Theme.t
    width: size; height: size

    readonly property var palette: ["#DBEAFE", "#E0E7FF", "#FCE7F3", "#FEE2E2", "#FFEDD5", "#DCFCE7", "#CCFBF1", "#E2E8F0", "#FEF3C7", "#EDE9FE"]
    function tint(id) {
        let h = 0
        for (let i = 0; i < id.length; i++) h = (h * 31 + id.charCodeAt(i)) & 0x7fffffff
        return palette[h % palette.length]
    }

    Rectangle {
        anchors.fill: parent
        radius: tile.radius
        color: tile.t.iconMono ? "#FFFFFF" : (tile.t.dark ? Qt.rgba(1, 1, 1, 0.14) : tile.tint(tile.appId))
        border.width: 1
        border.color: tile.t.tileBorder
        Rectangle {   // gel gloss
            visible: tile.t.tileGloss
            anchors.fill: parent; anchors.margins: 1; radius: Math.max(0, tile.radius - 1)
            gradient: Gradient { GradientStop { position: 0; color: Qt.rgba(1, 1, 1, 0.8) } GradientStop { position: 0.49; color: Qt.rgba(1, 1, 1, 0.2) } GradientStop { position: 0.51; color: Qt.rgba(1, 1, 1, 0) } GradientStop { position: 1; color: Qt.rgba(1, 1, 1, 0) } }
        }
        Item {   // bevel for the classic themes
            visible: tile.t.bevel
            anchors.fill: parent; anchors.margins: 1
            Rectangle { anchors { left: parent.left; right: parent.right; top: parent.top } height: 1; color: tile.t.bevelLight }
            Rectangle { anchors { left: parent.left; top: parent.top; bottom: parent.bottom } width: 1; color: tile.t.bevelLight }
            Rectangle { anchors { left: parent.left; right: parent.right; bottom: parent.bottom } height: 1; color: tile.t.bevelDark }
            Rectangle { anchors { right: parent.right; top: parent.top; bottom: parent.bottom } width: 1; color: tile.t.bevelDark }
        }
    }
    Image {
        anchors.centerIn: parent
        width: Math.round(tile.size * 0.62); height: width
        source: tile.icon !== "" ? "image://icon/" + tile.icon : ""
        sourceSize: Qt.size(width * 2, height * 2)
        smooth: true
        asynchronous: true
    }
}
