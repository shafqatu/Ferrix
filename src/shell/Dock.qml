import QtQuick
import QtQuick.Window
import Ferrix.Ui
import Ferrix.Shell

// The dock: pinned and running apps, then the Trash, along the bottom edge or
// down the left or right edge (Shell.dockPosition). It slides away when a
// window covers it and comes back when the pointer touches that edge.
Window {
    id: win
    visible: false
    color: "transparent"
    flags: Qt.FramelessWindowHint
    readonly property var t: Theme.t
    readonly property string edge: Shell.dockPosition
    readonly property bool vertical: edge !== "bottom"
    // Across the dock: 64 of plate, 8 of margin, and room for the names
    // (above the tiles at the bottom, beside them on a side).
    readonly property int depth: vertical ? 232 : 112
    property bool shown: true
    property bool pointerInside: false
    width: vertical ? depth : Math.max(120, strip.implicitWidth + 24)
    height: vertical ? Math.max(120, strip.implicitHeight + 24) : depth

    function anchorsFor(e) { return e === "left" ? Layer.AnchorLeft : (e === "right" ? Layer.AnchorRight : Layer.AnchorBottom) }
    Component.onCompleted: {
        Layer.setup(win, Layer.Top, anchorsFor(edge), 0, Layer.KeyboardNone, "ferrix-dock")
        updateInput()
        visible = true
    }
    onEdgeChanged: {
        Layer.setup(win, Layer.Top, anchorsFor(edge), 0, Layer.KeyboardNone, "ferrix-dock")
        shown = true
        updateInput(); report(); remount()
    }

    // Items: pinned apps first (in the saved order), then running apps that aren't pinned.
    readonly property var items: {
        const byApp = {}
        for (const w of Shell.windows) {
            if (!byApp[w.app]) byApp[w.app] = []
            byApp[w.app].push(w)
        }
        const out = []
        for (const id of Shell.pinned) {
            const a = Shell.app(id)
            if (a.id === undefined) continue
            out.push({ id: a.id, name: a.name, icon: a.icon, windows: byApp[a.id] || [], pinned: true })
            delete byApp[a.id]
        }
        for (const id in byApp) {
            const a = Shell.app(id)
            const w0 = byApp[id][0]
            out.push({ id: id, name: a.name || w0.name, icon: a.icon || w0.icon, windows: byApp[id], pinned: false })
        }
        return out
    }

    // Hide when a window covers the dock's box, unless the pointer is on it.
    Timer {
        id: hideTimer
        interval: 350
        running: Shell.dockCovered && !win.pointerInside && win.shown && Shell.openPanel !== "launcher"
        onTriggered: win.shown = false
    }
    onPointerInsideChanged: if (pointerInside) shown = true
    Connections {
        target: Shell
        function onDockCoveredChanged() { if (!Shell.dockCovered) win.shown = true }
    }
    // Tell the shell where the dock is, so it knows when windows cover it.
    function report() {
        if (!vertical) { Shell.setDockRect(Math.round((screenW - win.width) / 2), screenH - 72, win.width, 64); return }
        // Centred in the space below the top bar
        const top = t.barHeight + Math.round((screenH - t.barHeight - win.height) / 2)
        Shell.setDockRect(edge === "left" ? 8 : screenW - 72, top, 64, win.height)
    }
    onWidthChanged: { report(); updateInput(); remount() }
    onHeightChanged: { report(); updateInput(); remount() }
    // See Popup.qml: rebuild the content after a resize of the shown window.
    function remount() {
        if (!visible || width <= 1) return
        const parentItem = slab.parent
        slab.parent = null
        slab.parent = parentItem
    }
    Component.onDestruction: Shell.setDockRect(0, 0, 0, 0)
    // Pointer input only on the plate (or the whole strip while hidden), so
    // the transparent label area above it doesn't block clicks on windows.
    function updateInput() {
        const band = win.shown ? 72 : 3   // the plate, or a strip along the screen's edge while hidden
        if (edge === "left") Layer.setInputRect(win, 0, 0, band, win.height)
        else if (edge === "right") Layer.setInputRect(win, win.width - band, 0, band, win.height)
        else Layer.setInputRect(win, 0, win.depth - band, win.width, band)
    }
    onShownChanged: updateInput()

    // Screen is an attached property, so watch it through bindings rather
    // than a Connections target (which would resolve to null).
    readonly property real screenW: Screen.width
    readonly property real screenH: Screen.height
    onScreenWChanged: report()
    onScreenHChanged: report()

    Repainter { id: repaint }
    Connections { target: Shell; function onRepaintRequested() { repaint.kick() } }
    // Pointer tracking for the magnification and the show/hide logic. A hover
    // handler on the parent sees the pointer over every item, including the
    // ones whose mouse areas take the hover themselves.
    Item {
        id: stage
        anchors.fill: parent
        HoverHandler { id: pointer; onHoveredChanged: win.pointerInside = hovered }
        Item {
            id: slab
            opacity: win.width > 1 && win.height > 1 ? 1 : 0   // see Popup.qml
            width: win.width; height: win.height   // not parent.width: remount() unparents it briefly
            // Hidden: slid off past the edge
            x: win.shown ? 0 : (win.edge === "left" ? -win.width : (win.edge === "right" ? win.width : 0))
            y: win.shown || win.vertical ? 0 : win.depth
            Behavior on x { NumberAnimation { duration: Theme.durSlow; easing.type: Easing.OutCubic } }
            Behavior on y { NumberAnimation { duration: Theme.durSlow; easing.type: Easing.OutCubic } }

            Glass {
                id: plate
                kind: "dock"
                x: win.edge === "left" ? 8 : (win.edge === "right" ? parent.width - 72 : 0)
                y: win.vertical ? 0 : parent.height - 72
                width: win.vertical ? 64 : parent.width
                height: win.vertical ? parent.height : 64
            }
            Grid {
                id: strip
                // One row along the bottom, one column on a side
                columns: win.vertical ? 1 : 64
                spacing: 2
                x: win.edge === "left" ? 14 : (win.edge === "right" ? parent.width - 78 : (parent.width - width) / 2)
                y: win.vertical ? (parent.height - height) / 2 : parent.height - 14 - 64
                Repeater {
                    model: win.items
                    delegate: DockItem {
                        required property var modelData
                        app: modelData
                        edge: win.edge
                        pointerPos: !pointer.hovered ? -1 : (win.vertical ? pointer.point.position.y - slab.y - strip.y : pointer.point.position.x - slab.x - strip.x)
                        magnify: !Theme.reduceMotion
                    }
                }
                Item {
                    width: win.vertical ? 64 : 9; height: win.vertical ? 9 : 64
                    Rectangle {
                        anchors.centerIn: parent
                        width: win.vertical ? 44 : 1; height: win.vertical ? 1 : 44
                        color: win.t.divider
                    }
                }
                // Trash
                Item {
                    id: trashItem
                    width: win.vertical ? 64 : 56; height: win.vertical ? 56 : 64
                    readonly property real bump: {
                        if (!pointer.hovered) return 0
                        const d = win.vertical ? pointer.point.position.y - slab.y - strip.y - y - height / 2
                                               : pointer.point.position.x - slab.x - strip.x - x - width / 2
                        return Math.max(0, 1 - Math.abs(d) / 110)
                    }
                    Rectangle {
                        id: trashTile
                        width: Math.round(46 + 14 * trashItem.bump); height: width; radius: win.t.tileRadius
                        x: win.edge === "left" ? 7 : (win.edge === "right" ? trashItem.width - 7 - width : (trashItem.width - width) / 2)
                        y: win.vertical ? (trashItem.height - height) / 2 : trashItem.height - 7 - height
                        color: win.t.iconMono ? "#FFFFFF" : (win.t.dark ? Qt.rgba(1, 1, 1, 0.14) : "#E5E7EB")
                        border.width: 1; border.color: win.t.tileBorder
                        Behavior on width { NumberAnimation { duration: Theme.durFast } }
                        Image { anchors.centerIn: parent; width: parent.width * 0.6; height: width; source: "image://icon/user-trash"; sourceSize: Qt.size(96, 96); smooth: true }
                    }
                    Rectangle {
                        visible: trashMouse.containsMouse
                        width: 56; height: 24; radius: win.t.popRadius > 0 ? 6 : 0
                        x: win.edge === "left" ? trashTile.x + trashTile.width + 8
                         : win.edge === "right" ? trashTile.x - width - 8 : (trashItem.width - width) / 2
                        y: win.vertical ? (trashItem.height - height) / 2 : -height - 4
                        color: win.t.popSolid; border.width: 1; border.color: win.t.popBorder
                        Text { anchors.centerIn: parent; text: "Trash"; color: win.t.text; font.family: win.t.font; font.pixelSize: 12; font.weight: Font.Medium }
                    }
                    MouseArea { id: trashMouse; anchors.fill: parent; hoverEnabled: true; onClicked: Shell.openTrash() }
                }
            }
        }
    }
}
