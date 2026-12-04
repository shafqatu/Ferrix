import QtQuick
import Ferrix.Ui
import Ferrix.Shell

// The focused app's menu: window actions and snap layouts; a web app
// (org.ferrix.Site.*) adds Back, Reload and Open in Firefox, since its window
// has no toolbar.
Item {
    id: menu
    readonly property var t: Theme.t
    width: 240
    height: col.implicitHeight + 12
    readonly property int viewId: Shell.focused.id || 0

    component MenuItem: Rectangle {
        property string label: ""
        property string shortcut: ""
        signal picked()
        width: col.width; height: 32
        radius: menu.t.popRadius > 0 ? 5 : 0
        color: m.containsMouse ? menu.t.hover : "transparent"
        Text { x: 10; anchors.verticalCenter: parent.verticalCenter; text: label; color: menu.t.text; font.family: menu.t.font; font.pixelSize: Theme.fs(13) }
        Text { anchors.right: parent.right; anchors.rightMargin: 10; anchors.verticalCenter: parent.verticalCenter; text: shortcut; color: menu.t.muted; font.family: menu.t.font; font.pixelSize: Theme.fs(11) }
        MouseArea { id: m; anchors.fill: parent; hoverEnabled: true; onClicked: { picked(); Shell.closePanels() } }
    }

    Column {
        id: col
        x: 6; y: 6
        width: parent.width - 12
        Text { x: 10; height: 28; verticalAlignment: Text.AlignVCenter; text: Shell.focused.name || ""; color: menu.t.muted; font.family: menu.t.font; font.pixelSize: Theme.fs(11); font.weight: Font.Medium }
        readonly property bool site: (Shell.focused.app || "").startsWith("org.ferrix.Site.")
        MenuItem { visible: col.site; label: qsTr("Back"); shortcut: "Alt+←"; onPicked: Shell.siteCommand(Shell.focused.app, "back") }
        MenuItem { visible: col.site; label: qsTr("Reload"); shortcut: "Ctrl+R"; onPicked: Shell.siteCommand(Shell.focused.app, "reload") }
        MenuItem { visible: col.site; label: qsTr("Open this page in Firefox"); onPicked: Shell.siteCommand(Shell.focused.app, "open") }
        Rectangle { visible: col.site; width: parent.width; height: 1; color: menu.t.divider }
        MenuItem { label: "New window"; onPicked: Shell.launch(Shell.focused.app) }
        MenuItem { label: "Minimize"; shortcut: "Super+H"; onPicked: Shell.minimizeWindow(menu.viewId, true) }
        MenuItem { label: "Maximize or restore"; shortcut: "Super+M"; onPicked: Shell.toggleMaximize(menu.viewId) }
        MenuItem { label: Shell.focused.above ? qsTr("Unpin from top") : qsTr("Pin on top"); shortcut: "Super+Ctrl+T"; onPicked: Shell.toggleOnTop(menu.viewId) }
        Rectangle { width: parent.width; height: 1; color: menu.t.divider }
        SnapPicker { viewId: menu.viewId }
        Rectangle { width: parent.width; height: 1; color: menu.t.divider }
        MenuItem { label: "Close window"; shortcut: "Super+Q"; onPicked: Shell.closeWindow(menu.viewId) }
    }
}
