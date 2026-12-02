import QtQuick
import Ferrix.Ui
import Ferrix.Shell

// The desktop's icons: Home and the Trash at the top right, then what's in
// the Desktop folder, in columns running down and then leftwards. They stay
// clear of the top bar and of the dock, wherever it sits.
// Click selects, double-click opens, right-click for a menu; Delete, Enter
// and F2 work once the desktop has been clicked.
Item {
    id: desk
    readonly property var t: Theme.t
    readonly property int cellW: 100
    readonly property int cellH: 106
    readonly property int topGap: Shell.barHeight + 12
    // Clear of the dock, whatever its size (Control Panel › Desktop & Dock)
    readonly property int dockPlate: Math.round((34 + Math.round((Shell.prefs["dock.size"] ?? 50) * 0.24)) * 64 / 46)
    readonly property int rightGap: Shell.dockPosition === "right" ? 8 + dockPlate + 16 : 12
    readonly property int bottomGap: Shell.dockPosition === "bottom" ? 8 + dockPlate + 16 : 12
    readonly property int perColumn: Math.max(1, Math.floor((height - topGap - bottomGap) / cellH))
    readonly property bool classic: t.appRadius === 0
    property var selection: []
    property string renamingPath: ""
    property string message: ""

    DesktopModel {
        id: icons
        showHome: Shell.prefs["desk.home"] !== false
        showTrash: Shell.prefs["desk.trash"] !== false
        showDrives: Shell.prefs["desk.drives"] === true
        showFiles: Shell.prefs["desk.files"] !== false
    }

    function cellX(i) { return width - rightGap - (Math.floor(i / perColumn) + 1) * cellW }
    function cellY(i) { return topGap + (i % perColumn) * cellH }
    function clear() { selection = []; renamingPath = "" }
    function isSelected(path) { return selection.indexOf(path) >= 0 }
    function select(path, mods) {
        if (mods & Qt.ControlModifier) selection = isSelected(path) ? selection.filter(p => p !== path) : selection.concat([path])
        else selection = [path]
    }
    function openPath(path) {
        const msg = icons.open(path)
        if (msg) toast(msg)
    }
    function trashSelection() {
        // Home, the Trash and drives stay put
        const list = selection.filter(p => icons.indexOfPath(p) >= 0 && !icons.isSpecial(p))
        if (!list.length) return
        const msg = icons.moveToTrash(list)
        selection = []
        toast(msg || (list.length === 1 ? qsTr("Moved to the Trash.") : qsTr("%1 items moved to the Trash.").arg(list.length)))
    }
    function newFolder() {
        const path = icons.newFolder()
        if (!path) { toast(qsTr("Couldn't make a folder on the desktop.")); return }
        selection = [path]
        renamingPath = path
    }
    function finishRename(path, name) {
        if (renamingPath !== path) return
        renamingPath = ""
        const msg = icons.rename(path, name)
        if (msg) toast(msg)
        else if (name.trim()) selection = [icons.folder + "/" + name.trim()]
        desk.forceActiveFocus()
    }
    function toast(text) { message = text; toastTimer.restart() }
    Timer { id: toastTimer; interval: 6000; onTriggered: desk.message = "" }

    function iconMenu(x, y, special) {
        if (special === "drive") {
            menu.openAt(x, y, [{ id: "open", label: qsTr("Open") }, { separator: true }, { id: "eject", label: qsTr("Eject") }])
            return
        }
        if (special) {
            menu.openAt(x, y, [{ id: "open", label: qsTr("Open") }])
            return
        }
        const one = selection.length === 1
        const picture = one && /\.(jpe?g|png|webp)$/i.test(selection[0])
        const list = [
            { id: "open", label: qsTr("Open"), enabled: one },
            { id: "showInFiles", label: qsTr("Show in Files") } ]
        if (picture) list.push({ id: "wallpaper", label: qsTr("Set as Wallpaper") })
        list.push({ separator: true },
                  { id: "rename", label: qsTr("Rename…"), enabled: one },
                  { id: "trash", label: qsTr("Move to Trash") })
        menu.openAt(x, y, list)
    }
    function desktopMenu(x, y) {
        clear()
        menu.openAt(x, y, [
            { id: "newfolder", label: qsTr("New Folder") },
            { separator: true },
            { id: "appearance", label: qsTr("Appearance…") },
            { id: "overview", label: qsTr("Show Overview") } ])
    }
    function run(id) {
        switch (id) {
        case "open": if (selection.length) openPath(selection[0]); break
        case "showInFiles": Shell.openFolder(icons.folder); break
        case "wallpaper": {
            const why = Shell.setWallpaperFromFile(selection[0])
            toast(why || qsTr("It’s your wallpaper now, and it’s in your pictures in Control Panel › Wallpaper."))
            break
        }
        case "rename": renamingPath = selection[0] || ""; break
        case "trash": trashSelection(); break
        case "eject": {
            const why = icons.eject(selection[0] || "")
            toast(why || qsTr("You can pull the drive out now."))
            selection = []
            break
        }
        case "newfolder": newFolder(); break
        case "appearance": Shell.togglePanel("look"); break
        case "overview": Shell.toggleOverview(); break
        }
    }

    Keys.onPressed: (e) => {
        if (renamingPath) return
        if (e.key === Qt.Key_Delete) trashSelection()
        else if ((e.key === Qt.Key_Return || e.key === Qt.Key_Enter) && selection.length === 1) openPath(selection[0])
        else if (e.key === Qt.Key_F2 && selection.length === 1) renamingPath = selection[0]
        else if (e.key === Qt.Key_Escape) clear()
        else return
        e.accepted = true
    }

    Repeater {
        model: icons
        delegate: Item {
            id: cell
            required property int index
            required property string name
            required property string path
            required property string kind
            required property string special
            readonly property bool selected: desk.isSelected(path)
            x: desk.cellX(index); y: desk.cellY(index)
            width: desk.cellW; height: desk.cellH
            Accessible.role: Accessible.ListItem
            Accessible.name: name

            // Selected: a soft square behind the icon
            Rectangle {
                visible: cell.selected
                x: (parent.width - 76) / 2; y: 2
                width: 76; height: 64
                radius: desk.classic ? 0 : 8
                color: desk.t.style === "mono" ? "#000000" : Qt.rgba(0, 0, 0, 0.22)
                opacity: desk.t.style === "mono" ? 0.25 : 1
            }
            FileIcon {
                x: (parent.width - width) / 2; y: 6
                kind: cell.kind
            }

            // Name, on a label that reads on any wallpaper
            Rectangle {
                id: labelBg
                visible: desk.renamingPath !== cell.path
                anchors.horizontalCenter: parent.horizontalCenter
                y: 70
                width: label.width + 10; height: label.paintedHeight + 4
                radius: desk.classic ? 0 : 5
                color: cell.selected ? (desk.classic ? desk.t.cSelBg : desk.t.accent)
                                     : (desk.classic ? desk.t.popSolid : Qt.rgba(0, 0, 0, 0.42))
                Text {
                    id: label
                    anchors.centerIn: parent
                    width: Math.min(desk.cellW - 12, metrics.advanceWidth + 2)
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                    text: cell.name
                    color: cell.selected ? (desk.classic ? desk.t.cSelText : desk.t.onAccent)
                                         : (desk.classic ? desk.t.text : "#FFFFFF")
                    font.family: desk.t.font; font.pixelSize: Theme.fs(12); font.weight: Font.Medium
                }
                TextMetrics { id: metrics; text: cell.name; font: label.font }
            }
            Rectangle {
                visible: desk.renamingPath === cell.path
                anchors.horizontalCenter: parent.horizontalCenter
                y: 70
                width: desk.cellW - 6; height: 22
                color: desk.t.fieldBg; border.width: 1; border.color: desk.t.accent
                radius: desk.classic ? 0 : 4
                TextInput {
                    id: renameInput
                    anchors.fill: parent; anchors.leftMargin: 4; anchors.rightMargin: 4
                    verticalAlignment: TextInput.AlignVCenter
                    horizontalAlignment: TextInput.AlignHCenter
                    clip: true
                    color: desk.t.fieldText; selectionColor: desk.t.accent; selectedTextColor: desk.t.onAccent
                    font.family: desk.t.font; font.pixelSize: Theme.fs(12)
                    Keys.onReturnPressed: desk.finishRename(cell.path, text)
                    Keys.onEnterPressed: desk.finishRename(cell.path, text)
                    Keys.onEscapePressed: { desk.renamingPath = ""; desk.forceActiveFocus() }
                    onActiveFocusChanged: if (!activeFocus) desk.finishRename(cell.path, text)
                }
                function startEdit() {
                    renameInput.text = cell.name
                    renameInput.forceActiveFocus()
                    const dot = cell.name.lastIndexOf(".")
                    renameInput.select(0, dot > 0 && cell.kind !== "folder" ? dot : cell.name.length)
                }
                onVisibleChanged: if (visible) Qt.callLater(startEdit)
                Component.onCompleted: if (visible) Qt.callLater(startEdit)
            }

            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                onPressed: (e) => {
                    Shell.closePanels()
                    desk.forceActiveFocus()
                    if (e.button === Qt.RightButton) {
                        if (!cell.selected) desk.select(cell.path, 0)
                        const p = mapToItem(desk, e.x, e.y)
                        desk.iconMenu(p.x, p.y, cell.special)
                    } else {
                        desk.select(cell.path, e.modifiers)
                    }
                }
                onDoubleClicked: (e) => { if (e.button === Qt.LeftButton) desk.openPath(cell.path) }
            }
        }
    }

    // Messages, above the dock
    Glass {
        kind: "menu"
        visible: desk.message !== ""
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom; anchors.bottomMargin: desk.bottomGap + 12
        width: Math.min(messageText.implicitWidth + 32, desk.width - 80)
        height: messageText.implicitHeight + 18
        Text {
            id: messageText
            anchors.centerIn: parent
            width: Math.min(implicitWidth, desk.width - 112)
            wrapMode: Text.Wrap
            text: desk.message
            color: desk.t.text; font.family: desk.t.font; font.pixelSize: Theme.fs(13)
        }
        Accessible.role: Accessible.AlertMessage
        Accessible.name: desk.message
    }

    ContextMenu { id: menu; onChosen: (id) => desk.run(id); onClosed: if (!desk.renamingPath) desk.forceActiveFocus() }
}
