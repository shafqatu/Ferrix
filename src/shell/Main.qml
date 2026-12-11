import QtQuick
import QtQuick.Window
import Ferrix.Ui
import Ferrix.Shell

// The shell: one desktop per screen (ScreenDesktop.qml, the wallpaper on the
// background layer). The main screen's also carries the top bar, the dock,
// the launcher, the panels and the dialogs (MainParts.qml). Control Panel ›
// Displays chooses the main screen (Shell.mainScreen); screens plugged in or
// out get or lose their desktop.
Item {
    id: shellRoot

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
    // Control Panel › Desktop & Dock › See-through: 0..100, or -1 for the
    // theme's own; Reduce transparency (Accessibility) keeps them solid
    function seeFor(key) {
        const v = Shell.prefs[key]
        if (Shell.prefs["a11y.solid"] === true) return -1
        return v === undefined || v < 0 ? -1 : Math.min(100, v) / 100
    }
    Binding { target: Theme; property: "barSee"; value: seeFor("look.bar") }
    Binding { target: Theme; property: "dockSee"; value: seeFor("look.dock") }
    Binding { target: Theme; property: "gridSee"; value: seeFor("look.grid") }

    Instantiator {
        model: Qt.application.screens
        delegate: ScreenDesktop {
            required property var modelData
            target: modelData
        }
    }
}
