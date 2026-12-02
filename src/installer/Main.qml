import QtQuick
import QtQuick.Window
import Ferrix.Ui
import Ferrix.App
import Ferrix.Installer

// The window a software package opens in: the package (the app beside
// Applications), the question, the progress, and the note when it's done.
// It is as tall as its step; the theme follows the desktop's. The window as
// USB Maker draws it: the theme's backdrop with the step floating on it as a
// panel.
Window {
    id: win
    readonly property var info: Installer.info
    readonly property string appName: info.name || qsTr("Software package")
    readonly property string step: Installer.state
    // As tall as the step it shows, and not resizable
    readonly property int contentHeight: Math.ceil(stepPanel.y + stepHeight + t.panelGap)
    readonly property real stepHeight: step === "package" ? packageView.implicitHeight
                                     : step === "ask" ? askView.implicitHeight
                                     : step === "busy" ? busyView.implicitHeight : doneView.implicitHeight
    width: 540
    height: contentHeight
    minimumWidth: 540; maximumWidth: 540
    minimumHeight: contentHeight; maximumHeight: contentHeight
    visible: true
    color: "transparent"
    flags: Qt.Window | Qt.FramelessWindowHint
    title: step === "package" ? appName : qsTr("Install %1").arg(appName)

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
    readonly property var c: Theme.c
    readonly property real radius: t.appRadius

    // A system install can't be stopped half-way; the window stays until it ends
    onClosing: (close) => { if (step === "busy") close.accepted = false }

    Item {
        id: frame
        anchors.fill: parent

        // The window as USB Maker draws it: the theme's backdrop with the step
        // floating on it as a panel
        WindowBackdrop { anchors.fill: parent; radius: win.radius }

        TitleBar {
            id: titleBar
            width: parent.width
            title: win.title
            clear: true
            radius: win.radius
            active: win.active
            onCloseClicked: win.close()
            onMinimizeClicked: WindowControl.minimize(win)
            onMaximizeClicked: {}
            onDragStarted: WindowControl.startMove(win)
        }

        Panel {
            id: stepPanel
            x: win.t.panelGap; y: titleBar.height + (win.t.titleClear ? 0 : win.t.panelGap)
            width: parent.width - 2 * win.t.panelGap
            height: win.stepHeight

        PackageView {
            id: packageView
            visible: win.step === "package"
            focus: visible
            width: parent.width
            info: win.info
            onAskRequested: Installer.ask()
            onCloseRequested: win.close()
        }

        AskView {
            id: askView
            visible: win.step === "ask"
            focus: visible
            width: parent.width
            info: win.info
            onCancelRequested: {
                if (win.info.checked && !win.info.canInstall) win.close()
                else Installer.back()
            }
        }

        // Installing
        Item {
            id: busyView
            visible: win.step === "busy"
            width: parent.width
            implicitHeight: busyCol.implicitHeight + 44
            Column {
                id: busyCol
                x: 22; y: 22
                width: parent.width - 44
                spacing: 14
                Header {
                    width: parent.width
                    icon: win.info.icon || ""
                    title: qsTr("Installing %1…").arg(win.appName)
                    subtitle: [win.appName + (win.info.version ? " " + win.info.version : ""), win.info.sizeText || ""].filter(s => s !== "").join(" · ")
                }
                ProgressBar { width: parent.width; value: Installer.fraction }
                Text {
                    width: parent.width
                    wrapMode: Text.Wrap
                    text: Installer.progress
                    color: win.c.muted
                    font.family: win.t.font; font.pixelSize: Theme.fs(12)
                }
            }
        }

        // Done: where to find it, and Open
        FocusScope {
            id: doneView
            visible: win.step === "done"
            focus: visible
            width: parent.width
            implicitHeight: doneCol.implicitHeight + 40
            readonly property bool canOpen: win.info.hasApp === true && (win.info.appId || "") !== "" && win.info.kind !== "flatpak"
            Keys.onReturnPressed: openButton.clicked()
            Keys.onEnterPressed: openButton.clicked()
            Keys.onEscapePressed: win.close()
            Column {
                id: doneCol
                x: 22; y: 20
                width: parent.width - 44
                spacing: 14
                Header {
                    width: parent.width
                    icon: win.info.icon || ""
                    title: qsTr("%1 is installed").arg(win.appName)
                    subtitle: win.info.hasApp === false && win.info.kind === "deb"
                              ? qsTr("It has no window of its own, so it isn’t in Applications.")
                              : qsTr("In Applications and the launcher.")
                }
                Item {
                    width: parent.width; height: 30
                    Row {
                        anchors.right: parent.right
                        spacing: 8
                        PushButton { text: qsTr("Close"); onClicked: win.close() }
                        PushButton {
                            id: openButton
                            visible: doneView.canOpen
                            text: qsTr("Open")
                            primary: true
                            onClicked: {
                                if (!visible) return
                                if (Installer.openApp()) win.close()
                                else message.text = qsTr("%1 didn’t start. Try it from Applications.").arg(win.appName)
                            }
                        }
                    }
                }
                Text {
                    id: message
                    visible: text !== ""
                    width: parent.width
                    wrapMode: Text.Wrap
                    color: win.c.bad
                    font.family: win.t.font; font.pixelSize: Theme.fs(12)
                }
            }
        }

        }

        // Outline for the rounded themes (the compositor draws the classic ones)
        Rectangle {
            anchors.fill: parent
            visible: win.t.appDrawsOutline
            radius: win.radius
            color: "transparent"
            border.width: 1
            border.color: win.t.winOutline
        }
    }
}
