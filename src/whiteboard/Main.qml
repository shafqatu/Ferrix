import QtQuick
import QtQuick.Window
import Ferrix.Ui
import Ferrix.App
import Ferrix.Whiteboard
import Ferrix.Print
import "WbIcons.js" as Icons

// Ferrix Whiteboard (canvas boards Whiteboard and WhiteboardMore): the title
// area with the board's name and whether it's saved, the tools, the endless
// board with its cards (Pen, Style, Detect shapes, Frames, Shapes) and the
// zoom card, and the sheets (New board, Open, Export, Add a picture).
// Wayfire adds the theme's outline, shadow and resize margin around it. In the
// Mac app (~/work/whiteboard) the window has the Mac's own frame and buttons
// instead, and its menu bar drives run().
Window {
    id: win
    width: 1320; height: 760
    minimumWidth: 760; minimumHeight: 460
    visible: true
    color: "transparent"
    // The system's own frame around our title area, when the app starts us with its flags
    property int nativeFlags: 0
    readonly property bool nativeFrame: nativeFlags !== 0
    flags: nativeFrame ? nativeFlags : Qt.Window | Qt.FramelessWindowHint
    title: qsTr("%1 — Whiteboard").arg(board.name)

    // The desktop's look, live
    Binding { target: Theme; property: "name"; value: Appearance.theme }
    Binding { target: Theme; property: "night"; value: Appearance.dark }
    Binding { target: Theme; property: "level"; value: Appearance.level }
    Binding { target: Theme; property: "accentOverride"; value: Appearance.accent }
    Binding { target: Theme; property: "reduceMotion"; value: Appearance.reduceMotion }
    Binding { target: Theme; property: "uiFont"; value: Appearance.uiFont }
    Binding { target: Theme; property: "monoFont"; value: Appearance.monoFont }
    Binding { target: Theme; property: "textScale"; value: Theme.scaleFor(Appearance.textSize) }

    readonly property var t: Theme.t
    readonly property Board board: WhiteboardApp.board
    readonly property bool maximized: visibility === Window.Maximized || visibility === Window.FullScreen
    readonly property real radius: maximized || nativeFrame ? 0 : t.appRadius
    readonly property bool sheetOpen: newSheet.visible || openSheet.visible || exportSheet.visible || picker.visible || question.visible || printOverlay.visible
                                      || mermaidSheet.visible || mermaidFiles.visible
    property bool detectOpen: false
    property bool framesOpen: false
    property bool renaming: false
    // The Mermaid editor: open while a diagram's text is in it; beside or below the board
    readonly property bool editorOpen: mermaid.diagramId !== 0
    readonly property string editorPlace: WhiteboardApp.settings.mermaidPlace === "below" ? "below" : "side"
    property real editorSide: WhiteboardApp.settings.mermaidSide || 460
    property real editorBelow: WhiteboardApp.settings.mermaidBelow || 264
    property Item mermaidButton: null

    Component.onCompleted: {
        WhiteboardApp.canvas = canvas
        canvas.forceActiveFocus()
    }
    onClosing: { mermaid.flush(); WhiteboardApp.saveNow() }

    MermaidEditor {
        id: mermaid
        objectName: "mermaidEditor"
        canvas: canvas
        colours: Tokens.codeColours
    }
    // A diagram's text in the editor, and the diagram where it can be seen
    function openEditor(id) {
        textEditor.finish()
        mermaid.open(id)
        canvas.selectDiagram(id)
        Qt.callLater(() => {
            // The board got narrower (or shorter): all of the diagram in what's left
            canvas.showDiagram(id)
            editorPanel.focusText()
        })
    }
    function closeEditor() { mermaid.close(); canvas.forceActiveFocus() }
    function newDiagram() {
        const id = canvas.addDiagram(qsTr("flowchart TD\n  start([Start]) --> step[First step]\n  step --> done([Done])\n"), -1, -1, true, -1)
        if (id) openEditor(id)
    }
    function openMermaidMenu() {
        textEditor.finish()
        const b = win.mermaidButton
        const p = b ? b.mapToItem(boardArea, 0, 0) : Qt.point(12, 0)
        mermaidMenu.open(p.x, 4)
    }
    function mermaidChosen(id) {
        switch (id) {
        case "new": newDiagram(); break
        case "template": mermaidSheet.openGallery(); break
        case "paste": canvas.pasteMermaid(); canvas.forceActiveFocus(); break
        case "file": mermaidFiles.open(); break
        }
    }

    Connections {
        target: WhiteboardApp
        function onToast(text, path) { win.toast(text, path) }
        function onRaiseRequested() { win.show(); win.raise(); win.requestActivate() }
    }

    // ---- messages ------------------------------------------------------------------
    property string toastText: ""
    property string toastPath: ""
    function toast(text, path) { toastText = text; toastPath = path || ""; toastTimer.restart() }
    Timer { id: toastTimer; interval: 5000; onTriggered: win.toastText = "" }
    property string detected: ""
    property int pastedDiagram: 0
    Timer { id: pastedTimer; interval: 8000; onTriggered: win.pastedDiagram = 0 }
    property point detectedAt
    Timer { id: detectedTimer; interval: 3500; onTriggered: win.detected = "" }

    // A PNG exported with its board inside: open that board, or just add the picture?
    function askAboutPicture(path, x, y) {
        question.ask(qsTr("This picture carries a board"),
                     qsTr("It was exported from Whiteboard with its board inside. Open the board to change it, or add the picture to this board as it is."),
                     qsTr("Open the Board"), () => WhiteboardApp.openBoard(path),
                     { danger: false, alt: qsTr("Add as Picture"), onAlt: () => canvas.addPictureFile(path, x, y) })
    }

    // ---- what the board does -----------------------------------------------------------
    function pickTool(id) {
        textEditor.finish()   // words being typed are kept, not dropped
        if (id === "picture") { picker.open(); return }
        if (id === "library") { canvas.tool = canvas.tool === "library" ? "select" : "library"; return }
        if (id === "mermaid") { mermaidMenu.visible ? mermaidMenu.close() : openMermaidMenu(); return }
        if (id === "frame" && canvas.tool === "frame") { canvas.tool = "select"; return }
        canvas.tool = id
        canvas.forceActiveFocus()
    }
    function present() {
        textEditor.finish()
        const slides = board.frames
        let start = 0
        for (let i = 0; i < slides.length; ++i) if (canvas.selection.indexOf(slides[i].id) >= 0) start = i
        presenter.active = true
        presenter.item.startSlide = start
    }
    function run(id) {
        textEditor.finish()
        switch (id) {
        case "new": newSheet.sketchy = canvas.defaults.style !== "normal"; newSheet.hand = canvas.defaults.text !== "normal"; newSheet.open(); break
        case "open": openSheet.open(); break
        case "rename": renaming = true; nameField.text = board.name; nameField.input.forceActiveFocus(); nameField.input.selectAll(); break
        case "showInFiles": WhiteboardApp.showInFiles(board.path || WhiteboardApp.boardsFolder); break
        case "olderVersions": WhiteboardApp.olderVersions(board.path); break
        case "export": exportSheet.open(); break
        case "print": printOverlay.open({ title: board.name, remakes: true, landscape: true }); break
        case "present": present(); break
        case "frames": framesOpen = !framesOpen; break
        case "grid": canvas.grid = !canvas.grid; break
        case "everything": canvas.showEverything(); break
        case "zoomIn": canvas.zoomIn(); break
        case "zoomOut": canvas.zoomOut(); break
        case "zoom100": canvas.zoomTo(100); break
        case "cut": canvas.cut(); break
        case "copy": canvas.copy(); break
        case "paste": canvas.paste(); break
        case "duplicate": canvas.duplicate(); break
        case "delete": canvas.deleteSelected(); break
        case "front": canvas.bringToFront(); break
        case "back": canvas.sendToBack(); break
        case "group": canvas.selectionGrouped ? canvas.ungroup() : canvas.group(); break
        case "lock": canvas.toggleLock(); break
        case "picture": canvas.copyAsPicture(); break
        case "selectAll": canvas.selectAll(); break
        case "frameIt": canvas.addFrame(); break
        }
    }
    // A menu as this computer has it: the Mac's own key signs, and none of Ferrix's own entries
    function forHere(entries) {
        if (!Tokens.mac) return entries
        const keys = (k) => k === "F5" ? "⌥⌘P" : Tokens.keys(k)
        return entries.filter((e) => e.id !== "olderVersions").map((e) => e.shortcut ? Object.assign({}, e, { shortcut: keys(e.shortcut) }) : e)
    }
    readonly property var boardMenu: [
        { id: "new", label: qsTr("New Board…"), shortcut: "Ctrl+N" },
        { id: "open", label: qsTr("Open a Board…"), shortcut: "Ctrl+O" },
        { separator: true },
        { id: "rename", label: qsTr("Rename…") },
        { id: "showInFiles", label: Tokens.showInFiles, enabled: board.path !== "" },
        { id: "olderVersions", label: qsTr("Older Versions…"), enabled: board.path !== "" },
        { separator: true },
        { id: "frames", label: qsTr("Frames"), checked: framesOpen },
        { id: "grid", label: qsTr("Dot Grid"), checked: canvas.grid },
        { separator: true },
        { id: "export", label: qsTr("Export…"), shortcut: "Ctrl+E" },
        { id: "print", label: qsTr("Print…"), shortcut: "Ctrl+P" },
        { id: "present", label: qsTr("Present"), shortcut: "F5" }
    ]
    function contextEntries(onSelection) {
        if (!onSelection) return [
            { id: "paste", label: qsTr("Paste"), shortcut: "Ctrl+V" },
            { id: "selectAll", label: qsTr("Select All"), shortcut: "Ctrl+A" },
            { separator: true },
            { id: "everything", label: qsTr("Show Everything"), shortcut: "Shift+1" },
            { id: "grid", label: qsTr("Dot Grid"), checked: canvas.grid }]
        const locked = canvas.selectionLocked
        return [
            { id: "cut", label: qsTr("Cut"), shortcut: "Ctrl+X", enabled: !locked },
            { id: "copy", label: qsTr("Copy"), shortcut: "Ctrl+C" },
            { id: "paste", label: qsTr("Paste"), shortcut: "Ctrl+V" },
            { id: "duplicate", label: qsTr("Duplicate"), shortcut: "Ctrl+D", enabled: !locked },
            { id: "delete", label: qsTr("Delete"), shortcut: "Del", enabled: !locked },
            { separator: true },
            { id: "front", label: qsTr("Bring to Front"), shortcut: "Ctrl+Shift+]", enabled: !locked },
            { id: "back", label: qsTr("Send to Back"), shortcut: "Ctrl+Shift+[", enabled: !locked },
            { id: "group", label: canvas.selectionGrouped ? qsTr("Ungroup") : qsTr("Group", "verb"), shortcut: canvas.selectionGrouped ? "Ctrl+Shift+G" : "Ctrl+G",
              enabled: !locked && (canvas.selectionGrouped || canvas.selectionCount > 1) },
            { id: "lock", label: locked ? qsTr("Unlock") : qsTr("Lock"), shortcut: "Ctrl+Shift+L" },
            { separator: true },
            { id: "frameIt", label: qsTr("Put in a Frame") },
            { id: "picture", label: qsTr("Copy as Picture"), shortcut: "Ctrl+Shift+C" }]
    }

    // Window-wide keys (the board handles its own); the Mac app's menu bar has them instead
    component Key: Shortcut { enabled: !win.nativeFrame && !win.sheetOpen && canvas.editingId === 0 }
    Key { sequence: "Ctrl+N"; onActivated: win.run("new") }
    Key { sequence: StandardKey.Open; onActivated: win.run("open") }
    Key { sequence: "Ctrl+E"; onActivated: win.run("export") }
    Key { sequence: StandardKey.Print; onActivated: win.run("print") }
    Key { sequence: "F5"; onActivated: win.run("present") }
    Key { sequence: StandardKey.Save; onActivated: { WhiteboardApp.saveNow(); win.toast(qsTr("Saved in %1").arg(board.path ? qsTr("Documents › Boards") : ""), "") } }
    Key { sequence: "Ctrl+W"; onActivated: win.close() }

    // ---- window -------------------------------------------------------------------------
    Item {
        id: frame
        anchors.fill: parent

        Item {
            anchors.fill: parent
            clip: true
            Rectangle { y: -win.radius - 1; width: parent.width; height: parent.height + win.radius + 1; radius: win.radius; color: win.t.cBg }
        }

        TitleBar {
            id: titleBar
            width: parent.width
            height: win.nativeFrame ? 32 : 38   // a Mac's title bar: its buttons in the middle of ours
            title: ""
            active: win.active
            maximized: win.maximized
            radius: win.radius
            windowButtons: !win.nativeFrame
            onCloseClicked: win.close()
            onMinimizeClicked: WindowControl.minimize(win)
            onMaximizeClicked: WindowControl.toggleMaximize(win)
            onDragStarted: WindowControl.startMove(win)
        }
        // The board's name (a menu: new, open, rename…) and whether it's saved
        Item {
            id: titleArea
            anchors.centerIn: titleBar
            width: titleRow.implicitWidth + 16; height: 28
            visible: !win.renaming
            Rectangle {
                anchors.fill: parent
                radius: Tokens.btnRadius
                color: titleMouse.containsMouse ? win.t.cHover : (win.t.stripeA !== "" ? win.t.toolBg : "transparent")
            }
            Row {
                id: titleRow
                anchors.centerIn: parent
                spacing: 8
                Text {
                    anchors.baseline: parent.children[1].baseline
                    text: board.name
                    color: win.t.toolText
                    opacity: win.active ? 1 : 0.6
                    font.family: win.t.font; font.pixelSize: Theme.fs(13); font.weight: Font.DemiBold
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: ({ saved: qsTr("Saved"), saving: qsTr("Saving…"), edited: qsTr("Edited"), "new": qsTr("New"),
                             error: qsTr("Not saved") })[board.saveState] || ""
                    color: board.saveState === "error" ? win.t.danger : win.t.toolMuted
                    font.family: win.t.font; font.pixelSize: Theme.fs(12)
                }
                PathIcon {
                    anchors.verticalCenter: parent.verticalCenter
                    size: 12; lineWidth: 2.4
                    path: Icons.icons.chevron
                    color: win.t.toolMuted
                }
            }
            MouseArea {
                id: titleMouse
                anchors.fill: parent
                hoverEnabled: true
                onClicked: menu.openAt(titleArea.x, titleArea.y + titleArea.height + 4, win.forHere(win.boardMenu), false)
                onDoubleClicked: win.run("rename")
            }
            Accessible.role: Accessible.ButtonMenu
            Accessible.name: board.name
        }
        Field {
            id: nameField
            visible: win.renaming
            anchors.centerIn: titleBar
            width: 280; height: 28
            name: qsTr("Board name")
            onAccepted: { board.rename(text); win.renaming = false; canvas.forceActiveFocus() }
            Keys.onEscapePressed: { win.renaming = false; canvas.forceActiveFocus() }
            input.onActiveFocusChanged: if (!input.activeFocus && win.renaming) { board.rename(text); win.renaming = false }
        }

        // ---- tools, shape detection, zoom, undo, Present, Export ------------------------------
        Rectangle {
            id: toolbar
            anchors.top: titleBar.bottom
            width: parent.width; height: 50
            color: win.t.cBg
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Tokens.line }
            Row {
                x: 12; anchors.verticalCenter: parent.verticalCenter
                spacing: 2
                Repeater {
                    model: Icons.tools
                    delegate: Row {
                        id: toolSlot
                        required property var modelData
                        spacing: 2
                        Rectangle {
                            visible: !!toolSlot.modelData.sep
                            anchors.verticalCenter: parent.verticalCenter
                            width: 13; height: 22; color: "transparent"
                            Rectangle { anchors.centerIn: parent; width: 1; height: 22; color: Tokens.line }
                        }
                        ToolButton {
                            id: toolBtn
                            icon: toolSlot.modelData.path
                            tip: qsTranslate("Whiteboard", toolSlot.modelData.name)
                            key: toolSlot.modelData.key
                            Component.onCompleted: if (toolSlot.modelData.id === "mermaid") win.mermaidButton = toolBtn
                            checked: toolSlot.modelData.id === "mermaid" ? mermaidMenu.visible || mermaidSheet.visible || mermaidFiles.visible
                                   : toolSlot.modelData.id === "picture" ? picker.visible
                                   : (toolSlot.modelData.id === "frame" ? canvas.tool === "frame" || win.framesOpen : canvas.tool === toolSlot.modelData.id)
                            onClicked: win.pickTool(toolSlot.modelData.id)
                        }
                    }
                }
                Rectangle { width: 13; height: 22; color: "transparent"; anchors.verticalCenter: parent.verticalCenter
                    Rectangle { anchors.centerIn: parent; width: 1; height: 22; color: Tokens.line } }
                // Detect shapes, with its On pill
                Item {
                    id: detectButton
                    anchors.verticalCenter: parent.verticalCenter
                    width: detectRow.implicitWidth + 18; height: 30
                    Rectangle {
                        anchors.fill: parent
                        radius: Tokens.btnRadius
                        color: canvas.detectShapes ? Tokens.toolOnBg : (detectMouse.containsMouse ? Tokens.hover : "transparent")
                        border.width: 1
                        border.color: Tokens.mono ? Tokens.text : (canvas.detectShapes ? "transparent" : Tokens.line)
                    }
                    Row {
                        id: detectRow
                        anchors.centerIn: parent
                        spacing: 7
                        PathIcon {
                            anchors.verticalCenter: parent.verticalCenter
                            size: 16; lineWidth: 2
                            path: Icons.icons.detect
                            color: canvas.detectShapes ? Tokens.toolOnFg : Tokens.text
                        }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("Detect shapes")
                            color: canvas.detectShapes ? Tokens.toolOnFg : Tokens.text
                            font.family: win.t.font; font.pixelSize: Theme.fs(12.5)
                        }
                        Rectangle {
                            anchors.verticalCenter: parent.verticalCenter
                            width: pillText.implicitWidth + 12; height: 18
                            radius: Tokens.square ? 0 : 9
                            color: canvas.detectShapes ? (Tokens.mono ? Tokens.toolOnFg : Tokens.hi) : Tokens.line
                            Text {
                                id: pillText
                                anchors.centerIn: parent
                                text: canvas.detectShapes ? qsTr("On") : qsTr("Off")
                                color: canvas.detectShapes ? (Tokens.mono ? Tokens.toolOnBg : "#FFFFFF") : Tokens.text
                                font.family: win.t.font; font.pixelSize: Theme.fs(11); font.weight: Font.DemiBold
                            }
                        }
                    }
                    MouseArea {
                        id: detectMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: win.detectOpen = !win.detectOpen
                    }
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Detect shapes")
                    Accessible.checkable: true
                    Accessible.checked: canvas.detectShapes
                }
            }
            Row {
                anchors.right: parent.right; anchors.rightMargin: 12
                anchors.verticalCenter: parent.verticalCenter
                spacing: 2
                Item {
                    anchors.verticalCenter: parent.verticalCenter
                    width: zoomText.implicitWidth + 20; height: 30
                    Rectangle { anchors.fill: parent; radius: Tokens.btnRadius; color: zoomMouse.containsMouse ? Tokens.hover : "transparent" }
                    Text {
                        id: zoomText
                        anchors.centerIn: parent
                        text: canvas.zoomPercent + "%"
                        color: Tokens.text; font.family: win.t.font; font.pixelSize: Theme.fs(12.5); font.features: { "tnum": 1 }
                    }
                    MouseArea {
                        id: zoomMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: menu.openAt(parent.mapToItem(frame, 0, 0).x - 120, toolbar.y + toolbar.height, win.forHere([
                            { id: "zoomIn", label: qsTr("Zoom In"), shortcut: "Ctrl++" },
                            { id: "zoomOut", label: qsTr("Zoom Out"), shortcut: "Ctrl+−" },
                            { id: "zoom100", label: qsTr("Actual Size"), shortcut: "Ctrl+0" },
                            { id: "everything", label: qsTr("Show Everything"), shortcut: "Shift+1" }]), false)
                    }
                    Accessible.role: Accessible.ButtonMenu
                    Accessible.name: qsTr("Zoom %1%").arg(canvas.zoomPercent)
                }
                ToolButton { width: 32; height: 30; iconSize: 16; icon: Icons.icons.undo; tip: qsTr("Undo"); key: "Ctrl+Z"; enabled: board.canUndo; onClicked: canvas.undo() }
                ToolButton { width: 32; height: 30; iconSize: 16; icon: Icons.icons.redo; tip: qsTr("Redo"); key: "Ctrl+Shift+Z"; enabled: board.canRedo; onClicked: canvas.redo() }
                Item { width: 6; height: 1 }
                PushButton {
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("▶  Present")
                    padding: 12
                    onClicked: win.present()
                }
                Item { width: 6; height: 1 }
                PushButton {
                    anchors.verticalCenter: parent.verticalCenter
                    primary: true
                    text: qsTr("Export")
                    padding: 16
                    onClicked: win.run("export")
                }
            }
        }

        // ---- the board ---------------------------------------------------------------------
        Item {
            id: boardArea
            anchors.top: toolbar.bottom
            anchors.bottom: parent.bottom
            anchors.bottomMargin: win.radius / 2
            width: parent.width
            clip: true

            BoardCanvas {
                id: canvas
                width: parent.width - (win.editorOpen && win.editorPlace === "side" ? win.editorSide : 0)
                height: parent.height - (win.editorOpen && win.editorPlace === "below" ? win.editorBelow : 0)
                board: WhiteboardApp.board
                focus: true
                darkPaper: Tokens.dark
                accent: Tokens.hi
                squareHandles: Tokens.square
                normalFont: win.t.font
                handFont: WhiteboardApp.handFont
                onToolDone: tool = "select"
                onShapeDetected: (name, x, y) => {
                    win.detected = name
                    win.detectedAt = Qt.point(x, y)
                    detectedTimer.restart()
                }
                onContextMenuRequested: (x, y, onSelection) => menu.openAt(x + boardArea.x, y + boardArea.y, win.forHere(win.contextEntries(onSelection)), false)
                onMessage: (text) => win.toast(text, "")
                onToolChanged: if (tool !== "select") win.detectOpen = false
                onMermaidMenuRequested: win.openMermaidMenu()
                onDiagramEditRequested: (id) => win.openEditor(id)
                onDiagramPasted: (id) => { win.pastedDiagram = id; pastedTimer.restart() }
                // With the editor open, choosing another diagram puts its text in the editor
                onSelectionChanged: if (win.editorOpen && diagramId !== 0 && diagramId !== mermaid.diagramId) mermaid.open(diagramId)
            }

            // Dropped files: pictures go on the board; a board opens
            DropArea {
                anchors.fill: parent
                keys: ["text/uri-list"]
                onDropped: (drop) => {
                    let x = drop.x, y = drop.y
                    for (const u of drop.urls) {
                        const s = u.toString()
                        if (s.toLowerCase().endsWith(".fxboard")) { WhiteboardApp.openBoard(s); continue }
                        if (mermaid.isMermaidFile(s)) { mermaid.openFile(s, x, y); x += 40; y += 40; continue }
                        if (WhiteboardApp.pictureHasBoard(s)) { win.askAboutPicture(s, x, y); continue }
                        canvas.addPictureFile(s, x, y)
                        x += 24; y += 24
                    }
                    drop.accept()
                }
            }

            TextEditor { id: textEditor; canvas: canvas }

            // A shape just tidied: what it became, and how to get the drawing back
            BoardChip {
                visible: win.detected !== ""
                x: Math.min(win.detectedAt.x, boardArea.width - width - 12)
                y: Math.min(win.detectedAt.y, boardArea.height - height - 12)
                text: win.detected
                sub: qsTr("Ctrl+Z keeps your drawing")
            }
            // While dragging: sizes, turns, where an arrow joins
            BoardChip {
                visible: canvas.hint !== ""
                x: Math.min(canvas.hintAt.x, boardArea.width - width - 12)
                y: Math.min(canvas.hintAt.y, boardArea.height - height - 12)
                text: canvas.hint
            }

            // The bar over a selected picture
            PictureBar {
                canvas: canvas
                visible: canvas.selectionType === "picture" && canvas.selectionCount === 1 && !canvas.selectionLocked && canvas.editingId === 0
                x: Math.max(8, Math.min(canvas.selectionBox.x, boardArea.width - width - 8))
                y: canvas.selectionBox.y - height - 14 > 8 ? canvas.selectionBox.y - height - 14 : canvas.selectionBox.y + canvas.selectionBox.height + 14
            }

            PenCard {
                canvas: canvas
                visible: (canvas.tool === "pen" || canvas.tool === "highlighter") && canvas.selectionCount === 0
                x: 12; y: 8
            }
            StylePanel {
                id: stylePanel
                canvas: canvas
                visible: canvas.editingId === 0 && !win.sheetOpen && !canvas.diagramWhole
                         && ((canvas.selectionCount > 0 && canvas.selectionType !== "picture" && canvas.selectionType !== "frame")
                             || (canvas.selectionCount === 0 && toolType !== ""))
                x: canvas.width - width - 14; y: 12
            }
            DetectCard {
                canvas: canvas
                visible: win.detectOpen
                x: Math.round((canvas.width - width) / 2); y: 8
            }
            FramesPanel {
                canvas: canvas
                board: WhiteboardApp.board
                visible: (canvas.tool === "frame" || win.framesOpen) && canvas.tool !== "library"
                x: 12; y: 12
                height: boardArea.height - 24 - 52
                onPresent: win.present()
            }
            ShapesPanel {
                id: shapes
                canvas: canvas
                board: boardArea
                visible: canvas.tool === "library"
                x: 12; y: 12
                height: boardArea.height - 24 - 52
            }
            // The shape from the library, where it would land
            Item {
                visible: shapes.dragging !== "" && shapes.dropAt.x > shapes.x + shapes.width
                x: shapes.dropAt.x - 60; y: shapes.dropAt.y - 50
                width: 120; height: 100
                Rectangle {
                    anchors.fill: parent
                    color: "transparent"
                    border.width: 1.5; border.color: Tokens.hi
                    radius: 2
                }
                BoardThumb {
                    anchors.fill: parent
                    paper: false
                    padding: 8
                    symbol: shapes.dragging
                    opacity: 0.55
                    ink: Tokens.dark ? "#E2E8F0" : "#1E293B"
                }
                BoardChip {
                    y: parent.height + 8
                    text: shapes.draggingName
                    sub: qsTr("let go to add it")
                }
            }

            // Zoom: −, how much, +, Show everything
            Item {
                anchors.right: canvas.right; anchors.rightMargin: 16
                anchors.bottom: canvas.bottom; anchors.bottomMargin: 14
                width: zoomRow.implicitWidth + 6; height: 32
                Rectangle {
                    visible: Tokens.hardShadow
                    x: 2; y: 2; width: parent.width; height: parent.height
                    color: "#000000"; opacity: Tokens.mono ? 1 : 0.3
                }
                Rectangle {
                    anchors.fill: parent
                    radius: Tokens.radius
                    color: Tokens.card
                    border.width: 1; border.color: Tokens.cardBorder
                }
                Row {
                    id: zoomRow
                    x: 3; anchors.verticalCenter: parent.verticalCenter
                    spacing: 2
                    ToolButton { width: 28; height: 26; iconSize: 14; icon: "M5 12h14"; tip: qsTr("Zoom out"); onClicked: canvas.zoomOut() }
                    Text {
                        width: 44; anchors.verticalCenter: parent.verticalCenter
                        horizontalAlignment: Text.AlignHCenter
                        text: canvas.zoomPercent + "%"
                        color: Tokens.text; font.family: win.t.font; font.pixelSize: Theme.fs(12); font.features: { "tnum": 1 }
                    }
                    ToolButton { width: 28; height: 26; iconSize: 14; icon: Icons.icons.plus; tip: qsTr("Zoom in"); onClicked: canvas.zoomIn() }
                    Rectangle { width: 1; height: 18; anchors.verticalCenter: parent.verticalCenter; color: Tokens.line }
                    Item {
                        width: everyText.implicitWidth + 20; height: 26
                        Rectangle { anchors.fill: parent; radius: Tokens.btnRadius; color: everyMouse.containsMouse ? Tokens.hover : "transparent" }
                        Text {
                            id: everyText
                            anchors.centerIn: parent
                            text: qsTr("Show everything")
                            color: Tokens.text; font.family: win.t.font; font.pixelSize: Theme.fs(12)
                        }
                        MouseArea { id: everyMouse; anchors.fill: parent; hoverEnabled: true; onClicked: canvas.showEverything() }
                        Accessible.role: Accessible.Button
                        Accessible.name: everyText.text
                    }
                }
            }

            // Things to know: saved where, couldn't open…
            BoardChip {
                visible: win.toastText !== ""
                anchors.horizontalCenter: canvas.horizontalCenter
                anchors.bottom: canvas.bottom; anchors.bottomMargin: 60
                height: 30
                text: win.toastText
                action: win.toastPath !== "" ? Tokens.showInFiles : ""
                onActionClicked: WhiteboardApp.showInFiles(win.toastPath)
            }

            // A Mermaid diagram's toolbar, over its block
            DiagramBar {
                id: diagramBar
                objectName: "diagramBar"
                canvas: canvas
                visible: canvas.diagramWhole && canvas.editingId === 0 && !win.sheetOpen && canvas.diagramBox.width > 0
                x: Math.max(8, Math.min(canvas.diagramBox.x + canvas.diagramBox.width + 14 - width, canvas.width - width - 8))
                // Above the block's name tab; else below the block; else at the top of the board
                y: canvas.diagramBox.y - height - 46 > 8 ? canvas.diagramBox.y - height - 46
                 : canvas.diagramBox.y + canvas.diagramBox.height + 24 + height < canvas.height - 60 ? canvas.diagramBox.y + canvas.diagramBox.height + 24
                 : 8
                onEditRequested: (id) => win.openEditor(id)
            }
            // Mermaid text pasted with Ctrl+V: a diagram, unless words were wanted
            BoardChip {
                objectName: "pastedChip"
                visible: win.pastedDiagram !== 0 && canvas.diagramId === win.pastedDiagram
                x: Math.max(8, Math.min(canvas.diagramBox.x - 14, canvas.width - width - 8))
                y: Math.min(canvas.diagramBox.y + canvas.diagramBox.height + 26, canvas.height - height - 60)
                text: qsTr("Pasted as a Mermaid diagram")
                action: qsTr("Paste as text instead")
                onActionClicked: { canvas.pasteAsTextInstead(); win.pastedDiagram = 0 }
            }

            // The Mermaid editor, docked beside or below the board
            MermaidPanel {
                id: editorPanel
                objectName: "mermaidPanel"
                visible: win.editorOpen
                editor: mermaid
                place: win.editorPlace
                x: place === "side" ? canvas.width : 0
                y: place === "side" ? 0 : canvas.height
                width: place === "side" ? win.editorSide : boardArea.width
                height: place === "side" ? boardArea.height : win.editorBelow
                onCloseRequested: win.closeEditor()
                onLeaveRequested: canvas.forceActiveFocus()
                onPlacePicked: (p) => WhiteboardApp.set("mermaidPlace", p)
            }
            // Drag to resize it
            Item {
                visible: win.editorOpen
                readonly property bool side: win.editorPlace === "side"
                x: side ? canvas.width - 6 : 0
                y: side ? 0 : canvas.height - 6
                width: side ? 12 : boardArea.width
                height: side ? boardArea.height : 12
                z: 3
                Rectangle {
                    anchors.centerIn: parent
                    width: parent.side ? 6 : 40; height: parent.side ? 40 : 6
                    radius: 3
                    color: Tokens.mono ? Tokens.ink : Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.3)
                }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: parent.side ? Qt.SplitHCursor : Qt.SplitVCursor
                    onPositionChanged: (m) => {
                        if (!pressed) return
                        const p = mapToItem(boardArea, m.x, m.y)
                        if (parent.side) win.editorSide = Math.max(300, Math.min(boardArea.width - 320, boardArea.width - p.x))
                        else win.editorBelow = Math.max(140, Math.min(boardArea.height - 160, boardArea.height - p.y))
                    }
                    onReleased: WhiteboardApp.set(parent.side ? "mermaidSide" : "mermaidBelow", Math.round(parent.side ? win.editorSide : win.editorBelow))
                }
                Accessible.role: Accessible.Separator
                Accessible.name: qsTr("Drag to resize the editor")
            }

            MermaidMenu {
                id: mermaidMenu
                objectName: "mermaidMenu"
                anchors.fill: parent
                onChosen: (id) => win.mermaidChosen(id)
                onClosed: canvas.forceActiveFocus()
            }
            MermaidSheet {
                id: mermaidSheet
                objectName: "mermaidSheet"
                anchors.fill: parent
                editor: mermaid
                canvas: canvas
                onClosed: canvas.forceActiveFocus()
                onAdded: (id) => win.openEditor(id)
                onOpenFileRequested: mermaidFiles.open()
            }
            MermaidFileSheet {
                id: mermaidFiles
                anchors.fill: parent
                editor: mermaid
                onClosed: canvas.forceActiveFocus()
            }

            NewBoardSheet { id: newSheet; anchors.fill: parent; onClosed: canvas.forceActiveFocus(); onOpenBoardsRequested: openSheet.open() }
            OpenSheet { id: openSheet; anchors.fill: parent; onClosed: canvas.forceActiveFocus() }
            ExportSheet { id: exportSheet; anchors.fill: parent; canvas: canvas; onClosed: canvas.forceActiveFocus() }
            // Print (Ctrl+P): Ferrix's one print sheet; frames one to a page, fitted to the paper
            PrintOverlay {
                id: printOverlay
                anchors.fill: parent
                onWantDocument: (o, forPrint) => printOverlay.deliver(WhiteboardApp.printPdf(o), forPrint)
                onDone: (r) => {
                    if (r.printed) win.toast(qsTr("Sent to %1").arg(r.printerLabel || r.printer), "")
                    else if (r.saved) win.toast(qsTr("Saved as “%1”").arg(r.saved), r.saved)
                    canvas.forceActiveFocus()
                }
            }
            PicturePicker { id: picker; anchors.fill: parent; canvas: canvas; onClosed: canvas.forceActiveFocus() }
        }

        // A dropped picture that carries a board: open the board, or just add the picture?
        ConfirmDialog { id: question; onClosed: canvas.forceActiveFocus() }

        ContextMenu {
            id: menu
            onChosen: (id) => win.run(id)
            onClosed: if (!win.renaming) canvas.forceActiveFocus()
        }
    }

    // Presenting: its own full-screen window
    Loader {
        id: presenter
        active: false
        sourceComponent: PresentWindow {
            board: WhiteboardApp.board
            visible: true
            onEnded: { presenter.active = false; win.requestActivate(); canvas.forceActiveFocus() }
        }
    }
}
