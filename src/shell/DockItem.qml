import QtQuick
import Ferrix.Ui
import Ferrix.Shell

// One app in the dock: a tile that grows as the pointer nears it, a dot when
// the app is running, a bounce while it starts, and a name on hover. The dot
// sits on the screen-edge side of the tile and the tile grows away from the
// edge, whichever edge the dock is on.
Item {
    id: item
    property var app: ({})          // {id, name, icon, windows: [...], pinned}
    property string edge: "bottom"  // bottom, left, right
    property real pointerPos: -1    // pointer along the dock, or -1
    property bool magnify: true
    readonly property var t: Theme.t
    readonly property bool vertical: edge !== "bottom"
    readonly property int base: 46
    readonly property real bump: {
        if (pointerPos < 0 || !magnify) return 0
        const d = Math.abs(pointerPos - (vertical ? y + height / 2 : x + width / 2))
        return Math.max(0, 1 - d / 110)
    }
    readonly property int tileSize: Math.round(base + 14 * bump)
    readonly property bool running: (app.windows || []).length > 0
    readonly property bool starting: Shell.launching.indexOf(app.id) >= 0
    readonly property bool hovered: mouse.containsMouse
    property real hop               // the start-up bounce, away from the edge (0 at rest)

    width: vertical ? 64 : tileSize + 10
    height: vertical ? tileSize + 10 : 64
    Behavior on width { enabled: !item.vertical; NumberAnimation { duration: Theme.durFast; easing.type: Easing.OutCubic } }
    Behavior on height { enabled: item.vertical; NumberAnimation { duration: Theme.durFast; easing.type: Easing.OutCubic } }

    AppTile {
        id: tile
        appId: item.app.id || ""
        icon: item.app.icon || ""
        size: item.tileSize
        Behavior on size { NumberAnimation { duration: Theme.durFast; easing.type: Easing.OutCubic } }
        x: item.edge === "left" ? 7 + item.hop
         : item.edge === "right" ? item.width - 7 - size - item.hop
         : (item.width - size) / 2
        y: item.vertical ? (item.height - size) / 2 : item.height - 7 - size - item.hop
    }
    SequentialAnimation on hop {
        running: item.starting && !Theme.reduceMotion
        loops: Animation.Infinite
        NumberAnimation { to: 12; duration: 260; easing.type: Easing.OutQuad }
        NumberAnimation { to: 0; duration: 260; easing.type: Easing.InQuad }
        onRunningChanged: if (!running) item.hop = 0
    }
    Rectangle {
        width: 4; height: 4; radius: 2
        x: item.edge === "left" ? 0 : (item.edge === "right" ? item.width - 4 : (item.width - 4) / 2)
        y: item.vertical ? (item.height - 4) / 2 : item.height - 4
        color: item.running ? item.t.text : "transparent"
    }

    // Name: above the tile, or beside it on a side dock
    Rectangle {
        visible: item.hovered
        width: nameText.implicitWidth + 20; height: 24
        x: item.edge === "left" ? tile.x + tile.size + 8
         : item.edge === "right" ? tile.x - width - 8
         : (item.width - width) / 2
        y: item.vertical ? (item.height - height) / 2 : -height - 4
        radius: item.t.popRadius > 0 ? 6 : 0
        color: item.t.popSolid; border.width: 1; border.color: item.t.popBorder
        Text { id: nameText; anchors.centerIn: parent; text: item.app.name || ""; color: item.t.text; font.family: item.t.font; font.pixelSize: 12; font.weight: Font.Medium }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
        onClicked: (ev) => {
            if (ev.button === Qt.MiddleButton) { Shell.launch(item.app.id); return }
            if (ev.button === Qt.RightButton) { Shell.togglePinned(item.app.id); return }
            const wins = item.app.windows || []
            if (wins.length === 0) { Shell.launch(item.app.id); return }
            const focused = wins.find(w => w.focused)
            if (focused && wins.length === 1) { Shell.minimizeWindow(focused.id, true); return }
            // Cycle through the app's windows: the one after the focused one.
            let next = 0
            if (focused) next = (wins.indexOf(focused) + 1) % wins.length
            Shell.focusWindow(wins[next].id)
        }
    }
}
