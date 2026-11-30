import QtQuick

// Repaints the whole window shortly after it is shown or resized. Qt's
// software renderer otherwise repaints only what changed, and a window that
// grew after its first frame would keep stale pixels in the old area.
Item {
    id: nudge
    anchors.fill: parent
    z: 100000
    property bool flip: false
    // Almost invisible, but not fully transparent: a fully transparent
    // rectangle has no scene-graph node, so nothing would be marked dirty.
    Rectangle { anchors.fill: parent; color: Qt.rgba(0, 0, 0, 1 / 255); opacity: nudge.flip ? 0.6 : 0.5 }
    Timer { id: t1; interval: 120; onTriggered: nudge.flip = !nudge.flip }
    Timer { id: t2; interval: 700; onTriggered: nudge.flip = !nudge.flip }
    function kick() { t1.restart(); t2.restart() }
    Component.onCompleted: kick()
    onWidthChanged: kick()
    onHeightChanged: kick()
    Connections { target: nudge.Window.window; function onVisibleChanged() { if (nudge.Window.window.visible) nudge.kick() } }
}
