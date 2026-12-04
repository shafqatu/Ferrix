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

    Instantiator {
        model: Qt.application.screens
        delegate: ScreenDesktop {
            required property var modelData
            target: modelData
        }
    }
}
