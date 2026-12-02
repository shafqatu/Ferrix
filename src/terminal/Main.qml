import QtQuick
import QtQuick.Window
import Ferrix.Ui
import Ferrix.App
import Ferrix.Terminal
import "Looks.js" as Looks

// Ferrix Terminal: the Ferrix title bar (with a button for a new tab), and
// the terminal page in the terminal's own colours and type, floating on the
// theme's backdrop as a panel (as USB Maker draws its window), with tabs at
// its top once there is more than one. Wayfire adds the theme's outline,
// shadow and resize margin.
Window {
    id: win
    property string startDirectory: ""
    property var startCommand: []
    width: 860; height: 540
    minimumWidth: 360; minimumHeight: 220
    visible: true
    color: "transparent"
    flags: Qt.Window | Qt.FramelessWindowHint
    title: (current && current.title) ? current.title : qsTr("Terminal")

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
    readonly property var look: Looks.look(Theme.name, Theme.level, Qt.lighter(t.accent, 1.45).toString(), Theme.night)
    readonly property bool maximized: visibility === Window.Maximized || visibility === Window.FullScreen
    readonly property real radius: maximized ? 0 : t.appRadius
    readonly property color pageColor: Qt.rgba(Qt.color(look.bg).r, Qt.color(look.bg).g, Qt.color(look.bg).b, look.alpha)
    property bool closing: false

    // ---- tabs ------------------------------------------------------------------
    ListModel { id: tabs }
    property int currentIndex: 0
    property int nextId: 1
    readonly property var current: views.count > 0 ? views.itemAt(currentIndex) : null

    function newTab(directory, command) {
        // (the command as JSON: a ListModel can't hold a list of strings)
        tabs.append({ uid: nextId++, dir: directory || "", cmd: JSON.stringify(command || []) })
        currentIndex = tabs.count - 1
    }
    function indexOfUid(uid) {
        for (let i = 0; i < tabs.count; ++i) if (tabs.get(i).uid === uid) return i
        return -1
    }
    function removeTab(i) {
        if (i < 0 || i >= tabs.count) return
        const wasCurrent = i === currentIndex
        tabs.remove(i)
        if (tabs.count === 0) { closing = true; win.close(); return }
        if (i < currentIndex || currentIndex >= tabs.count) currentIndex = Math.max(0, currentIndex - 1)
        if (wasCurrent) Qt.callLater(focusCurrent)
    }
    // Ask first when a program (not just the shell) would be stopped
    function closeTab(i) {
        const v = views.itemAt(i)
        if (v && v.busy()) {
            confirm.ask(qsTr("Close this tab?"),
                        qsTr("“%1” is still running in it and will be stopped.").arg(v.foregroundName()),
                        qsTr("Close Tab"), () => removeTab(i))
            return
        }
        removeTab(i)
    }
    function focusCurrent() { if (current) current.forceActiveFocus() }
    function switchTab(step) {
        if (tabs.count < 2) return
        currentIndex = (currentIndex + step + tabs.count) % tabs.count
        focusCurrent()
    }
    function moveTab(step) {
        const to = currentIndex + step
        if (to < 0 || to >= tabs.count) return
        tabs.move(currentIndex, to, 1)
        currentIndex = to
    }
    function busyNames() {
        const names = []
        for (let i = 0; i < views.count; ++i) {
            const v = views.itemAt(i)
            if (v && v.busy()) names.push(v.foregroundName())
        }
        return names
    }
    onClosing: (close) => {
        if (closing) return
        const names = busyNames()
        if (names.length) {
            close.accepted = false
            confirm.ask(qsTr("Close this window?"),
                        names.length === 1 ? qsTr("“%1” is still running and will be stopped.").arg(names[0])
                                           : qsTr("%1 programs are still running and will be stopped.").arg(names.length),
                        qsTr("Close Window"), () => { closing = true; win.close() })
        }
    }
    Component.onCompleted: newTab(startDirectory, startCommand)

    function zoomBy(step) { TerminalApp.zoom = Math.max(50, Math.min(300, TerminalApp.zoom + step)) }

    // ---- menu --------------------------------------------------------------------
    function openMenu(x, y) {
        const v = current
        menu.openAt(x, y, [
            { id: "copy", label: qsTr("Copy"), shortcut: "Ctrl+Shift+C", enabled: !!v && v.hasSelection },
            { id: "paste", label: qsTr("Paste"), shortcut: "Ctrl+Shift+V" },
            { id: "selectAll", label: qsTr("Select All"), shortcut: "Ctrl+Shift+A" },
            { separator: true },
            { id: "newTab", label: qsTr("New Tab"), shortcut: "Ctrl+Shift+T" },
            { id: "newWindow", label: qsTr("New Window"), shortcut: "Ctrl+Shift+N" },
            { separator: true },
            { id: "zoomIn", label: qsTr("Zoom In"), shortcut: "Ctrl++" },
            { id: "zoomOut", label: qsTr("Zoom Out"), shortcut: "Ctrl+−" },
            { id: "zoomReset", label: qsTr("Actual Size"), shortcut: "Ctrl+0" },
            { separator: true },
            { id: "clear", label: qsTr("Clear Scrollback"), shortcut: "Ctrl+Shift+K" },
            { id: "closeTab", label: qsTr("Close Tab"), shortcut: "Ctrl+Shift+W" } ])
    }
    function run(id) {
        const v = current
        switch (id) {
        case "copy": if (v) v.copy(); break
        case "paste": if (v) v.paste(); break
        case "selectAll": if (v) v.selectAll(); break
        case "newTab": newTab(v ? v.workingDirectory : ""); break
        case "newWindow": TerminalApp.newWindow(v ? v.workingDirectory : ""); break
        case "zoomIn": zoomBy(10); break
        case "zoomOut": zoomBy(-10); break
        case "zoomReset": TerminalApp.zoom = 100; break
        case "clear": if (v) v.clearScrollback(); break
        case "closeTab": closeTab(currentIndex); break
        case "closeWindow": win.close(); break
        }
    }

    component Key: Shortcut { enabled: !confirm.visible }
    Key { sequence: "Ctrl+Shift+C"; onActivated: win.run("copy") }
    Key { sequence: "Ctrl+Shift+V"; onActivated: win.run("paste") }
    Key { sequence: "Ctrl+Shift+A"; onActivated: win.run("selectAll") }
    Key { sequence: "Ctrl+Shift+T"; onActivated: win.run("newTab") }
    Key { sequence: "Ctrl+Shift+N"; onActivated: win.run("newWindow") }
    Key { sequence: "Ctrl+Shift+W"; onActivated: win.run("closeTab") }
    Key { sequence: "Ctrl+Shift+Q"; onActivated: win.run("closeWindow") }
    Key { sequence: "Ctrl+Shift+K"; onActivated: win.run("clear") }
    Key { sequences: ["Ctrl+PgDown"]; onActivated: win.switchTab(1) }
    Key { sequences: ["Ctrl+PgUp"]; onActivated: win.switchTab(-1) }
    Key { sequence: "Ctrl+Shift+PgDown"; onActivated: win.moveTab(1) }
    Key { sequence: "Ctrl+Shift+PgUp"; onActivated: win.moveTab(-1) }
    Key { sequences: ["Ctrl+=", "Ctrl++", "Ctrl+Shift+="]; onActivated: win.run("zoomIn") }
    Key { sequence: "Ctrl+-"; onActivated: win.run("zoomOut") }
    Key { sequence: "Ctrl+0"; onActivated: win.run("zoomReset") }

    // ---- window --------------------------------------------------------------------
    Item {
        id: frame
        anchors.fill: parent
        readonly property real gap: win.t.panelGap

        WindowBackdrop { anchors.fill: parent; radius: win.radius }

        TitleBar {
            id: titleBar
            width: parent.width
            title: win.title
            clear: true
            active: win.active
            maximized: win.maximized
            radius: win.radius
            onCloseClicked: win.close()
            onMinimizeClicked: WindowControl.minimize(win)
            onMaximizeClicked: WindowControl.toggleMaximize(win)
            onDragStarted: WindowControl.startMove(win)

            // New tab
            Rectangle {
                id: plus
                readonly property color ink: win.t.titleClear ? win.t.winText : win.t.toolText
                anchors.verticalCenter: parent.verticalCenter
                width: 26; height: 26
                radius: win.t.appRadius > 0 ? 6 : 0
                color: plusMouse.containsMouse ? Qt.rgba(Qt.color(ink).r, Qt.color(ink).g, Qt.color(ink).b, 0.14) : "transparent"
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("New Tab")
                PathIcon { anchors.centerIn: parent; size: 16; lineWidth: 2.2; path: "M12 5v14 M5 12h14"; color: plus.ink }
                MouseArea { id: plusMouse; anchors.fill: parent; hoverEnabled: true; onClicked: win.run("newTab") }
            }
        }

        // The terminal's panel: the page in its own colour, edge to edge
        Panel {
            id: sheet
            x: frame.gap; y: titleBar.height + (win.t.titleClear ? 0 : frame.gap)
            width: parent.width - 2 * frame.gap; height: parent.height - y - frame.gap

            Rectangle {
                anchors.fill: parent
                radius: Math.max(0, win.t.panelRadius - 1)
                color: win.pageColor
            }

            TabStrip {
                id: strip
                width: parent.width
                visible: tabs.count > 1
                height: visible ? 36 : 0
                model: tabs
                views: views
                currentIndex: win.currentIndex
                pageColor: win.look.bg
                pageText: win.look.fg
                onSelected: (i) => { win.currentIndex = i; win.focusCurrent() }
                onCloseRequested: (i) => win.closeTab(i)
            }

            // The terminals; only the current one shows
            Item {
                id: page
                anchors.top: strip.bottom
                anchors.bottom: parent.bottom
                width: parent.width

                // Right click (programs that use the mouse get it themselves)
                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.RightButton
                    onPressed: (e) => {
                        win.focusCurrent()
                        const p = mapToItem(frame, e.x, e.y)
                        win.openMenu(p.x, p.y)
                    }
                }

                Repeater {
                    id: views
                    model: tabs
                    delegate: TerminalView {
                        id: view
                        required property int index
                        required property int uid
                        required property string dir
                        required property string cmd
                        anchors.fill: parent
                        anchors.rightMargin: 10   // room for the scroll bar
                        visible: index === win.currentIndex
                        focus: visible
                        fillBackground: false
                        monochrome: Theme.name === "Mono"
                        background: win.look.bg
                        foreground: win.look.fg
                        palette: win.look.palette
                        cursorColor: win.look.cursor
                        cursorText: win.look.cursorText
                        cursorShape: win.look.cursorShape
                        selectionColor: win.look.selection
                        selectionText: win.look.selectionText !== "" ? win.look.selectionText : "transparent"   // transparent: keep the text's colours
                        fontFamily: win.t.monoFont
                        fontSize: Math.round(win.look.size * TerminalApp.zoom / 100 * Theme.textScale)
                        lineHeight: win.look.lineHeight
                        padding: 12
                        Component.onCompleted: {
                            if (!start(dir, JSON.parse(cmd))) Qt.callLater(() => win.removeTab(win.indexOfUid(uid)))
                            else if (visible) Qt.callLater(win.focusCurrent)
                        }
                        onFinished: win.removeTab(win.indexOfUid(uid))
                        onBell: bellFlash.restart()
                    }
                }

                // Scroll position, when there is history to scroll
                Item {
                    id: scrollTrack
                    readonly property var v: win.current
                    readonly property int total: v ? v.scrollback + v.rows : 1
                    visible: !!v && v.scrollback > 0
                    anchors.right: parent.right; anchors.rightMargin: 2
                    anchors.top: parent.top; anchors.topMargin: 4
                    anchors.bottom: parent.bottom; anchors.bottomMargin: 4
                    width: 8
                    Rectangle {
                        readonly property real len: Math.max(24, scrollTrack.height * (scrollTrack.v ? scrollTrack.v.rows : 1) / scrollTrack.total)
                        readonly property real travel: scrollTrack.height - len
                        width: parent.width
                        height: len
                        y: scrollTrack.v && scrollTrack.v.scrollback > 0 ? travel * (1 - scrollTrack.v.scrollOffset / scrollTrack.v.scrollback) : travel
                        radius: win.t.appRadius > 0 ? width / 2 : 0
                        color: win.look.fg
                        opacity: dragArea.pressed || dragArea.containsMouse ? 0.55 : 0.25
                    }
                    MouseArea {
                        id: dragArea
                        anchors.fill: parent
                        hoverEnabled: true
                        function scrollTo(y) {
                            const v = scrollTrack.v
                            if (!v) return
                            const frac = Math.max(0, Math.min(1, y / height))
                            v.scrollOffset = Math.round((1 - frac) * v.scrollback)
                        }
                        onPressed: (e) => scrollTo(e.y)
                        onPositionChanged: (e) => { if (pressed) scrollTo(e.y) }
                    }
                }

                // A soft flash for the bell
                Rectangle {
                    id: bellLayer
                    anchors.fill: parent
                    radius: Math.max(0, win.t.panelRadius - 1)
                    color: win.look.fg
                    opacity: 0
                    SequentialAnimation on opacity {
                        id: bellFlash
                        running: false
                        NumberAnimation { to: 0.08; duration: 60 }
                        NumberAnimation { to: 0; duration: 160 }
                    }
                }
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

        ContextMenu { id: menu; menuWidth: 250; onChosen: (id) => win.run(id); onClosed: win.focusCurrent() }
        ConfirmDialog { id: confirm; onClosed: win.focusCurrent() }
    }
}
