import QtQuick
import Ferrix.Shell

// Keeps one of the shell's windows (a panel, the launcher, the clipboard…) on
// the screen only while it shows something.
//
// They used to stay mapped from login on, fully transparent while closed:
// every one held its pictures in the shell and in the compositor (33
// windows, ~28 MB of pixels per copy at 1440×900), and without a GPU every
// frame of the top bar was blended through the panels hanging over it
// (measured 9 Dec 2026: ~70 ms of the compositor's time per frame in a VM).
// A closed window also kept drawing whatever changed in it, unseen.
//
// Now a window comes off the screen a moment after it closes (after its fade)
// and goes back when it opens. Before going back it is laid out while still
// hidden (Shell.polishNow: Qt lays items out only as it draws), so it opens
// at its real size; beforeShow() is the window's moment to take that size.
// Every frame is drawn whole in software rendering (common/fullframes.h) and
// Repainter repaints just after the window appears, so a first frame drawn
// during Wayfire's 0x0 configure is painted over.
//
//   Presence { id: presence; window: win; shown: win.open; onBeforeShow: win.fit() }
//   Component.onCompleted: { Layer.setup(win, …); presence.ready = true }
Item {
    id: p
    property var window: null
    property bool shown: false
    // Set once the window's layer (Layer.setup) is in place
    property bool ready: false
    // How long it stays on the screen after closing: its fade
    property int linger: 250
    signal beforeShow()

    function update() {
        if (!ready || !window) return
        if (shown) {
            hide.stop()
            if (!window.visible) {
                Shell.polishNow(window)
                p.beforeShow()
                window.visible = true
            }
        } else if (window.visible) {
            hide.restart()
        }
    }
    onShownChanged: update()
    onReadyChanged: update()
    Timer {
        id: hide
        interval: p.linger
        onTriggered: if (!p.shown && p.window) p.window.visible = false
    }
}
