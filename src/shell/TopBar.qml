import QtQuick
import QtQuick.Window
import QtQuick.Shapes
import Ferrix.Ui
import Ferrix.Shell

// The top bar: launcher, overview and the focused app on the left; the AI
// assistant (later), security, quick settings and the clock on the right.
Window {
    id: win
    visible: false
    color: "transparent"
    flags: Qt.FramelessWindowHint
    height: t.barHeight
    width: Screen.width
    readonly property var t: Theme.t
    Component.onCompleted: {
        Layer.setup(win, Layer.Top, Layer.AnchorTop | Layer.AnchorLeft | Layer.AnchorRight,
                    height, Layer.KeyboardNone, "ferrix-bar")
        visible = true
    }

    Repainter { id: repaint }
    Connections { target: Shell; function onRepaintRequested() { repaint.kick() } }
    Item {
    anchors.fill: parent
    opacity: win.width > 1 && win.height > 1 ? 1 : 0   // see Popup.qml
    Glass { kind: "bar"; anchors.fill: parent; shadow: false }
    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: win.t.barBorder }

    // Left: launcher, overview, app menu.
    Row {
        anchors { left: parent.left; leftMargin: 6; verticalCenter: parent.verticalCenter }
        spacing: 2
        BarButton {
            tip: "Launcher (Super)"
            active: Shell.openPanel === "launcher"
            width: 34
            onClicked: Shell.toggleLauncher()
            Mark { size: 19; ink: win.t.barText; accent: win.t.accent }
        }
        BarButton {
            tip: "Overview (Super+Tab)"
            width: 32
            onClicked: Shell.toggleOverview()
            Shape {
                width: 16; height: 16
                ShapePath {
                    strokeColor: win.t.barText; strokeWidth: 2; fillColor: "transparent"; joinStyle: ShapePath.RoundJoin
                    PathMove { x: 2; y: 3 } PathLine { x: 9.5; y: 3 } PathLine { x: 9.5; y: 8.5 } PathLine { x: 2; y: 8.5 } PathLine { x: 2; y: 3 }
                    PathMove { x: 6.5; y: 7.5 } PathLine { x: 14; y: 7.5 } PathLine { x: 14; y: 13 } PathLine { x: 6.5; y: 13 } PathLine { x: 6.5; y: 7.5 }
                }
            }
        }
        BarButton {
            visible: Shell.focused.name !== undefined
            active: Shell.openPanel === "appmenu"
            onClicked: Shell.togglePanel("appmenu")
            Text { text: Shell.focused.name || ""; color: win.t.barText; font.family: win.t.font; font.pixelSize: 13; font.weight: Font.DemiBold }
            Shape {
                width: 10; height: 10; anchors.verticalCenter: parent.verticalCenter
                ShapePath { strokeColor: win.t.barText; strokeWidth: 2.2; fillColor: "transparent"; capStyle: ShapePath.RoundCap; joinStyle: ShapePath.RoundJoin
                    PathMove { x: 2; y: 3.5 } PathLine { x: 5; y: 6.5 } PathLine { x: 8; y: 3.5 } }
            }
        }
    }

    // Right: security, quick settings, clock.
    Row {
        anchors { right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter }
        spacing: 2
        BarButton {
            tip: "Security status"
            active: Shell.openPanel === "security"
            width: 32
            onClicked: Shell.togglePanel("security")
            Item {
                width: 16; height: 16
                Shape {
                    anchors.fill: parent
                    ShapePath { strokeColor: win.t.barText; strokeWidth: 1.9; fillColor: "transparent"; capStyle: ShapePath.RoundCap; joinStyle: ShapePath.RoundJoin
                        PathMove { x: 8; y: 1.5 } PathLine { x: 13; y: 3.6 } PathLine { x: 13; y: 7.2 }
                        PathCubic { x: 13; y: 10.5; control1X: 13; control1Y: 9; control2X: 11.5; control2Y: 11.5 }
                        PathCubic { x: 8; y: 14.5; control1X: 11; control1Y: 12.5; control2X: 9.5; control2Y: 14 }
                        PathCubic { x: 3; y: 7.2; control1X: 5; control1Y: 13.5; control2X: 3; control2Y: 10.5 }
                        PathLine { x: 3; y: 3.6 } PathLine { x: 8; y: 1.5 }
                        PathMove { x: 5.8; y: 8 } PathLine { x: 7.3; y: 9.5 } PathLine { x: 10.3; y: 6.5 } }
                }
                // Development builds are not verified yet: say so with the warning dot.
                Rectangle { visible: Shell.security.developmentBuild === true; x: 11; y: -1; width: 6; height: 6; radius: 3; color: win.t.warnDot; border.width: 1.5; border.color: win.t.barSolid }
            }
        }
        BarButton {
            tip: "Quick settings"
            active: Shell.openPanel === "quick"
            onClicked: Shell.togglePanel("quick")
            // Network: Wi-Fi arcs, or a cable plug for a wired link.
            Item {
                width: 16; height: 16
                opacity: Shell.network.up ? 1 : 0.45
                Shape {
                    visible: Shell.network.type !== "wired"
                    anchors.fill: parent
                    ShapePath { strokeColor: win.t.barText; strokeWidth: 1.9; fillColor: "transparent"; capStyle: ShapePath.RoundCap
                        PathMove { x: 2.5; y: 7 } PathCubic { x: 13.5; y: 7; control1X: 5.5; control1Y: 4.2; control2X: 10.5; control2Y: 4.2 }
                        PathMove { x: 5; y: 9.8 } PathCubic { x: 11; y: 9.8; control1X: 6.7; control1Y: 8.1; control2X: 9.3; control2Y: 8.1 }
                        PathMove { x: 8; y: 12.6 } PathLine { x: 8.01; y: 12.6 } }
                }
                Item {
                    visible: Shell.network.type === "wired"
                    anchors.fill: parent
                    Rectangle { x: 4; y: 2; width: 8; height: 7; radius: 1.5; color: "transparent"; border.width: 1.6; border.color: win.t.barText }
                    Rectangle { x: 6; y: 0.5; width: 1.6; height: 2; color: win.t.barText }
                    Rectangle { x: 8.4; y: 0.5; width: 1.6; height: 2; color: win.t.barText }
                    Rectangle { x: 7.2; y: 9; width: 1.6; height: 5; color: win.t.barText }
                    Rectangle { x: 3; y: 13.5; width: 10; height: 1.6; color: win.t.barText }
                }
            }
            // Battery, when there is one
            Row {
                visible: Shell.battery.present === true
                spacing: 4
                Item {
                    width: 20; height: 16
                    Rectangle { x: 1; y: 4; width: 15; height: 8; radius: 2; color: "transparent"; border.width: 1.4; border.color: win.t.barText }
                    Rectangle { x: 17; y: 6.5; width: 2; height: 3; radius: 1; color: win.t.barText }
                    Rectangle { x: 3; y: 6; width: 11 * Math.max(0.05, (Shell.battery.percent || 0) / 100); height: 4; radius: 1; color: win.t.barText }
                }
                Text { text: (Shell.battery.percent || 0) + "%"; color: win.t.barText; font.family: win.t.font; font.pixelSize: 13; font.weight: Font.Medium }
            }
        }
        BarButton {
            tip: "Calendar"
            active: Shell.openPanel === "clock"
            onClicked: Shell.togglePanel("clock")
            Text { text: Shell.dateText; color: win.t.barText; font.family: win.t.font; font.pixelSize: 13; font.weight: Font.Medium }
            Text { text: Shell.timeText; color: win.t.barText; font.family: win.t.font; font.pixelSize: 13; font.weight: Font.Medium }
        }
    }
    }
}
