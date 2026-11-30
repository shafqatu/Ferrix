import QtQuick
import QtQuick.Window
import Ferrix.Ui
import Ferrix.App
import Ferrix.Files

// Ferrix Files: the design's Files window. It draws its own title area (the
// window buttons sit in the sidebar, as in the design); Wayfire adds the
// outline, shadow and resize margin of the theme around it.
Window {
    id: win
    width: 980; height: 640
    minimumWidth: 600; minimumHeight: 380
    visible: true
    color: "transparent"
    flags: Qt.Window | Qt.FramelessWindowHint
    title: folder.title

    // The desktop's look, live
    Binding { target: Theme; property: "name"; value: Appearance.theme }
    Binding { target: Theme; property: "level"; value: Appearance.level }
    Binding { target: Theme; property: "accentOverride"; value: Appearance.accent }
    Binding { target: Theme; property: "reduceMotion"; value: Appearance.reduceMotion }

    readonly property var t: Theme.t
    readonly property bool maximized: visibility === Window.Maximized || visibility === Window.FullScreen
    readonly property real radius: maximized ? 0 : t.appRadius

    FolderModel {
        id: folder
        Component.onCompleted: path = win.startPath()
        onPathChanged: { win.selection = []; grid.currentIndex = -1; win.renamingPath = "" }
        onErrorChanged: if (error) win.toast(error)
    }

    // ---- selection ----------------------------------------------------------
    property var selection: []          // selected paths
    property int anchorRow: -1
    property string renamingPath: ""
    function isSelected(path) { return selection.indexOf(path) >= 0 }
    function selectRow(row, mods) {
        const p = folder.pathAt(row)
        if (!p) return
        if (mods & Qt.ControlModifier) {
            selection = isSelected(p) ? selection.filter(x => x !== p) : selection.concat([p])
            anchorRow = row
        } else if ((mods & Qt.ShiftModifier) && anchorRow >= 0) {
            const a = Math.min(anchorRow, row), b = Math.max(anchorRow, row)
            const list = []
            for (let i = a; i <= b; ++i) list.push(folder.pathAt(i))
            selection = list
        } else {
            selection = [p]
            anchorRow = row
        }
        grid.currentIndex = row
    }
    function selectAll() {
        const list = []
        for (let i = 0; i < folder.count; ++i) list.push(folder.pathAt(i))
        selection = list
    }

    // ---- actions -----------------------------------------------------------
    function startPath() {
        const args = Qt.application.arguments
        for (let i = 1; i < args.length; ++i) {
            let a = args[i]
            if (a.startsWith("file://")) a = decodeURIComponent(a.substring(7))
            if (a.startsWith("/")) return a
        }
        return FileOps.homePath
    }
    function openRow(row) {
        const p = folder.pathAt(row)
        if (!p) return
        if (folder.isTrash) { toast(qsTr("Put it back to open it.")); return }
        if (folder.isDirAt(row)) { folder.path = p; return }
        const msg = FileOps.open(p)
        if (msg) toast(msg)
    }
    function newFolder() {
        const name = FileOps.newFolder(folder.path)
        if (!name) { toast(qsTr("Couldn't make a folder here.")); return }
        folder.refresh()
        const row = folder.indexOfName(name)
        if (row >= 0) { selectRow(row, 0); renamingPath = folder.pathAt(row) }
    }
    function trashSelection() {
        if (!selection.length) return
        if (folder.isTrash) { deleteSelection(); return }
        const msg = FileOps.moveToTrash(selection)
        const n = selection.length
        selection = []
        folder.refresh()
        toast(msg || (n === 1 ? qsTr("Moved to the Trash.") : qsTr("%1 items moved to the Trash.").arg(n)))
    }
    function deleteSelection() {
        const list = selection
        confirm.ask(list.length === 1 ? qsTr("Delete this item for good?") : qsTr("Delete %1 items for good?").arg(list.length),
                    qsTr("It can't be put back afterwards."), qsTr("Delete"),
                    () => { const msg = FileOps.deleteForever(list); selection = []; folder.refresh(); if (msg) toast(msg) })
    }
    function emptyTrash() {
        confirm.ask(qsTr("Empty the Trash?"), qsTr("Everything in it is deleted for good."), qsTr("Empty Trash"),
                    () => { const msg = FileOps.emptyTrash(); folder.refresh(); if (msg) toast(msg) })
    }
    function finishRename(path, name) {
        renamingPath = ""
        const msg = FileOps.rename(path, name)
        if (msg) { toast(msg); return }
        folder.refresh()
        const row = folder.indexOfName(name.trim())
        if (row >= 0) selectRow(row, 0)
        grid.forceActiveFocus()
    }

    property string message: ""
    function toast(text) { message = text; toastTimer.restart() }
    Timer { id: toastTimer; interval: 6000; onTriggered: win.message = "" }

    Connections {
        target: FileOps
        function onDone(message) { folder.refresh(); if (message) win.toast(message) }
    }

    function itemMenu(x, y) {
        const one = selection.length === 1
        if (folder.isTrash) {
            menu.openAt(x, y, [
                { id: "restore", label: qsTr("Put Back") },
                { separator: true },
                { id: "delete", label: qsTr("Delete for Good…"), danger: true, shortcut: "Delete" } ])
            return
        }
        menu.openAt(x, y, [
            { id: "open", label: qsTr("Open"), shortcut: "Enter", enabled: one },
            { id: "rename", label: qsTr("Rename…"), shortcut: "F2", enabled: one },
            { separator: true },
            { id: "copy", label: qsTr("Copy"), shortcut: "Ctrl+C" },
            { id: "cut", label: qsTr("Cut"), shortcut: "Ctrl+X" },
            { separator: true },
            { id: "trash", label: qsTr("Move to Trash"), shortcut: "Delete" } ])
    }
    function backgroundMenu(x, y) {
        if (folder.isTrash) {
            menu.openAt(x, y, [{ id: "empty", label: qsTr("Empty Trash…"), enabled: !FileOps.trashEmpty, danger: true }])
            return
        }
        menu.openAt(x, y, [
            { id: "newfolder", label: qsTr("New Folder"), shortcut: "Ctrl+Shift+N" },
            { id: "paste", label: qsTr("Paste"), shortcut: "Ctrl+V", enabled: FileOps.canPaste && !FileOps.busy },
            { separator: true },
            { id: "hidden", label: qsTr("Show Hidden Files"), shortcut: "Ctrl+H", checked: folder.showHidden } ])
    }
    function run(id) {
        switch (id) {
        case "open": openRow(grid.currentIndex); break
        case "rename": renamingPath = selection[0] || ""; break
        case "copy": FileOps.copy(selection); toast(selection.length === 1 ? qsTr("Copied. Paste it into another folder.") : qsTr("%1 items copied.").arg(selection.length)); break
        case "cut": FileOps.cut(selection); toast(qsTr("Ready to move. Paste it into another folder.")); break
        case "trash": trashSelection(); break
        case "restore": { const msg = FileOps.restore(selection); selection = []; folder.refresh(); toast(msg || qsTr("Put back where it was.")); break }
        case "delete": deleteSelection(); break
        case "empty": emptyTrash(); break
        case "newfolder": newFolder(); break
        case "paste": FileOps.paste(folder.path); break
        case "hidden": folder.showHidden = !folder.showHidden; break
        }
    }

    // ---- window --------------------------------------------------------------
    Item {
        id: frame
        anchors.fill: parent

        Sidebar {
            id: sidebar
            width: 212; height: parent.height
            window: win
            currentPath: folder.path
            radius: win.radius
            onPlaceClicked: (path) => folder.path = path
        }

        Item {
            id: main
            anchors.left: sidebar.right; anchors.right: parent.right
            height: parent.height

            // Content background, rounded at the bottom right
            Item {
                anchors.fill: parent
                clip: true
                Rectangle { x: -win.radius - 1; width: parent.width + win.radius + 1; height: parent.height; radius: win.radius; color: win.t.cBg }
            }

            Toolbar {
                id: toolbar
                width: parent.width
                window: win
                folder: folder
                radius: win.radius
                onEscapePressed: grid.forceActiveFocus()
            }

            GridView {
                id: grid
                anchors.top: toolbar.bottom; anchors.bottom: statusBar.top
                anchors.left: parent.left; anchors.right: parent.right
                anchors.margins: 12
                clip: true
                focus: true
                model: folder
                currentIndex: -1
                keyNavigationEnabled: true
                boundsBehavior: Flickable.StopAtBounds
                readonly property int columns: Math.max(1, Math.floor((width + 10) / 140))
                cellWidth: Math.floor(width / columns)
                cellHeight: 118
                highlightFollowsCurrentItem: false
                Accessible.role: Accessible.List
                Accessible.name: folder.title

                onCurrentIndexChanged: {
                    // Arrow keys move the selection with the cursor
                    if (activeFocus && currentIndex >= 0 && !win.isSelected(folder.pathAt(currentIndex)))
                        win.selectRow(currentIndex, 0)
                }

                // Clicks on empty space
                MouseArea {
                    anchors.fill: parent
                    z: -1
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onPressed: (e) => {
                        grid.forceActiveFocus()
                        win.selection = []
                        if (e.button === Qt.RightButton) {
                            const p = mapToItem(frame, e.x, e.y)
                            win.backgroundMenu(p.x, p.y)
                        }
                    }
                }

                delegate: Item {
                    id: cell
                    required property int index
                    required property string name
                    required property string path
                    required property string kind
                    required property string sub
                    readonly property bool selected: win.isSelected(path)
                    width: grid.cellWidth; height: grid.cellHeight
                    Accessible.role: Accessible.ListItem
                    Accessible.name: name

                    Rectangle {
                        id: cellBg
                        anchors.fill: parent; anchors.margins: 5
                        radius: win.t.appRadius > 0 ? 6 : 0
                        readonly property bool graded: cell.selected && win.t.selGrad.length === 2
                        readonly property color flat: cell.selected ? win.t.cSelBg : (hover.containsMouse ? win.t.cHover : "transparent")
                        gradient: Gradient {
                            GradientStop { position: 0; color: cellBg.graded ? win.t.selGrad[0] : cellBg.flat }
                            GradientStop { position: 1; color: cellBg.graded ? win.t.selGrad[1] : cellBg.flat }
                        }
                    }
                    Column {
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: 14
                        width: parent.width - 16
                        spacing: 6
                        FileIcon { anchors.horizontalCenter: parent.horizontalCenter; kind: cell.kind }
                        Text {
                            visible: win.renamingPath !== cell.path
                            width: parent.width
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideMiddle
                            text: cell.name
                            color: cell.selected ? win.t.cSelText : win.t.cText
                            font.family: win.t.font; font.pixelSize: 13
                        }
                        Rectangle {
                            visible: win.renamingPath === cell.path
                            width: parent.width; height: 22
                            color: win.t.fieldBg; border.width: 1; border.color: win.t.accent
                            radius: win.t.appRadius > 0 ? 4 : 0
                            TextInput {
                                id: renameInput
                                anchors.fill: parent; anchors.leftMargin: 4; anchors.rightMargin: 4
                                verticalAlignment: TextInput.AlignVCenter
                                horizontalAlignment: TextInput.AlignHCenter
                                clip: true
                                color: win.t.fieldText; selectionColor: win.t.accent
                                font.family: win.t.font; font.pixelSize: 13
                                Keys.onReturnPressed: win.finishRename(cell.path, text)
                                Keys.onEnterPressed: win.finishRename(cell.path, text)
                                Keys.onEscapePressed: { win.renamingPath = ""; grid.forceActiveFocus() }
                                onActiveFocusChanged: if (!activeFocus && win.renamingPath === cell.path) win.finishRename(cell.path, text)
                            }
                            function startEdit() {
                                renameInput.text = cell.name
                                renameInput.forceActiveFocus()
                                // Select the name without its extension
                                const dot = cell.name.lastIndexOf(".")
                                renameInput.select(0, dot > 0 ? dot : cell.name.length)
                            }
                            onVisibleChanged: if (visible) startEdit()
                            Component.onCompleted: if (visible) startEdit()
                        }
                        Text {
                            width: parent.width
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            text: cell.sub
                            color: cell.selected ? win.t.cSelText : win.t.cMuted
                            opacity: cell.selected ? 0.85 : 1
                            font.family: win.t.font; font.pixelSize: 11
                        }
                    }
                    MouseArea {
                        id: hover
                        anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        onPressed: (e) => {
                            grid.forceActiveFocus()
                            if (e.button === Qt.RightButton) {
                                if (!cell.selected) win.selectRow(cell.index, 0)
                                const p = mapToItem(frame, e.x, e.y)
                                win.itemMenu(p.x, p.y)
                            } else {
                                win.selectRow(cell.index, e.modifiers)
                            }
                        }
                        onDoubleClicked: (e) => { if (e.button === Qt.LeftButton) win.openRow(cell.index) }
                    }
                }

                Keys.onPressed: (e) => {
                    const ctrl = e.modifiers & Qt.ControlModifier
                    const alt = e.modifiers & Qt.AltModifier
                    if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) { if (win.selection.length === 1) win.openRow(currentIndex) }
                    else if (e.key === Qt.Key_Delete) win.trashSelection()
                    else if (e.key === Qt.Key_F2) { if (win.selection.length === 1) win.renamingPath = win.selection[0] }
                    else if (e.key === Qt.Key_Backspace || (alt && e.key === Qt.Key_Up)) folder.up()
                    else if (alt && e.key === Qt.Key_Left) folder.back()
                    else if (alt && e.key === Qt.Key_Right) folder.forward()
                    else if (ctrl && e.key === Qt.Key_A) win.selectAll()
                    else if (ctrl && e.key === Qt.Key_C && win.selection.length) win.run("copy")
                    else if (ctrl && e.key === Qt.Key_X && win.selection.length && !folder.isTrash) win.run("cut")
                    else if (ctrl && e.key === Qt.Key_V && !folder.isTrash) win.run("paste")
                    else if (ctrl && e.key === Qt.Key_H) folder.showHidden = !folder.showHidden
                    else if (ctrl && e.key === Qt.Key_F) toolbar.focusSearch()
                    else if (ctrl && (e.modifiers & Qt.ShiftModifier) && e.key === Qt.Key_N && !folder.isTrash) win.newFolder()
                    else if (e.key === Qt.Key_Escape) win.selection = []
                    else return
                    e.accepted = true
                }
            }

            // Empty folder, or nothing matches the search
            Text {
                anchors.centerIn: grid
                visible: folder.count === 0
                text: folder.filter ? qsTr("Nothing here matches “%1”.").arg(folder.filter)
                                    : (folder.isTrash ? qsTr("The Trash is empty.") : qsTr("This folder is empty."))
                color: win.t.cMuted; font.family: win.t.font; font.pixelSize: 14
            }

            // Status bar
            Item {
                id: statusBar
                anchors.bottom: parent.bottom
                width: parent.width; height: 30
                Rectangle { width: parent.width; height: 1; color: win.t.toolBorder }
                Text {
                    x: 16; anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - 160
                    elide: Text.ElideRight
                    text: FileOps.busy ? qsTr("Copying…")
                        : (win.selection.length > 1 ? qsTr("%1 selected").arg(win.selection.length) : folder.statusText)
                    color: win.t.cMuted; font.family: win.t.font; font.pixelSize: 12
                }
                Text {
                    visible: folder.isTrash && folder.count > 0
                    anchors.right: parent.right; anchors.rightMargin: 16; anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Empty Trash…")
                    color: win.t.danger; font.family: win.t.font; font.pixelSize: 12; font.weight: Font.Medium
                    MouseArea { anchors.fill: parent; anchors.margins: -6; onClicked: win.emptyTrash() }
                    Accessible.role: Accessible.Button
                    Accessible.name: text
                }
            }

            // Messages
            Glass {
                kind: "menu"
                visible: win.message !== ""
                anchors.horizontalCenter: grid.horizontalCenter
                anchors.bottom: statusBar.top; anchors.bottomMargin: 14
                width: Math.min(messageText.implicitWidth + 32, main.width - 40)
                height: messageText.implicitHeight + 18
                Text {
                    id: messageText
                    anchors.centerIn: parent
                    width: Math.min(implicitWidth, main.width - 72)
                    wrapMode: Text.Wrap
                    text: win.message
                    color: win.t.text; font.family: win.t.font; font.pixelSize: 13
                }
                Accessible.role: Accessible.AlertMessage
                Accessible.name: win.message
            }
        }

        // Outline for the rounded themes (the compositor draws the classic ones)
        Rectangle {
            anchors.fill: parent
            visible: win.t.appDrawsOutline && !win.maximized
            radius: win.radius
            color: "transparent"
            border.width: 1
            border.color: win.t.winOutline
        }

        // Keys go back to the file grid when a menu or dialog closes.
        ContextMenu { id: menu; onChosen: (id) => win.run(id); onClosed: grid.forceActiveFocus() }
        ConfirmDialog { id: confirm; onClosed: grid.forceActiveFocus() }
    }
}
