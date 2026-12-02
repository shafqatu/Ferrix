import QtQuick
import Ferrix.Ui
import Ferrix.Files

// Side by side: a second folder beside the first, to move or copy between
// them. Its own place and history; double-click goes into a folder or opens
// a file; drag things across (either way), or onto a folder in it.
Item {
    id: pane
    required property var host
    property alias folder: other
    readonly property var t: Theme.t
    readonly property var c: Theme.c
    readonly property bool mono: t.style === "mono"
    readonly property bool square: t.appRadius === 0
    property int current: -1
    signal closeRequested()

    FolderModel {
        id: other
        sortKey: "name"
        onPathChanged: pane.current = -1
    }
    function show(path) { if (path && other.path !== path) other.path = path }

    // ---- where it is ----
    Item {
        id: head
        width: parent.width; height: 52
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: pane.c.divider }
        Row {
            id: navRow
            x: 10; anchors.verticalCenter: parent.verticalCenter
            ToolButton { width: 28; height: 28; icon: "M15 6l-6 6l6 6"; lineWidth: 2.2; label: qsTr("Back"); enabled: other.canGoBack; onClicked: other.back() }
            ToolButton { width: 28; height: 28; icon: "M12 19V5 M6 11l6-6l6 6"; lineWidth: 2.2; label: qsTr("Up"); enabled: other.canGoUp; onClicked: other.up() }
            ToolButton { width: 28; height: 28; iconSize: 15; icon: "M4 11l8-7l8 7v9H4z"; label: qsTr("Home"); onClicked: other.path = FileOps.homePath }
        }
        Column {
            anchors.left: navRow.right; anchors.leftMargin: 8
            anchors.right: closeButton.left; anchors.rightMargin: 6
            anchors.verticalCenter: parent.verticalCenter
            spacing: 1
            Text {
                width: parent.width
                elide: Text.ElideMiddle
                text: other.title
                color: pane.c.text
                font.family: pane.t.font; font.pixelSize: Theme.fs(13); font.weight: Font.DemiBold
            }
            Text {
                width: parent.width
                elide: Text.ElideLeft
                text: other.path
                color: pane.c.muted
                font.family: pane.t.monoFont || pane.t.font; font.pixelSize: Theme.fs(11)
            }
        }
        ToolButton {
            id: closeButton
            anchors.right: parent.right; anchors.rightMargin: 10; anchors.verticalCenter: parent.verticalCenter
            width: 28; height: 28; iconSize: 13
            icon: "M6.5 6.5l11 11 M17.5 6.5l-11 11"
            label: qsTr("Close the second folder")
            onClicked: pane.closeRequested()
        }
    }

    // ---- what's in it ----
    ListView {
        id: list
        anchors.top: head.bottom; anchors.bottom: foot.top
        width: parent.width
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: other
        delegate: Rectangle {
            id: row
            required property int index
            required property string name
            required property string path
            required property string kind
            required property bool isDir
            required property string sizeText
            readonly property bool lit: pane.current === index
            width: list.width; height: Math.max(30, Theme.fs(13) + 16)
            color: rowDrop.ok ? (pane.mono ? pane.t.cHover : Qt.rgba(Qt.color(pane.t.accent).r, Qt.color(pane.t.accent).g, Qt.color(pane.t.accent).b, 0.16))
                 : lit ? pane.t.cSelBg : (rowMouse.containsMouse ? pane.t.cHover : "transparent")
            readonly property color ink: lit ? pane.t.cSelText : pane.c.text
            Accessible.role: Accessible.ListItem
            Accessible.name: name
            Accessible.selected: lit
            PathIcon {
                x: 14; anchors.verticalCenter: parent.verticalCenter
                size: 15; lineWidth: 1.9
                path: row.isDir ? "M3 7a2 2 0 0 1 2-2h4l2 2h8a2 2 0 0 1 2 2v8a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z" : "M6 3h9l4 4v14H6z M14 3v5h5"
                color: row.lit ? row.ink : (pane.mono ? pane.t.cText : (row.isDir ? pane.t.accent : pane.c.muted))
            }
            Text {
                x: 38; anchors.verticalCenter: parent.verticalCenter
                width: parent.width - x - sizeLabel.width - 20
                elide: Text.ElideMiddle
                text: row.name
                color: row.ink
                font.family: pane.t.font; font.pixelSize: Theme.fs(13)
            }
            Text {
                id: sizeLabel
                anchors.right: parent.right; anchors.rightMargin: 12; anchors.verticalCenter: parent.verticalCenter
                text: row.isDir ? "" : row.sizeText
                color: row.lit ? row.ink : pane.c.muted
                font.family: pane.t.font; font.pixelSize: Theme.fs(11.5)
            }
            // A drag carries it to the other side (or anywhere that takes files)
            Item {
                id: carrier
                width: 1; height: 1
                Drag.dragType: Drag.Automatic
                Drag.supportedActions: Qt.CopyAction | Qt.MoveAction
                Drag.proposedAction: Qt.MoveAction
                Drag.keys: ["text/uri-list"]
                Drag.mimeData: ({ "text/uri-list": "file://" + row.path.split("/").map(encodeURIComponent).join("/") })
                Drag.active: rowMouse.drag.active
            }
            MouseArea {
                id: rowMouse
                anchors.fill: parent
                hoverEnabled: true
                drag.target: carrier
                drag.threshold: 8
                onPressed: pane.current = row.index
                onReleased: { carrier.x = 0; carrier.y = 0 }
                onDoubleClicked: {
                    if (row.isDir) other.path = row.path
                    else if (FileOps.unpacksOnOpen(row.path)) { const why = FileOps.unpack(row.path); if (why) pane.host.toast(why) }
                    else { const why = FileOps.open(row.path); if (why) pane.host.toast(why) }
                }
            }
            DropArea {
                id: rowDrop
                anchors.fill: parent
                enabled: row.isDir
                keys: ["text/uri-list"]
                property bool ok: false
                onEntered: (drag) => { ok = FileOps.canTransfer(FileOps.localPaths(drag.urls), row.path); if (!ok) drag.accepted = false }
                onExited: ok = false
                onDropped: (drop) => { ok = false; if (pane.host.dropInto(drop.urls, row.path)) drop.accept(Qt.MoveAction) }
            }
        }
        Text {
            anchors.centerIn: parent
            visible: other.count === 0
            text: qsTr("Empty. Drag things here.")
            color: pane.c.muted
            font.family: pane.t.font; font.pixelSize: Theme.fs(13)
        }
    }
    ScrollBar { flickable: list; anchors.right: parent.right; anchors.rightMargin: 1; y: list.y + 2; height: list.height - 4 }
    // Things dropped on the folder itself (not on a folder in it)
    DropArea {
        id: paneDrop
        anchors.fill: list
        z: -1
        keys: ["text/uri-list"]
        property bool ok: false
        onEntered: (drag) => { ok = other.path.startsWith("/") && FileOps.canTransfer(FileOps.localPaths(drag.urls), other.path); if (!ok) drag.accepted = false }
        onExited: ok = false
        onDropped: (drop) => { ok = false; if (pane.host.dropInto(drop.urls, other.path)) drop.accept(Qt.MoveAction) }
    }
    Rectangle {
        visible: paneDrop.ok
        anchors.fill: list; anchors.margins: 6
        color: "transparent"
        radius: pane.square ? 0 : 10
        border.width: 2
        border.color: pane.mono ? pane.t.cText : pane.t.accent
    }

    Item {
        id: foot
        anchors.bottom: parent.bottom
        width: parent.width; height: Math.round(Theme.fs(12) * 1.4 + 16)
        Rectangle { width: parent.width; height: 1; color: pane.c.divider }
        Text {
            x: 14; anchors.verticalCenter: parent.verticalCenter
            text: other.statusText
            color: pane.c.muted
            font.family: pane.t.font; font.pixelSize: Theme.fs(12)
        }
    }
}
