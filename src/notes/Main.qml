import QtQuick
import QtQuick.Window
import Ferrix.Ui
import Ferrix.App
import Ferrix.Notes
import Ferrix.Print

// Ferrix Notes: one text file per window, like a classic Notepad, in the
// design's Notes window (title bar with window buttons and pinstripes). As
// USB Maker draws its window: the page floats on the theme's backdrop as a
// panel, with the menu bar, find bar and status bar inside it. Wayfire adds
// the theme's outline, shadow and resize margin around it.
Window {
    id: win
    property string startPath: ""
    property string recoveryId: ""
    width: 780; height: 560
    minimumWidth: 420; minimumHeight: 280
    visible: true
    color: "transparent"
    flags: Qt.Window | Qt.FramelessWindowHint
    title: qsTr("%1 — Notes").arg(doc.name)

    // The desktop's look, live
    Binding { target: Theme; property: "name"; value: Appearance.theme }
    Binding { target: Theme; property: "night"; value: Appearance.dark }
    Binding { target: Theme; property: "level"; value: Appearance.level }
    // The wallpaper: on the Basic level the window's backdrop shows a softened copy (WindowBackdrop)
    Binding {
        target: Theme; property: "wallpaper"
        value: {
            const v = (Appearance.wallpapers || {})[Appearance.theme] ?? Theme.defaultWallpaper(Appearance.theme)
            return v === "pattern" ? "" : v         // the theme's own drawing: no picture
        }
    }
    Binding { target: Theme; property: "accentOverride"; value: Appearance.accent }
    Binding { target: Theme; property: "reduceMotion"; value: Appearance.reduceMotion }
    Binding { target: Theme; property: "uiFont"; value: Appearance.uiFont }
    Binding { target: Theme; property: "monoFont"; value: Appearance.monoFont }
    Binding { target: Theme; property: "textScale"; value: Theme.scaleFor(Appearance.textSize) }

    readonly property var t: Theme.t
    readonly property bool maximized: visibility === Window.Maximized || visibility === Window.FullScreen
    readonly property real radius: maximized ? 0 : t.appRadius
    readonly property bool modified: editor.textDocument.modified
    readonly property bool modal: confirm.visible || fileDialog.visible || printOverlay.visible
    readonly property real lineHeight: 1.5
    property bool closing: false
    property string banner: ""            // "recovered", or the disk state
    property string lastNeedle: ""

    TextDocument {
        id: doc
        onDiskStateChanged: {
            if (diskState === "changed" && !win.modified) win.reloadKeepingPlace()
            else win.banner = diskState
        }
    }

    Component.onCompleted: {
        if (recoveryId) {
            const r = doc.restoreStash(recoveryId)
            if (r.ok) { setText(r.text, true); banner = "recovered"; return }
        }
        if (startPath && openPath(startPath)) return
        doc.reset()
        setText("", false)
    }

    // ---- the document ------------------------------------------------------
    function setText(text, keepModified) {
        editor.text = text
        doc.prepare(editor.textDocument, lineHeight)
        editor.cursorPosition = 0
        flick.contentX = 0; flick.contentY = 0
        // Recovered text: unsaved again, and copied aside again
        if (keepModified) { editor.textDocument.modified = true; doc.stash(text) }
    }
    function openPath(path) {
        const r = doc.load(path)
        if (!r.ok) { toast(r.error); return false }
        setText(r.text, false)
        banner = ""
        if (r.isNew) note(qsTr("New file"))
        return true
    }
    function reloadKeepingPlace() {
        const pos = editor.cursorPosition, y = flick.contentY
        const r = doc.load(doc.path)
        if (!r.ok) { banner = doc.diskState; return }
        setText(r.text, false)
        editor.cursorPosition = Math.min(pos, editor.length)
        flick.contentY = Math.min(y, Math.max(0, flick.contentHeight - flick.height))
        banner = ""
        note(qsTr("Updated with changes from another program"))
    }
    // Ask about unsaved changes, then carry on.
    function confirmDiscard(then) {
        if (!modified) { then(); return }
        confirm.ask(qsTr("Save changes to “%1”?").arg(doc.name),
                    qsTr("If you don't save, your changes will be lost."),
                    qsTr("Save"), () => save(then),
                    { danger: false, alt: qsTr("Don't Save"),
                      onAlt: () => { doc.discardStash(); editor.textDocument.modified = false; then() } })
    }
    function save(then) {
        if (!doc.path) { saveAs(then); return }
        if (doc.readOnly && doc.exists) {
            toast(qsTr("“%1” is read-only. Save your changes as a copy.").arg(doc.name))
            saveAs(then)
            return
        }
        writeTo("", false, then)
    }
    function saveAs(then) {
        const folder = doc.path ? NotesApp.folderOf(doc.path) : NotesApp.lastFolder
        const name = doc.path ? doc.name : NotesApp.suggestedName(editor.text)
        fileDialog.openIn("save", folder, name, (path) => writeTo(path, false, then))
    }
    function writeTo(path, overwriteNewer, then) {
        const r = doc.save(editor.text, path, overwriteNewer)
        if (r.newer) {
            confirm.ask(qsTr("“%1” changed since you opened it").arg(doc.name),
                        qsTr("Another program saved a newer version. Save yours over it?"),
                        qsTr("Save Mine"), () => writeTo(path, true, then))
            return
        }
        if (!r.ok) { toast(r.error); return }
        editor.textDocument.modified = false
        doc.discardStash()
        banner = ""
        note(r.note || qsTr("Saved"))
        if (then) then()
    }
    function newDocument() {
        confirmDiscard(() => { doc.discardStash(); doc.reset(); setText("", false); banner = "" })
    }
    function openDialog() {
        confirmDiscard(() => {
            const folder = doc.exists ? NotesApp.folderOf(doc.path) : NotesApp.lastFolder
            fileDialog.openIn("open", folder, "", (path) => { doc.discardStash(); openPath(path) })
        })
    }
    onModifiedChanged: if (!modified) doc.discardStash()
    onClosing: (close) => {
        if (!closing && modified) {
            close.accepted = false
            confirmDiscard(() => { closing = true; win.close() })
            return
        }
        doc.discardStash()   // NotesApp frees the closed window
    }
    // Unsaved text is copied aside as you type, so a crash loses nothing.
    Timer { id: stashTimer; interval: 1500; onTriggered: if (win.modified) doc.stash(editor.text) }

    // ---- editing helpers -----------------------------------------------------
    function insertText(text) {
        if (editor.selectedText !== "") editor.remove(editor.selectionStart, editor.selectionEnd)
        editor.insert(editor.cursorPosition, text)
    }
    function zoomBy(step) { NotesApp.zoom = Math.max(50, Math.min(300, NotesApp.zoom + step)) }
    function ensureVisible(r) {
        const maxX = Math.max(0, flick.contentWidth - flick.width)
        const maxY = Math.max(0, flick.contentHeight - flick.height)
        if (r.x < flick.contentX + 18) flick.contentX = Math.max(0, r.x - 18)
        else if (r.x + r.width > flick.contentX + flick.width - 18) flick.contentX = Math.min(maxX, r.x + r.width - flick.width + 18)
        if (r.y < flick.contentY) flick.contentY = Math.max(0, r.y - 4)
        else if (r.y + r.height > flick.contentY + flick.height) flick.contentY = Math.min(maxY, r.y + r.height - flick.height + 16)
    }

    // Find
    function findStep(backward) {
        const needle = findBar.needle || lastNeedle
        if (!needle) { findBar.show("find", oneLineSelection()); return }
        lastNeedle = needle
        const r = doc.find(editor.textDocument, needle, backward ? editor.selectionStart : editor.selectionEnd, backward, findBar.matchCase)
        if (r.start < 0) { findBar.info = qsTr("Not found"); return }
        editor.select(r.start, r.end)
        updateMatchInfo(needle)
    }
    function findAsYouType() {
        const needle = findBar.needle
        if (!needle) { findBar.info = ""; return }
        lastNeedle = needle
        const r = doc.find(editor.textDocument, needle, editor.selectionStart, false, findBar.matchCase)
        if (r.start < 0) { findBar.info = qsTr("Not found"); editor.deselect(); return }
        editor.select(r.start, r.end)
        updateMatchInfo(needle)
    }
    function updateMatchInfo(needle) {
        const m = doc.matchInfo(editor.textDocument, needle, editor.selectionStart, findBar.matchCase)
        findBar.info = m.total === 0 ? qsTr("Not found")
                     : (m.index > 0 ? qsTr("%1 of %2").arg(m.index).arg(m.total) : qsTr("%1 found").arg(m.total))
    }
    function replaceOne() {
        const needle = findBar.needle
        if (!needle) return
        const sel = editor.selectedText
        const same = findBar.matchCase ? sel === needle : sel.toLowerCase() === needle.toLowerCase()
        if (same) {
            const start = editor.selectionStart
            doc.replaceSelection(editor.textDocument, start, editor.selectionEnd, findBar.replacement)
            editor.cursorPosition = start + findBar.replacement.length
        }
        findStep(false)
    }
    function replaceAll() {
        const n = doc.replaceAll(editor.textDocument, findBar.needle, findBar.replacement, findBar.matchCase)
        findBar.info = n === 0 ? qsTr("Not found") : (n === 1 ? qsTr("Replaced 1") : qsTr("Replaced %1").arg(n))
    }
    // The selection, if it's one line: the natural thing to look for
    function oneLineSelection() {
        const sel = editor.selectedText
        return /[\n\u2029]/.test(sel) ? "" : sel
    }
    function closeFind() { findBar.mode = ""; editor.forceActiveFocus() }

    // ---- menus -----------------------------------------------------------------
    readonly property var menus: [
        { title: qsTr("File"), entries: () => [
            { id: "new", label: qsTr("New"), shortcut: "Ctrl+N" },
            { id: "newWindow", label: qsTr("New Window"), shortcut: "Ctrl+Shift+N" },
            { id: "open", label: qsTr("Open…"), shortcut: "Ctrl+O" },
            { separator: true },
            { id: "save", label: qsTr("Save"), shortcut: "Ctrl+S" },
            { id: "saveAs", label: qsTr("Save As…"), shortcut: "Ctrl+Shift+S" },
            { separator: true },
            { id: "showInFiles", label: qsTr("Show in Files"), enabled: doc.exists },
            { separator: true },
            { id: "print", label: qsTr("Print…"), shortcut: "Ctrl+P" },
            { separator: true },
            { id: "close", label: qsTr("Close"), shortcut: "Ctrl+W" } ] },
        { title: qsTr("Edit"), entries: () => editEntries(true) },
        { title: qsTr("View"), entries: () => [
            { id: "zoomIn", label: qsTr("Zoom In"), shortcut: "Ctrl++" },
            { id: "zoomOut", label: qsTr("Zoom Out"), shortcut: "Ctrl+−" },
            { id: "zoomReset", label: qsTr("Actual Size"), shortcut: "Ctrl+0" },
            { separator: true },
            { id: "wrap", label: qsTr("Word Wrap"), checked: NotesApp.wrap },
            { id: "mono", label: qsTr("Monospaced Font"), checked: NotesApp.monospace },
            { id: "status", label: qsTr("Status Bar"), checked: NotesApp.statusBar } ] }
    ]
    function editEntries(full) {
        const hasSel = editor.selectedText !== ""
        const list = [
            { id: "undo", label: qsTr("Undo"), shortcut: "Ctrl+Z", enabled: editor.canUndo },
            { id: "redo", label: qsTr("Redo"), shortcut: "Ctrl+Shift+Z", enabled: editor.canRedo },
            { separator: true },
            { id: "cut", label: qsTr("Cut"), shortcut: "Ctrl+X", enabled: hasSel },
            { id: "copy", label: qsTr("Copy"), shortcut: "Ctrl+C", enabled: hasSel },
            { id: "paste", label: qsTr("Paste"), shortcut: "Ctrl+V", enabled: editor.canPaste },
            { id: "delete", label: qsTr("Delete"), shortcut: "Del", enabled: hasSel },
            { separator: true } ]
        if (full) list.push(
            { id: "find", label: qsTr("Find…"), shortcut: "Ctrl+F" },
            { id: "findNext", label: qsTr("Find Next"), shortcut: "F3", enabled: (findBar.needle || lastNeedle) !== "" },
            { id: "findPrevious", label: qsTr("Find Previous"), shortcut: "Shift+F3", enabled: (findBar.needle || lastNeedle) !== "" },
            { id: "replace", label: qsTr("Replace…"), shortcut: "Ctrl+H" },
            { id: "goto", label: qsTr("Go to Line…"), shortcut: "Ctrl+G" },
            { separator: true })
        list.push({ id: "selectAll", label: qsTr("Select All"), shortcut: "Ctrl+A" })
        if (full) list.push({ id: "timeDate", label: qsTr("Time and Date"), shortcut: "F5" })
        return list
    }
    function run(id) {
        switch (id) {
        case "new": newDocument(); break
        case "newWindow": NotesApp.newWindow(); break
        case "open": openDialog(); break
        case "save": save(null); break
        case "saveAs": saveAs(null); break
        case "showInFiles": NotesApp.showInFiles(doc.path); break
        case "print": printOverlay.open({ title: doc.name || qsTr("Untitled"), remakes: true }); break
        case "close": win.close(); break
        case "undo": editor.undo(); break
        case "redo": editor.redo(); break
        case "cut": editor.cut(); break
        case "copy": editor.copy(); break
        case "paste": editor.paste(); break
        case "delete": editor.remove(editor.selectionStart, editor.selectionEnd); break
        case "find": findBar.show("find", win.oneLineSelection()); break
        case "findNext": findStep(false); break
        case "findPrevious": findStep(true); break
        case "replace": findBar.show("replace", win.oneLineSelection()); break
        case "goto": findBar.lines = doc.lineCount(editor.textDocument); findBar.show("goto"); break
        case "selectAll": editor.selectAll(); break
        case "timeDate": insertText(NotesApp.timeDate()); break
        case "zoomIn": zoomBy(10); break
        case "zoomOut": zoomBy(-10); break
        case "zoomReset": NotesApp.zoom = 100; break
        case "wrap": NotesApp.wrap = !NotesApp.wrap; break
        case "mono": NotesApp.monospace = !NotesApp.monospace; break
        case "status": NotesApp.statusBar = !NotesApp.statusBar; break
        }
    }

    // A cell of the status bar
    component Cell: Item {
        property alias text: label.text
        width: label.implicitWidth + 24; height: parent ? parent.height : 0
        Rectangle { x: 0; y: 7; width: 1; height: parent.height - 14; color: Theme.c.divider }
        Text {
            id: label
            anchors.centerIn: parent
            color: Theme.c.muted; font.family: win.t.font; font.pixelSize: Theme.fs(12)
        }
    }

    // Keyboard shortcuts (copy, paste, undo and select all are the editor's own)
    component Key: Shortcut { enabled: !win.modal }
    Key { sequence: "Ctrl+N"; onActivated: win.run("new") }
    Key { sequence: "Ctrl+Shift+N"; onActivated: win.run("newWindow") }
    Key { sequence: StandardKey.Open; onActivated: win.run("open") }
    Key { sequence: StandardKey.Save; onActivated: win.run("save") }
    Key { sequence: "Ctrl+Shift+S"; onActivated: win.run("saveAs") }
    Key { sequence: "Ctrl+W"; onActivated: win.run("close") }
    Key { sequence: StandardKey.Print; onActivated: win.run("print") }
    Key { sequence: "Ctrl+Y"; onActivated: win.run("redo") }
    Key { sequence: StandardKey.Find; onActivated: win.run("find") }
    Key { sequence: "F3"; onActivated: win.run("findNext") }
    Key { sequence: "Shift+F3"; onActivated: win.run("findPrevious") }
    Key { sequence: "Ctrl+H"; onActivated: win.run("replace") }
    Key { sequence: "Ctrl+G"; onActivated: win.run("goto") }
    Key { sequence: "F5"; onActivated: win.run("timeDate") }
    Key { sequences: ["Ctrl+=", "Ctrl++", StandardKey.ZoomIn]; onActivated: win.run("zoomIn") }
    Key { sequences: ["Ctrl+-", StandardKey.ZoomOut]; onActivated: win.run("zoomOut") }
    Key { sequence: "Ctrl+0"; onActivated: win.run("zoomReset") }
    Key { sequences: ["F10", "Alt+F"]; onActivated: menuBar.open(0, true) }
    Key { sequence: "Alt+E"; onActivated: menuBar.open(1, true) }
    Key { sequence: "Alt+V"; onActivated: menuBar.open(2, true) }

    // ---- messages ----------------------------------------------------------------
    property string message: ""
    function toast(text) { message = text; toastTimer.restart() }
    Timer { id: toastTimer; interval: 6000; onTriggered: win.message = "" }
    property string noteText: ""
    function note(text) { noteText = text; noteTimer.restart() }
    Timer { id: noteTimer; interval: 4000; onTriggered: win.noteText = "" }

    // ---- window ----------------------------------------------------------------
    Item {
        id: frame
        anchors.fill: parent
        readonly property real gap: win.t.panelGap

        WindowBackdrop { anchors.fill: parent; radius: win.radius }

        TitleBar {
            id: titleBar
            width: parent.width
            title: win.modified ? qsTr("%1 — Edited").arg(doc.name) : doc.name
            clear: true
            active: win.active
            maximized: win.maximized
            radius: win.radius
            onCloseClicked: win.close()
            onMinimizeClicked: WindowControl.minimize(win)
            onMaximizeClicked: WindowControl.toggleMaximize(win)
            onDragStarted: WindowControl.startMove(win)
        }

        // The page, its menus and its status, on one floating panel
        Panel {
            id: sheet
            x: frame.gap; y: titleBar.height + (win.t.titleClear ? 0 : frame.gap)
            width: parent.width - 2 * frame.gap; height: parent.height - y - frame.gap

            MenuBar {
                id: menuBar
                width: parent.width
                menu: menu
                menus: win.menus
            }

            FindBar {
                id: findBar
                anchors.top: menuBar.bottom
                width: parent.width
                onFindNext: win.findStep(false)
                onFindPrevious: win.findStep(true)
                onReplaceOne: win.replaceOne()
                onReplaceAll: win.replaceAll()
                onGoToLine: (line) => { editor.cursorPosition = doc.positionOfLine(editor.textDocument, line); win.closeFind() }
                onCloseRequested: win.closeFind()
                onNeedleEdited: win.findAsYouType()
            }

            // Things to know about the file, with what you can do about them
            Rectangle {
                id: bannerBar
                anchors.top: findBar.bottom
                width: parent.width
                readonly property bool shown: win.banner === "recovered" || win.banner === "gone"
                                              || (win.banner === "changed" && win.modified)
                visible: shown
                height: shown ? 38 : 0
                color: win.t.cSelBg
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: win.t.toolBorder }
                Accessible.role: Accessible.AlertMessage
                Accessible.name: bannerText.text
                Text {
                    id: bannerText
                    x: 16; anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - bannerButtons.width - 40
                    elide: Text.ElideRight
                    text: win.banner === "recovered" ? qsTr("Notes kept your unsaved changes from last time. Save them, or close to let them go.")
                        : win.banner === "gone" ? qsTr("“%1” was deleted or moved. Save to keep this text.").arg(doc.name)
                        : qsTr("Another program changed “%1”.").arg(doc.name)
                    color: win.t.cSelText; font.family: win.t.font; font.pixelSize: Theme.fs(13)
                }
                Row {
                    id: bannerButtons
                    anchors.right: parent.right; anchors.rightMargin: 12; anchors.verticalCenter: parent.verticalCenter
                    spacing: 8
                    FButton {
                        visible: win.banner === "changed"
                        text: qsTr("Reload"); padding: 10
                        onClicked: { editor.textDocument.modified = false; win.reloadKeepingPlace() }
                    }
                    FButton {
                        visible: win.banner === "changed"
                        text: qsTr("Keep Mine"); padding: 10
                        onClicked: { doc.acceptDiskVersion(); win.banner = "" }
                    }
                    FButton {
                        visible: win.banner !== "changed"
                        text: qsTr("OK"); padding: 10
                        onClicked: win.banner = ""
                    }
                }
            }

            // The page
            Item {
                id: page
                anchors.top: bannerBar.bottom
                anchors.bottom: statusBar.visible ? statusBar.top : parent.bottom
                anchors.bottomMargin: statusBar.visible ? 0 : win.t.panelRadius / 2
                width: parent.width
                clip: true

                Flickable {
                    id: flick
                    anchors.fill: parent
                    // Scrolled by the wheel handler below, so dragging selects text.
                    interactive: false
                    contentWidth: editor.width
                    contentHeight: editor.height
                    boundsBehavior: Flickable.StopAtBounds

                    TextEdit {
                        id: editor
                        width: NotesApp.wrap ? flick.width : Math.max(flick.width, implicitWidth)
                        height: Math.max(flick.height, implicitHeight)
                        leftPadding: 18; rightPadding: 18; topPadding: 16; bottomPadding: 16
                        focus: true
                        textFormat: TextEdit.PlainText
                        wrapMode: NotesApp.wrap ? TextEdit.Wrap : TextEdit.NoWrap
                        selectByMouse: true
                        persistentSelection: true
                        readonly property bool strongSelection: win.t.appRadius === 0 || win.t.style === "gel"
                        color: win.t.cText
                        selectionColor: strongSelection ? win.t.cSelBg
                                      : Qt.rgba(Qt.color(win.t.accent).r, Qt.color(win.t.accent).g, Qt.color(win.t.accent).b, 0.28)
                        selectedTextColor: strongSelection ? win.t.cSelText : win.t.cText
                        font.family: NotesApp.monospace ? win.t.monoFont : win.t.font
                        font.pixelSize: Math.round(14 * NotesApp.zoom / 100 * Theme.textScale)
                        tabStopDistance: metrics.averageCharacterWidth * 4
                        Accessible.name: doc.name
                        onCursorRectangleChanged: win.ensureVisible(cursorRectangle)
                        onTextChanged: if (win.modified) stashTimer.restart()
                        FontMetrics { id: metrics; font: editor.font }
                    }
                }

                // Wheel and touchpad scrolling; Ctrl + wheel zooms
                WheelHandler {
                    target: null
                    onWheel: (e) => {
                        if (e.modifiers & Qt.ControlModifier) {
                            if (e.angleDelta.y > 0) win.zoomBy(10)
                            else if (e.angleDelta.y < 0) win.zoomBy(-10)
                            return
                        }
                        const step = metrics.height * win.lineHeight * 3
                        let dy = e.pixelDelta.y !== 0 ? e.pixelDelta.y : e.angleDelta.y / 120 * step
                        let dx = e.pixelDelta.x !== 0 ? e.pixelDelta.x : e.angleDelta.x / 120 * step
                        if ((e.modifiers & Qt.ShiftModifier) && dx === 0) { dx = dy; dy = 0 }
                        flick.contentY = Math.max(0, Math.min(flick.contentHeight - flick.height, flick.contentY - dy))
                        flick.contentX = Math.max(0, Math.min(flick.contentWidth - flick.width, flick.contentX - dx))
                    }
                }

                // Right click: the Edit menu's basics
                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.RightButton
                    cursorShape: Qt.IBeamCursor
                    onPressed: (e) => {
                        editor.forceActiveFocus()
                        const p = mapToItem(frame, e.x, e.y)
                        menu.openAt(p.x, p.y, win.editEntries(false))
                    }
                }

                ScrollBar {
                    flickable: flick
                    anchors.right: parent.right; anchors.top: parent.top
                    anchors.bottom: parent.bottom; anchors.bottomMargin: hbar.visible ? hbar.height : 0
                }
                ScrollBar {
                    id: hbar
                    flickable: flick
                    horizontal: true
                    anchors.left: parent.left; anchors.bottom: parent.bottom
                    anchors.right: parent.right; anchors.rightMargin: 12
                }
            }

            // Status bar, along the bottom of the panel (as Files' status line)
            Rectangle {
                id: statusBar
                visible: NotesApp.statusBar
                anchors.bottom: parent.bottom
                width: parent.width; height: Math.round(Theme.fs(12) * 1.4 + 14)
                color: "transparent"
                Rectangle { width: parent.width; height: 1; color: Theme.c.divider }
                // (editor.length: also recount when text changes before the cursor)
                readonly property point lc: editor.length >= 0 ? doc.lineColumn(editor.textDocument, editor.cursorPosition) : Qt.point(1, 1)

                Text {
                    x: 14; anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - cells.width - 40
                    elide: Text.ElideRight
                    text: win.noteText !== "" ? win.noteText
                        : (doc.readOnly && doc.exists ? qsTr("Read-only")
                        : (!doc.exists && doc.path ? qsTr("New file") : (doc.exists ? NotesApp.displayPath(doc.path) : "")))
                    color: Theme.c.muted; font.family: win.t.font; font.pixelSize: Theme.fs(12)
                }
                Row {
                    id: cells
                    anchors.right: parent.right; anchors.rightMargin: 6
                    height: parent.height
                    Cell { text: qsTr("Ln %1, Col %2").arg(statusBar.lc.y).arg(statusBar.lc.x) }
                    Cell { text: NotesApp.zoom + "%" }
                    Cell { text: doc.crlf ? qsTr("Windows (CRLF)") : qsTr("Unix (LF)") }
                    Cell { text: doc.encoding }
                }
            }
        }

        // Errors and the like
        Glass {
            kind: "menu"
            visible: win.message !== ""
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: sheet.bottom; anchors.bottomMargin: (statusBar.visible ? statusBar.height : 0) + 14
            width: Math.min(messageText.implicitWidth + 32, frame.width - 40)
            height: messageText.implicitHeight + 18
            Text {
                id: messageText
                anchors.centerIn: parent
                width: Math.min(implicitWidth, frame.width - 72)
                wrapMode: Text.Wrap
                text: win.message
                color: win.t.text; font.family: win.t.font; font.pixelSize: Theme.fs(13)
            }
            Accessible.role: Accessible.AlertMessage
            Accessible.name: win.message
        }

        // Files dropped on the window open in it
        DropArea {
            anchors.fill: parent
            keys: ["text/uri-list"]
            onDropped: (drop) => {
                if (!drop.hasUrls || drop.urls.length === 0) return
                const url = drop.urls[0].toString()
                drop.accept(Qt.CopyAction)
                win.confirmDiscard(() => { doc.discardStash(); win.openPath(url) })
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

        ContextMenu {
            id: menu
            passThrough: menuBar
            menuWidth: 250
            onChosen: (id) => win.run(id)
            onClosed: if (!findBar.visible) editor.forceActiveFocus()
        }
        FileDialog { id: fileDialog; onClosed: editor.forceActiveFocus() }
        ConfirmDialog { id: confirm; onClosed: if (!fileDialog.visible) editor.forceActiveFocus() }
        // Print (Ctrl+P): Ferrix's one print sheet; the text is laid out again for each paper
        PrintOverlay {
            id: printOverlay
            anchors.fill: parent
            onWantDocument: (o, forPrint) => printOverlay.deliver(NotesApp.printPdf(editor.text, o, doc.name || qsTr("Untitled")), forPrint)
            onDone: (r) => editor.forceActiveFocus()
        }
    }
}
