import QtQuick
import QtQuick.Window
import Ferrix.Ui
import Ferrix.App
import Ferrix.InstallFerrix

// Install Ferrix: the steps down the side (Before you start, Where, Secure
// Boot, Installing, Done, and Repair), the step itself beside them, as the
// design board "Installer" draws it. The window as USB Maker draws it: the
// theme's backdrop with the sidebar and the page floating on it as panels.
// Wayfire adds the theme's outline, shadow and resize margin around it.
Window {
    id: win
    width: 1068; height: 742
    minimumWidth: 960; minimumHeight: 680
    visible: true
    color: "transparent"
    flags: Qt.Window | Qt.FramelessWindowHint
    title: qsTr("Install Ferrix")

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

    // ---- where we are ----------------------------------------------------------
    property string step: "before"         // before, where, secureboot, installing, done, repair, copy, smaller
    property string mode: "erase"          // erase: the whole disk; beside: beside Windows
    property string diskPath: ""
    property real ferrixBytes: 0
    readonly property int stepNumber: ({ before: 1, where: 2, secureboot: 3, installing: 4, done: 5, repair: 0, copy: 0, smaller: 0 })[step] ?? 1
    // The disks Ferrix could go on (not the stick, big enough), the chosen one, the stick
    readonly property var candidates: (Setup.disks || []).filter(d => !d.isBootDisk && d.canInstall)
    readonly property var disk: {
        for (const d of (Setup.disks || [])) if (d.path === diskPath) return d
        return null
    }
    readonly property var stick: {
        for (const d of (Setup.disks || [])) if (d.isBootDisk && d.removable) return d
        for (const d of (Setup.disks || [])) if (d.isBootDisk) return d
        return null
    }
    // How much Ferrix gets beside Windows by default: half of what Windows can spare
    function defaultShare(d) {
        if (!d || !d.besideMaxBytes) return 0
        const min = d.minBytes || 40e9
        return Math.max(min, Math.min(d.besideMaxBytes, Math.round(d.size / 2 / 1e9) * 1e9 - 6e9))
    }
    function choose(path) {
        diskPath = path
        if (!disk || !disk.canInstallBeside) mode = "erase"
        ferrixBytes = defaultShare(disk)
    }
    onCandidatesChanged: if ((!disk || !disk.canInstall) && candidates.length > 0) choose(candidates[0].path)

    function canGoTo(s) {
        if (Setup.running || Setup.finished) return s === step
        const order = { before: 1, where: 2, secureboot: 3 }
        if (s === "repair") return true
        if (s === "copy" || s === "smaller") return step === "repair" || step === s
        if (step === "repair" || step === "copy" || step === "smaller") return s === "before"
        return order[s] !== undefined && order[s] <= stepNumber
    }
    function go(s) { if (canGoTo(s) || s === step) step = s }
    function startInstall() {
        if (!disk || Setup.facts.sealed === false) return
        step = "installing"
        // Beside Windows, Ferrix's own 1 GB start-up part comes on top when Windows' is too small
        const bootPart = disk.windows && disk.windows.espFree < 300e6 ? 1e9 : 0
        Setup.install(disk.path, mode, mode === "beside" ? ferrixBytes + bootPart : 0)
    }
    function startRepair(path) {
        diskPath = path
        step = "installing"
        Setup.repair(path)
    }

    Component.onCompleted: {
        // --step for pictures; a suffix (-sboff, -trusted, -nosb) picks a Secure Boot case
        const s = Setup.startStep.replace(/-(sboff|trusted|nosb|beta)$/, "")
        if (s === "whole" || s === "where") { step = "where"; mode = "erase" }
        else if (s === "beside") { step = "where"; mode = "beside" }
        else if (s === "copy" || s === "copying" || s === "copied") step = "copy"
        else if (s === "smaller") { step = "smaller"; if (Setup.demo) Setup.filesRoom("", "") }
        else if (["before", "secureboot", "installing", "done", "repair"].indexOf(s) >= 0) step = s
    }
    Connections {
        target: Setup
        function onRunChanged() {
            if (Setup.finished && !Setup.running && win.step === "installing" && !Setup.demo) win.step = "done"
            // Closed while installing: back once it's done
            if (!Setup.running && !win.visible && Setup.runKind !== "") win.show()
        }
    }
    // Installing goes on when the window closes: it hides until the end
    onClosing: (close) => {
        if (Setup.running) {
            close.accepted = false
            win.hide()
        }
    }

    Shortcut { sequence: "Ctrl+W"; onActivated: win.close() }

    // ---- window ----------------------------------------------------------------
    Item {
        id: frame
        anchors.fill: parent

        WindowBackdrop { anchors.fill: parent; radius: win.radius }
        readonly property real gap: win.t.panelGap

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
        }
        readonly property real topY: titleBar.height + (win.t.titleClear ? 0 : gap)

        Panel {
            id: sidePanel
            kind: "side"
            x: frame.gap; y: frame.topY
            width: 236; height: parent.height - frame.topY - frame.gap
            Sidebar { anchors.fill: parent; host: win }
        }

        Panel {
            id: pagePanel
            x: sidePanel.x + sidePanel.width + frame.gap; y: frame.topY
            width: parent.width - x - frame.gap; height: parent.height - frame.topY - frame.gap
            Loader {
                id: page
                x: 24; y: 20
                width: parent.width - 48; height: parent.height - 36
                source: ({ before: "BeforePage.qml", where: "WherePage.qml", secureboot: "SecureBootPage.qml",
                           installing: "InstallingPage.qml", done: "DonePage.qml", repair: "RepairPage.qml",
                           copy: "CopyPage.qml", smaller: "ShrinkPage.qml" })[win.step] ?? "BeforePage.qml"
                onLoaded: item.host = win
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
    }

}
