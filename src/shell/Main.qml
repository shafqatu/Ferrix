import QtQuick
import QtQuick.Window
import Ferrix.Ui
import Ferrix.Shell

// The shell: the wallpaper window is the root; the top bar, dock, launcher
// and the top bar's panels are layer-shell windows of their own, declared
// inside it. (Qt only shows child windows once their parent window is
// visible, so the wallpaper goes first.)
Window {
    id: root
    visible: false
    color: "transparent"
    flags: Qt.FramelessWindowHint
    width: Screen.width; height: Screen.height
    Component.onCompleted: {
        Layer.setup(root, Layer.Background, Layer.AnchorTop | Layer.AnchorBottom | Layer.AnchorLeft | Layer.AnchorRight,
                    -1, Layer.KeyboardOnDemand, "ferrix-background")
        visible = true
    }

    // The theme follows the shell's saved settings and the effects level.
    Binding { target: Theme; property: "name"; value: Shell.themeName }
    Binding { target: Theme; property: "night"; value: Shell.dark }
    Binding { target: Theme; property: "level"; value: Shell.level }
    Binding { target: Theme; property: "accentOverride"; value: Shell.accent }
    Binding { target: Theme; property: "reduceMotion"; value: Shell.reduceMotion }
    Binding { target: Theme; property: "uiFont"; value: Shell.uiFont }
    Binding { target: Theme; property: "monoFont"; value: Shell.monoFont }
    Binding { target: Theme; property: "textScale"; value: Theme.scaleFor(Shell.textSize) }
    Binding { target: Theme; property: "wallpaper"; value: Shell.wallpaper }

    Wallpaper { anchors.fill: parent; opacity: root.width > 1 && root.height > 1 ? 1 : 0 }   // see Popup.qml
    // Wayfire 0.9 shows a new lock screen only where something on the output
    // changes next, so the lock command asks for one full repaint once the
    // lock is in place ("ferrix-shell --repaint"; see /etc/xdg/swayidle/config).
    Repainter { id: repaint }
    Connections { target: Shell; function onRepaintRequested() { repaint.kick() } }
    // A click on the desktop takes focus from any open panel, which closes it,
    // and clears the icons' selection; a right click opens the desktop menu.
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
        onPressed: (e) => {
            Shell.closePanels()
            desktop.clear()
            desktop.forceActiveFocus()
            if (e.button === Qt.RightButton) desktop.desktopMenu(e.x, e.y)
        }
    }
    DesktopIcons { id: desktop; anchors.fill: parent; opacity: root.width > 1 && root.height > 1 ? 1 : 0 }

    TopBar {}
    Dock { overlay: overlay }
    Launcher { overlay: overlay }

    Popup { name: "quick";    edge: "right"; margin: 6;  QuickSettings {} }
    Popup { name: "look";     edge: "right"; margin: 6;  LookPanel {} }
    Popup { name: "clock";    edge: "right"; margin: 6;  ClockPanel {} }
    Popup { name: "security"; edge: "right"; margin: 60; SecurityPanel {} }
    Popup { name: "more";     edge: "right"; margin: 120; MorePanel {} }
    Popup { name: "power";    edge: "right"; margin: 6;  PowerMenu {} }
    Popup { name: "screenshared"; edge: "right"; margin: 240; ScreenSharedPanel {} }
    Popup { name: "capture";  edge: "right"; margin: 240; CapturePanel {} }
    Popup { name: "appmenu";  edge: "left";  margin: 72; AppMenu {} }
    // Security questions (apps going online, USB devices), top right; they never take the keyboard
    SecurityPrompts {}
    // Dialogs (uninstall, administrator's password) and the app menus, above everything
    Overlay { id: overlay }
}
