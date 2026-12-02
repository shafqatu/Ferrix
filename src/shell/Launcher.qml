import QtQuick
import QtQuick.Window
import Ferrix.Ui
import Ferrix.Shell

// The launcher: search, then a grid of apps. Super opens and closes it;
// typing filters; Enter starts the selected app; Esc closes.
Window {
    id: win
    color: "transparent"
    flags: Qt.FramelessWindowHint
    width: 740
    // The surface only grows, and only while closed (see Popup.qml). The
    // visible card follows the content, so a short result list leaves a
    // transparent, click-through strip under the card.
    readonly property int contentH: content.implicitHeight + 36
    height: 400
    onContentHChanged: { if (!open && contentH > height) height = contentH; updateInput() }
    readonly property var t: Theme.t
    property string query: ""
    property int selected: 0
    property var overlay: null          // Overlay.qml (kept for symmetry with the dock)

    // Always mapped; opening only changes opacity, focus and input. See Popup.qml.
    visible: false
    readonly property bool open: Shell.openPanel === "launcher"
    readonly property bool sized: width > 1 && height > 1
    property double shownAt: 0
    Component.onCompleted: {
        Layer.setup(win, Layer.Overlay, Layer.AnchorTop, 0, Layer.KeyboardNone, "ferrix-launcher", 28)
        updateInput()
        visible = true
    }
    function updateInput() {
        // While the app menu is open it may hang below the card: take the whole surface
        if (open && appMenu.visible) Layer.setInputRect(win, 0, 0, width, height)
        else if (open) Layer.setInputRect(win, 0, 0, width, Math.min(height, contentH))
        else Layer.setInputRect(win, 0, 0, 1, 1)
        Layer.setKeyboard(win, open ? Layer.KeyboardOnDemand : Layer.KeyboardNone)
    }
    onOpenChanged: {
        if (!open && contentH > height) height = contentH
        updateInput()
        if (open) { query = ""; selected = 0; search.text = ""; Qt.callLater(() => search.forceActiveFocus()); shownAt = Date.now(); repaint.kick() }
    }
    onWidthChanged: updateInput()
    onHeightChanged: updateInput()
    onActiveChanged: if (!active && open && Date.now() - shownAt > 400) Shell.closePanels()

    readonly property var results: {
        const q = query.trim().toLowerCase()
        const all = Shell.apps
        if (q === "") return all
        const starts = [], contains = []
        for (const a of all) {
            const name = a.name.toLowerCase()
            if (name.startsWith(q)) starts.push(a)
            else if (name.indexOf(q) >= 0 || (a.comment || "").toLowerCase().indexOf(q) >= 0 || a.id.toLowerCase().indexOf(q) >= 0) contains.push(a)
        }
        return starts.concat(contains)
    }
    onResultsChanged: selected = 0

    property string menuApp: ""
    function openAppMenu(appId, x, y) {
        menuApp = appId
        const pinned = Shell.pinned.indexOf(appId) >= 0
        const running = Shell.windows.some(w => w.app === appId)
        const list = [{ id: "open", label: running ? qsTr("New window") : qsTr("Open") },
                      { id: "pin", label: pinned ? qsTr("Remove from dock") : qsTr("Keep in dock") }]
        if (!appId.startsWith("org.ferrix.")) list.push({ separator: true }, { id: "uninstall", label: qsTr("Uninstall…") })
        appMenu.openAt(x, y, list)
    }

    function start(index) {
        if (index < 0 || index >= results.length) return
        Shell.launch(results[index].id)
        Shell.closePanels()
    }

    Item {
    id: all
    anchors.fill: parent
    opacity: win.open && win.sized ? 1 : 0   // not "visible": see Popup.qml
    Glass { kind: "pop"; x: 0; y: 0; width: parent.width; height: Math.min(parent.height, win.contentH) }
    Repainter { id: repaint }
    Connections { target: Shell; function onRepaintRequested() { repaint.kick() } }

    Column {
        id: content
        x: 18; y: 18
        width: parent.width - 36
        spacing: 0

        // Search field
        Glass {
            kind: "field"
            width: parent.width; height: 46
            shadow: false
            radius: win.t.popRadius > 0 ? 7 : 0
            Row {
                anchors.fill: parent; anchors.leftMargin: 14; anchors.rightMargin: 14
                spacing: 10
                Item {
                    width: 18; height: parent.height
                    Rectangle { x: 1; y: 14; width: 11; height: 11; radius: 5.5; color: "transparent"; border.width: 2; border.color: win.t.fieldText }
                    Rectangle { x: 10.5; y: 23; width: 6; height: 2; radius: 1; rotation: 45; color: win.t.fieldText }
                }
                TextInput {
                    id: search
                    width: parent.width - 28; height: parent.height
                    verticalAlignment: TextInput.AlignVCenter
                    color: win.t.fieldText
                    font.family: win.t.font; font.pixelSize: Theme.fs(16)
                    clip: true
                    onTextChanged: win.query = text
                    Keys.onEscapePressed: Shell.closePanels()
                    Keys.onReturnPressed: win.start(win.selected)
                    Keys.onEnterPressed: win.start(win.selected)
                    Keys.onRightPressed: win.selected = Math.min(win.results.length - 1, win.selected + 1)
                    Keys.onLeftPressed: win.selected = Math.max(0, win.selected - 1)
                    Keys.onDownPressed: win.selected = Math.min(win.results.length - 1, win.selected + 6)
                    Keys.onUpPressed: win.selected = Math.max(0, win.selected - 6)
                    Text {
                        visible: search.text === ""
                        anchors.verticalCenter: parent.verticalCenter
                        text: "Search apps and settings"
                        color: win.t.muted; font.family: win.t.font; font.pixelSize: Theme.fs(16)
                    }
                }
            }
        }

        Item { width: 1; height: 16 }
        Text {
            x: 4
            text: win.query.trim() === "" ? "All apps" : (win.results.length === 0 ? "" : "Results")
            color: win.t.muted; font.family: win.t.font; font.pixelSize: Theme.fs(12); font.weight: Font.Medium
        }
        Item { width: 1; height: 6 }

        Grid {
            id: grid
            width: parent.width
            columns: 6
            columnSpacing: 4; rowSpacing: 4
            Repeater {
                model: win.results.slice(0, 24)
                delegate: Item {
                    id: cell
                    required property var modelData
                    required property int index
                    width: (grid.width - 5 * 4) / 6
                    height: 56 + 8 + 20 + 24
                    Rectangle {
                        anchors.fill: parent
                        radius: win.t.popRadius > 0 ? 7 : 0
                        color: cell.index === win.selected ? win.t.press : (cellMouse.containsMouse ? win.t.hover : "transparent")
                    }
                    Column {
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: 12
                        spacing: 8
                        AppTile { id: cellTile; appId: cell.modelData.id; icon: cell.modelData.icon; size: 56; anchors.horizontalCenter: parent.horizontalCenter }
                        Text {
                            width: cell.width - 8
                            horizontalAlignment: Text.AlignHCenter
                            text: cell.modelData.name
                            color: win.t.text; font.family: win.t.font; font.pixelSize: Theme.fs(12)
                            elide: Text.ElideRight
                        }
                    }
                    // Drag it onto the dock's Trash to uninstall it
                    AppDrag { id: cellDrag; appId: cell.modelData.id; source: cellTile; active: cellMouse.drag.active }
                    MouseArea {
                        id: cellMouse
                        anchors.fill: parent; hoverEnabled: true
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        drag.target: cellDrag
                        drag.threshold: 14
                        onPressed: (ev) => { if (ev.button === Qt.LeftButton) cellDrag.prepare() }
                        onEntered: win.selected = cell.index
                        onClicked: (ev) => {
                            if (ev.button !== Qt.RightButton) { win.start(cell.index); return }
                            // The menu opens inside the launcher's own surface: another
                            // surface on the same layer could end up underneath it
                            const p = cellMouse.mapToItem(null, ev.x, ev.y)
                            win.openAppMenu(cell.modelData.id, p.x, p.y)
                        }
                    }
                }
            }
        }
        Text {
            visible: win.results.length === 0
            width: parent.width; height: 70
            horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
            text: "No apps match “" + win.query + "”"
            color: win.t.muted; font.family: win.t.font; font.pixelSize: Theme.fs(13)
        }
    }
    ContextMenu {
        id: appMenu
        anchors.fill: parent
        onVisibleChanged: win.updateInput()
        onClosed: if (win.open) search.forceActiveFocus()
        onChosen: (id) => {
            if (id === "open") { Shell.launch(win.menuApp); Shell.closePanels() }
            else if (id === "pin") Shell.togglePinned(win.menuApp)
            else if (id === "uninstall") Uninstall.ask(win.menuApp, "launcher")
        }
    }
    }
}
