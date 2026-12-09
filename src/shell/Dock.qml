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
    property var overlay: null          // Overlay.qml: the app menu opens there (the dock's surface is too small)
    // Where the dock's surface sits on the screen (as report() places it)
    function screenPoint(x, y) {
        if (!vertical) return { x: Math.round((screenW - win.width) / 2) + x, y: screenH - win.height + y }
        const top = Shell.barHeight + Math.round((screenH - Shell.barHeight - win.height) / 2)
        return { x: (edge === "left" ? 0 : screenW - win.width) + x, y: top + y }
    }
    property bool dropping: false       // an app is being dragged over the Trash
    // Control Panel › Desktop & Dock: the tiles' size (46 at the middle of the
    // slider), and everything else in proportion: the plate around them (64),
    // each app's length along the dock (56), how much a tile grows (14)
    readonly property var prefs: Shell.prefs
    readonly property int tile: 34 + Math.round((prefs["dock.size"] ?? 50) * 0.24)
    readonly property int plateSize: Math.round(tile * 64 / 46)
    readonly property int cell: tile + 10
    readonly property int grow: Math.round(tile * 14 / 46)
    readonly property int band: plateSize + 8          // the plate and its margin from the edge
    readonly property string hideMode: prefs["dock.hide"] || "big"   // never, big (when a window covers it), always
    // Across the dock: 64 of plate, 8 of margin, and room for the names
    // (above the tiles at the bottom, beside them on a side).
    readonly property int depth: vertical ? plateSize + 168 : plateSize + 48
    property bool shown: true
    property bool pointerInside: false
    // Along the dock: the tiles at rest (56 each, the separator, the Trash),
    // the plate's margins, and room for the magnification (two tiles grow by
    // up to 14 each). The window keeps this size while the pointer moves
    // over it: a resize rebuilds the content (remount()), which would cancel
    // a press, so a click or a drag starting as the tiles grow would be lost.
    readonly property int restLength: shownItems.length * cell + 9 + cell + (shownItems.length + 1) * 2
    readonly property int plateLength: restLength + Math.round(24 * tile / 46)
    width: vertical ? depth : Math.max(120, plateLength + 32)
    height: vertical ? Math.max(120, plateLength + 32) : depth

    function anchorsFor(e) { return e === "left" ? Layer.AnchorLeft : (e === "right" ? Layer.AnchorRight : Layer.AnchorBottom) }
    Component.onCompleted: {
        syncItems()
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
            out.push({ id: a.id, name: a.name, icon: a.icon, windows: byApp[a.id] || [], pinned: true, boxLetter: a.boxLetter || "", boxHue: a.boxHue || "" })
            delete byApp[a.id]
        }
        // Apps open but not kept in the dock, unless Desktop & Dock says not to
        if (win.prefs["dock.running"] !== false) for (const id in byApp) {
            const a = Shell.app(id)
            const w0 = byApp[id][0]
            out.push({ id: id, name: a.name || w0.name, icon: a.icon || w0.icon, windows: byApp[id], pinned: false, boxLetter: a.boxLetter || "", boxHue: a.boxHue || "" })
        }
        // Apps working without a window that show progress (Downloads in the background)
        const progress = AppProgress.entries
        for (const id in progress) {
            const e = progress[id]
            if (!e.progressVisible && !e.countVisible) continue
            if (out.some(o => o.id === id)) continue
            const a = Shell.app(id)
            if (a.id === undefined) continue
            out.push({ id: a.id, name: a.name, icon: a.icon, windows: [], pinned: false })
        }
        return out
    }
    // What the tiles are made from. Shell.windows changes with every window's
    // move, resize and title, which the dock doesn't show; a new list would
    // rebuild every tile. So the tiles get a new list only when what they use
    // changed: the apps, their names and icons, and each window's id and focus
    // (DockItem's click). The windows' other fields here may be out of date.
    property var shownItems: []
    property string shownKey: ""
    function syncItems() {
        const key = JSON.stringify(items.map(a => [a.id, a.name, a.icon, a.pinned, a.boxLetter || "", a.boxHue || "",
                                                    a.windows.map(w => [w.id, w.focused])]))
        if (key === shownKey) return
        shownKey = key
        shownItems = items
    }
    onItemsChanged: syncItems()

    // Hide when a window covers the dock's box (or always, or never: Control
    // Panel › Desktop & Dock), unless the pointer is on it.
    Timer {
        id: hideTimer
        interval: win.hideMode === "always" ? 700 : 350
        running: win.hideMode !== "never" && (win.hideMode === "always" || Shell.dockCovered)
                 && !win.pointerInside && win.shown && Shell.openPanel !== "launcher"
        onTriggered: win.shown = false
    }
    onHideModeChanged: if (hideMode === "never") shown = true
    onPointerInsideChanged: if (pointerInside) shown = true
    Connections {
        target: Shell
        function onDockCoveredChanged() { if (!Shell.dockCovered && win.hideMode !== "always") win.shown = true }
        // The launcher brings the dock back, so an app can be dragged to its Trash
        function onOpenPanelChanged() { if (Shell.openPanel === "launcher") win.shown = true }
    }
    // Tell the shell where the dock is, so it knows when windows cover it.
    function report() {
        if (!vertical) { Shell.setDockRect(Math.round((screenW - plateLength) / 2), screenH - band, plateLength, plateSize); return }
        // Centred in the space below the top bar
        const top = Shell.barHeight + Math.round((screenH - Shell.barHeight - plateLength) / 2)
        Shell.setDockRect(edge === "left" ? 8 : screenW - band, top, plateSize, plateLength)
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
        const band = win.shown ? win.band : 3   // the plate, or a strip along the screen's edge while hidden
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
        // A drag reaching the dock's edge brings it back, like the pointer does
        DropArea {
            anchors.fill: parent
            keys: ["application/x-ferrix-app"]
            onEntered: win.shown = true
        }
        Item {
            id: slab
            opacity: win.width > 1 && win.height > 1 ? 1 : 0   // see Popup.qml
            width: win.width; height: win.height   // not parent.width: remount() unparents it briefly
            // Hidden: slid off past the edge
            x: win.shown ? 0 : (win.edge === "left" ? -win.width : (win.edge === "right" ? win.width : 0))
            y: win.shown || win.vertical ? 0 : win.depth
            Behavior on x { NumberAnimation { duration: Theme.durSlow; easing.type: Easing.OutCubic } }
            Behavior on y { NumberAnimation { duration: Theme.durSlow; easing.type: Easing.OutCubic } }

            // The plate follows the tiles as they grow, inside the fixed window
            Glass {
                id: plate
                kind: "dock"
                x: win.edge === "left" ? 8 : (win.edge === "right" ? parent.width - win.band : (parent.width - width) / 2)
                y: win.vertical ? (parent.height - height) / 2 : parent.height - win.band
                width: win.vertical ? win.plateSize : strip.width + 24
                height: win.vertical ? strip.height + 24 : win.plateSize
            }
            Grid {
                id: strip
                // One row along the bottom, one column on a side
                columns: win.vertical ? 1 : 64
                spacing: 2
                x: win.edge === "left" ? 14 : (win.edge === "right" ? parent.width - win.band - 6 : (parent.width - width) / 2)
                y: win.vertical ? (parent.height - height) / 2 : parent.height - 14 - win.plateSize
                Repeater {
                    model: win.shownItems
                    delegate: DockItem {
                        required property var modelData
                        app: modelData
                        onMenuRequested: (x, y) => {
                            if (!win.overlay) return
                            const p = win.screenPoint(x, y)
                            // Above the dock, or beside it on a side
                            win.overlay.openAppMenu(modelData.id, win.vertical ? (win.edge === "left" ? p.x + 30 : p.x - 250) : p.x - 20,
                                                    win.vertical ? p.y - 20 : p.y - 150, "dock")
                        }
                        edge: win.edge
                        pointerPos: !pointer.hovered ? -1 : (win.vertical ? pointer.point.position.y - slab.y - strip.y : pointer.point.position.x - slab.x - strip.x)
                        magnify: !Theme.reduceMotion && win.prefs["dock.magnify"] !== false
                        base: win.tile; across: win.plateSize; grow: win.grow
                    }
                }
                Item {
                    width: win.vertical ? win.plateSize : 9; height: win.vertical ? 9 : win.plateSize
                    Rectangle {
                        anchors.centerIn: parent
                        width: win.vertical ? Math.round(win.plateSize * 0.7) : 1; height: win.vertical ? 1 : Math.round(win.plateSize * 0.7)
                        color: win.t.divider
                    }
                }
                // Trash
                Item {
                    id: trashItem
                    width: win.vertical ? win.plateSize : win.cell; height: win.vertical ? win.cell : win.plateSize
                    readonly property real bump: {
                        if (!pointer.hovered) return 0
                        const d = win.vertical ? pointer.point.position.y - slab.y - strip.y - y - height / 2
                                               : pointer.point.position.x - slab.x - strip.x - x - width / 2
                        return win.prefs["dock.magnify"] === false || Theme.reduceMotion ? 0 : Math.max(0, 1 - Math.abs(d) / 110)
                    }
                    Rectangle {
                        id: trashTile
                        // Grows and rings in the accent while an app hovers over it
                        width: Math.round(win.tile + win.grow * Math.max(trashItem.bump, win.dropping ? 1 : 0)); height: width; radius: win.t.tileRadius
                        readonly property int inset: Math.round(win.plateSize * 7 / 64)
                        x: win.edge === "left" ? inset : (win.edge === "right" ? trashItem.width - inset - width : (trashItem.width - width) / 2)
                        y: win.vertical ? (trashItem.height - height) / 2 : trashItem.height - inset - height
                        // The illustrated Trash for the theme draws its own tile
                        color: trashDrawing.available ? "transparent" : (win.t.iconMono ? "#FFFFFF" : (win.t.dark ? Qt.rgba(1, 1, 1, 0.14) : "#E5E7EB"))
                        border.width: trashDrawing.available ? 0 : 1; border.color: win.t.tileBorder
                        Behavior on width { NumberAnimation { duration: Theme.durFast } }
                        FxIcon { id: trashDrawing; anchors.fill: parent; size: parent.width; maxSize: win.tile + win.grow; iconId: "trash" }
                        Image { visible: !trashDrawing.available; anchors.centerIn: parent; width: parent.width * 0.6; height: width; source: "image://icon/user-trash"; sourceSize: Qt.size(96, 96); smooth: true }
                        Rectangle {
                            visible: win.dropping
                            anchors.fill: parent; anchors.margins: -4
                            radius: parent.radius > 0 ? parent.radius + 4 : 0
                            color: "transparent"
                            border.width: 3; border.color: win.t.style === "mono" ? "#000000" : win.t.accent
                        }
                    }
                    // An app dropped here is uninstalled (after the dialog asks)
                    DropArea {
                        anchors.fill: parent
                        keys: ["application/x-ferrix-app"]
                        onEntered: (drag) => { win.dropping = true; drag.accept(Qt.MoveAction) }
                        onExited: win.dropping = false
                        onDropped: (drop) => {
                            win.dropping = false
                            const id = drop.getDataAsString("application/x-ferrix-app")
                            drop.accept(Qt.MoveAction)
                            if (id) Uninstall.ask(id, "Trash")
                        }
                    }
                    Rectangle {
                        visible: trashMouse.containsMouse || win.dropping
                        width: trashLabel.implicitWidth + 20; height: 24; radius: win.t.popRadius > 0 ? 6 : 0
                        x: win.edge === "left" ? trashTile.x + trashTile.width + 8
                         : win.edge === "right" ? trashTile.x - width - 8 : (trashItem.width - width) / 2
                        y: win.vertical ? (trashItem.height - height) / 2 : -height - 4
                        color: win.t.popSolid; border.width: 1; border.color: win.t.popBorder
                        Text { id: trashLabel; anchors.centerIn: parent; text: win.dropping ? qsTr("Drop to uninstall") : qsTr("Trash"); color: win.t.text; font.family: win.t.font; font.pixelSize: Theme.fs(12); font.weight: Font.Medium }
                    }
                    MouseArea { id: trashMouse; anchors.fill: parent; hoverEnabled: true; onClicked: Shell.openTrash() }
                }
            }
        }
    }
}
