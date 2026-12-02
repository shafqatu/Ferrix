import QtQuick
import Ferrix.Ui
import Ferrix.Shell

// Snap layouts: halves, quarters, or fill the screen.
Item {
    id: picker
    property int viewId: 0
    readonly property var t: Theme.t
    width: parent.width
    height: 86

    component Zone: Rectangle {
        property string slot: ""
        radius: 3
        color: zm.containsMouse ? picker.t.accent : (picker.t.dark ? Qt.rgba(1, 1, 1, 0.3) : Qt.rgba(255 / 255, 255 / 255, 255 / 255, 0.85))
        border.width: picker.t.style === "mono" ? 1 : 0; border.color: "#000000"
        MouseArea { id: zm; anchors.fill: parent; hoverEnabled: true; onClicked: { Shell.snapWindow(picker.viewId, slot); Shell.closePanels() } }
    }

    Text { x: 10; y: 4; text: "Snap layouts"; color: picker.t.muted; font.family: picker.t.font; font.pixelSize: Theme.fs(11); font.weight: Font.Medium }
    Row {
        x: 10; y: 24
        spacing: 8
        Rectangle {
            width: 66; height: 44; radius: 6; color: picker.t.tOff
            Grid { anchors.fill: parent; anchors.margins: 3; columns: 2; spacing: 3
                Zone { slot: "l"; width: 28.5; height: 38 } Zone { slot: "r"; width: 28.5; height: 38 } }
        }
        Rectangle {
            width: 66; height: 44; radius: 6; color: picker.t.tOff
            Grid { anchors.fill: parent; anchors.margins: 3; columns: 2; spacing: 3
                Zone { slot: "tl"; width: 28.5; height: 17.5 } Zone { slot: "tr"; width: 28.5; height: 17.5 }
                Zone { slot: "bl"; width: 28.5; height: 17.5 } Zone { slot: "br"; width: 28.5; height: 17.5 } }
        }
        Rectangle {
            width: 66; height: 44; radius: 6; color: picker.t.tOff
            Zone { slot: "c"; anchors.fill: parent; anchors.margins: 3 }
        }
    }
    Text { x: 10; y: 70; text: "Or drag a window to an edge"; color: picker.t.muted; font.family: picker.t.font; font.pixelSize: Theme.fs(10) }
}
