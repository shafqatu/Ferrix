import QtQuick
import QtQuick.Shapes
import Ferrix.Ui

// The package's window: the app beside Applications, with an arrow between
// them. Dragging the app onto Applications (or Install…) goes on to the
// question; opening the package installs nothing.
FocusScope {
    id: view
    required property var info
    signal askRequested()
    signal closeRequested()
    readonly property var t: Theme.t
    readonly property var c: Theme.c
    readonly property string name: info.name || ""
    readonly property color ink: c.mono ? c.text : c.accent
    readonly property color accent: c.accent
    implicitHeight: col.implicitHeight + 22 + 18
    focus: true
    Keys.onReturnPressed: view.askRequested()
    Keys.onEnterPressed: view.askRequested()
    Keys.onEscapePressed: view.closeRequested()

    Column {
        id: col
        x: 26; y: 22
        width: parent.width - 52
        spacing: 4

        Item {
            width: parent.width; height: 140
            Row {
                anchors.centerIn: parent
                spacing: 34
                // The app
                Column {
                    spacing: 8
                    Item {
                        id: appSlot
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: 88; height: 88
                        PackageIcon {
                            anchors.fill: parent
                            size: 88
                            source: view.info.icon || ""
                            opacity: grab.drag.active ? 0.35 : 1
                        }
                        MouseArea {
                            id: grab
                            anchors.fill: parent
                            cursorShape: Qt.OpenHandCursor
                            drag.target: ghost
                            drag.threshold: 4
                            onPressed: {
                                const p = appSlot.mapToItem(view, 0, 0)
                                ghost.x = p.x
                                ghost.y = p.y
                            }
                            onReleased: if (grab.drag.active && view.overTarget()) view.askRequested()
                            Accessible.role: Accessible.Button
                            Accessible.name: qsTr("Drag %1 to Applications").arg(view.name)
                        }
                    }
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: Math.min(implicitWidth, 150)
                        elide: Text.ElideRight
                        text: view.name
                        color: view.c.text
                        font.family: view.t.font; font.pixelSize: Theme.fs(13); font.weight: Font.DemiBold
                    }
                }
                // The arrow
                Shape {
                    y: 44 - 12
                    width: 90; height: 24
                    ShapePath {
                        strokeColor: view.ink
                        strokeWidth: 3
                        fillColor: "transparent"
                        strokeStyle: ShapePath.DashLine
                        dashPattern: [2, 2.33]
                        capStyle: ShapePath.RoundCap
                        joinStyle: ShapePath.RoundJoin
                        PathSvg { path: "M4 12h78 M72 4l10 8l-10 8" }
                    }
                }
                // Applications
                Column {
                    spacing: 8
                    Item {
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: 88; height: 88
                        Rectangle {   // lit while the app is over it
                            visible: dropTarget.containsDrag
                            anchors.fill: parent; anchors.margins: -6
                            radius: view.c.square ? 0 : 14
                            color: view.c.mono ? view.c.bg : Qt.rgba(view.accent.r, view.accent.g, view.accent.b, 0.12)
                            border.width: 2; border.color: view.ink
                        }
                        Shape {
                            anchors.centerIn: parent
                            width: 84; height: 70
                            ShapePath {
                                strokeColor: view.t.folderStroke; strokeWidth: 1; fillColor: view.t.folderC1
                                PathSvg { path: "M4 12a6 6 0 0 1 6-6h20l6 7h38a6 6 0 0 1 6 6v41a6 6 0 0 1-6 6H10a6 6 0 0 1-6-6z" }
                            }
                            ShapePath {
                                strokeColor: view.t.folderStroke; strokeWidth: 1; fillColor: view.t.folderC2
                                PathSvg { path: "M4 22h76v38a6 6 0 0 1-6 6H10a6 6 0 0 1-6-6z" }
                            }
                            ShapePath {
                                strokeColor: view.c.mono ? "#000000" : "transparent"; strokeWidth: 1
                                fillColor: view.c.mono ? "#FFFFFF" : Qt.rgba(1, 1, 1, 0.9)
                                PathSvg { path: "M30 34h8v8h-8z M46 34h8v8h-8z M30 48h8v8h-8z M46 48h8v8h-8z" }
                            }
                        }
                        DropArea {
                            id: dropTarget
                            anchors.fill: parent; anchors.margins: -16
                            keys: ["application/x-ferrix-package"]
                        }
                    }
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: qsTr("Applications")
                        color: view.c.text
                        font.family: view.t.font; font.pixelSize: Theme.fs(13); font.weight: Font.DemiBold
                    }
                }
            }
        }

        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: qsTr("Drag %1 to Applications to install it.").arg(view.name)
            color: view.c.text
            font.family: view.t.font; font.pixelSize: Theme.fs(14)
        }
        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: [view.info.version ? qsTr("Version %1").arg(view.info.version) : "", view.info.sizeText || "",
                   qsTr("not from Ferrix’s app collection")].filter(s => s !== "").join(" · ")
            color: view.c.muted
            font.family: view.t.font; font.pixelSize: Theme.fs(12)
        }
        Item { width: 1; height: 14 }
        Item {
            width: parent.width; height: 30
            Row {
                anchors.right: parent.right
                spacing: 8
                PushButton { text: qsTr("Close"); onClicked: view.closeRequested() }
                PushButton { text: qsTr("Install…"); primary: true; onClicked: view.askRequested() }
            }
        }
    }

    // Is the dragged app over Applications? (by position, whatever order
    // the drag's events come in)
    function overTarget() {
        if (dropTarget.containsDrag) return true
        const c = ghost.mapToItem(dropTarget, ghost.width / 2, ghost.height / 2)
        return c.x >= 0 && c.y >= 0 && c.x <= dropTarget.width && c.y <= dropTarget.height
    }

    // The app on its way to Applications
    PackageIcon {
        id: ghost
        size: 88
        visible: grab.drag.active
        source: view.info.icon || ""
        Drag.active: grab.drag.active
        Drag.keys: ["application/x-ferrix-package"]
        Drag.hotSpot.x: width / 2
        Drag.hotSpot.y: height / 2
    }
}
