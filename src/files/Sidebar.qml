import QtQuick
import QtQuick.Window
import Ferrix.Ui
import Ferrix.App
import Ferrix.Files

// The left column from the design: window buttons, places, the disk's status.
Item {
    id: side
    required property Window window
    required property string currentPath
    property real radius: 0
    signal placeClicked(string path)
    readonly property var t: Theme.t
    readonly property bool solid: Theme.level === "Basic"

    // Background, rounded on the left only (the clip squares the right side)
    Item {
        anchors.fill: parent
        clip: true
        Rectangle {
            id: sideFill
            width: parent.width + side.radius + 1; height: parent.height
            radius: side.radius
            readonly property color flat: side.solid ? side.t.sideSolid : side.t.sideBg
            gradient: Gradient {
                GradientStop { position: 0; color: side.t.sideGrad.length === 2 ? side.t.sideGrad[0] : sideFill.flat }
                GradientStop { position: 1; color: side.t.sideGrad.length === 2 ? side.t.sideGrad[1] : sideFill.flat }
            }
            // Glass: the glossy top half
            Rectangle {
                visible: side.t.sideGloss && !side.solid
                anchors.fill: parent; radius: parent.radius
                gradient: Gradient {
                    GradientStop { position: 0.0; color: Qt.rgba(1, 1, 1, 0.30) }
                    GradientStop { position: 0.46; color: Qt.rgba(1, 1, 1, 0.10) }
                    GradientStop { position: 0.54; color: Qt.rgba(1, 1, 1, 0.02) }
                    GradientStop { position: 1.0; color: Qt.rgba(1, 1, 1, 0.10) }
                }
            }
        }
    }
    Rectangle { anchors.right: parent.right; width: side.t.sideBorderWidth; height: parent.height; color: side.t.sideBorder }

    component PlaceRow: Rectangle {
        id: row
        required property var modelData
        readonly property bool on: side.currentPath === modelData.path
        width: parent ? parent.width : 0
        height: 30
        radius: side.t.appRadius > 0 ? 5 : 0
        readonly property color flat: on ? side.t.selBg : (mouse.containsMouse ? side.t.sideHover : "transparent")
        gradient: Gradient {
            GradientStop { position: 0; color: row.on && side.t.selGrad.length === 2 ? side.t.selGrad[0] : row.flat }
            GradientStop { position: 1; color: row.on && side.t.selGrad.length === 2 ? side.t.selGrad[1] : row.flat }
        }
        Accessible.role: Accessible.Button
        Accessible.name: modelData.label
        Row {
            x: 8; anchors.verticalCenter: parent.verticalCenter
            spacing: 10
            PathIcon { anchors.verticalCenter: parent.verticalCenter; size: 16; path: row.modelData.icon; color: row.on ? side.t.selIcon : side.t.sideMuted }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: row.modelData.label
                color: row.on ? side.t.selText : side.t.sideText
                font.family: side.t.font; font.pixelSize: 13
            }
        }
        MouseArea { id: mouse; anchors.fill: parent; hoverEnabled: true; onClicked: side.placeClicked(row.modelData.path) }
    }

    Column {
        x: 10; y: 12
        width: parent.width - 20
        spacing: 2

        // Window buttons; the rest of the row moves the window.
        Item {
            width: parent.width; height: 28
            MouseArea {
                anchors.fill: parent
                property point pressAt
                onPressed: (e) => pressAt = Qt.point(e.x, e.y)
                onPositionChanged: (e) => { if (pressed && (Math.abs(e.x - pressAt.x) > 3 || Math.abs(e.y - pressAt.y) > 3)) WindowControl.startMove(side.window) }
                onDoubleClicked: WindowControl.toggleMaximize(side.window)
            }
            WindowButtons {
                x: 4; anchors.verticalCenter: parent.verticalCenter
                active: side.window.active
                maximized: side.window.visibility === Window.Maximized
                onCloseClicked: side.window.close()
                onMinimizeClicked: WindowControl.minimize(side.window)
                onMaximizeClicked: WindowControl.toggleMaximize(side.window)
            }
        }
        Item { width: 1; height: 14 }
        Text {
            leftPadding: 8; bottomPadding: 4
            text: qsTr("Places")
            color: side.t.sideMuted; font.family: side.t.font; font.pixelSize: 11; font.weight: Font.Medium
        }
        Repeater { model: FileOps.places.filter(p => p.section === "places"); delegate: PlaceRow {} }
        Text {
            leftPadding: 8; topPadding: 14; bottomPadding: 4
            text: qsTr("Other")
            color: side.t.sideMuted; font.family: side.t.font; font.pixelSize: 11; font.weight: Font.Medium
        }
        Repeater { model: FileOps.places.filter(p => p.section === "other"); delegate: PlaceRow {} }
    }

    // The disk's real state, not a promise: development images are not encrypted.
    Row {
        x: 18; anchors.bottom: parent.bottom; anchors.bottomMargin: 14
        spacing: 8
        PathIcon {
            anchors.verticalCenter: parent.verticalCenter
            size: 14
            color: FileOps.diskEncrypted ? side.t.sideMuted : side.t.warnDot
            path: FileOps.diskEncrypted ? "M6 11h12v9H6z M8 11V8a4 4 0 0 1 8 0v3" : "M6 11h12v9H6z M8 11V8a4 4 0 0 1 7.5-2"
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: FileOps.diskEncrypted ? qsTr("Disk encrypted") : qsTr("Disk not encrypted")
            color: side.t.sideMuted; font.family: side.t.font; font.pixelSize: 12
        }
    }
}
