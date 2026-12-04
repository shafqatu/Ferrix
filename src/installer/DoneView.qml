import QtQuick
import QtQuick.Shapes
import Ferrix.Ui
import Ferrix.Installer

// Installed: the app on the dock with its box's badge, a drag to the Trash
// drawn beside it, and what living in the box means.
FocusScope {
    id: view
    required property var info
    property var box: ({})
    signal closeRequested()
    signal openRequested()
    readonly property var t: Theme.t
    readonly property var c: Theme.c
    readonly property string name: info.name || ""
    readonly property bool boxed: info.kind === "deb" || info.kind === "rpm" || info.kind === "appimage"
    readonly property bool canOpen: Installer.doneApps.length > 0
    implicitHeight: col.implicitHeight + 20 + 16
    focus: true
    Keys.onReturnPressed: if (canOpen) view.openRequested()
    Keys.onEnterPressed: if (canOpen) view.openRequested()
    Keys.onEscapePressed: view.closeRequested()

    Column {
        id: col
        x: 22; y: 20
        width: parent.width - 44
        spacing: 14

        Row {
            width: parent.width
            spacing: 12
            Item {
                width: 44; height: 44
                PackageIcon { anchors.fill: parent; size: 44; source: view.info.icon || "" }
                BoxTag { visible: view.boxed; x: 44 - 15; y: 44 - 15; size: 18; letter: view.box.letter || "D"; hue: view.box.hue || "#BE123C" }
            }
            Column {
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width - 56
                spacing: 2
                Text { width: parent.width; wrapMode: Text.Wrap; text: qsTr("%1 is installed").arg(view.name); color: view.c.text; font.family: view.t.font; font.pixelSize: Theme.fs(15); font.weight: Font.DemiBold; Accessible.role: Accessible.Heading }
                Text {
                    width: parent.width; wrapMode: Text.Wrap
                    text: !view.canOpen && view.boxed ? (Installer.doneCommands.length ? qsTr("It has no window of its own: type %1 in Ferrix Terminal.").arg(Installer.doneCommands.join(", "))
                                                                                      : qsTr("It has no window of its own, so it isn’t in Apps."))
                        : view.boxed ? qsTr("In Apps, search and the dock. The %1 says where it lives.").arg(view.box.letter || "D")
                        : qsTr("In Applications and the launcher.")
                    color: view.c.muted
                    font.family: view.t.font; font.pixelSize: Theme.fs(12)
                }
            }
        }

        // The dock, with the app on it and the way out
        Rectangle {
            visible: view.boxed && view.canOpen
            width: parent.width; height: 108
            radius: view.c.square ? 0 : 10
            color: Look.mono ? "#FFFFFF" : view.t.dark ? Qt.rgba(1, 1, 1, 0.04) : Look.alpha(view.c.accent, 0.06)
            border.width: 1; border.color: view.c.cardBorder
            clip: true
            Text {
                anchors.horizontalCenter: dock.horizontalCenter
                anchors.horizontalCenterOffset: 40
                y: 9
                text: qsTr("Drag to the Trash to remove")
                color: view.c.muted
                font.family: view.t.font; font.pixelSize: Theme.fs(10.5); font.weight: Font.Medium
            }
            Shape {
                id: arc
                anchors.fill: parent
                preferredRendererType: Shape.CurveRenderer
                readonly property real x1: dock.x + appCell.x + 20
                readonly property real x2: dock.x + trashCell.x + 20
                ShapePath {
                    strokeColor: view.c.muted; strokeWidth: 1.5; fillColor: "transparent"
                    strokeStyle: ShapePath.DashLine; dashPattern: [3, 3]
                    PathSvg { path: "M" + arc.x1 + " " + (dock.y - 4) + " Q" + ((arc.x1 + arc.x2) / 2) + " 18 " + arc.x2 + " " + (dock.y - 6) }
                }
                ShapePath {
                    strokeColor: view.c.muted; strokeWidth: 1.5; fillColor: "transparent"
                    capStyle: ShapePath.RoundCap
                    PathSvg { path: "M" + (arc.x2 - 6) + " " + (dock.y - 12) + " L" + arc.x2 + " " + (dock.y - 6) + " L" + (arc.x2 + 5) + " " + (dock.y - 13) }
                }
            }
            Rectangle {
                id: dock
                anchors.horizontalCenter: parent.horizontalCenter
                y: parent.height - height - 12
                width: dockRow.implicitWidth + 16; height: 52
                radius: view.c.square ? 0 : 14
                color: Look.mono ? "#FFFFFF" : view.t.dark ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(1, 1, 1, 0.75)
                border.width: 1; border.color: Look.mono ? "#000000" : view.c.cardBorder
                Row {
                    id: dockRow
                    anchors.centerIn: parent
                    spacing: 8
                    AppIcon { size: 40; appId: "org.ferrix.Files"; icon: "system-file-manager" }
                    AppIcon { size: 40; appId: "org.ferrix.Terminal"; icon: "utilities-terminal" }
                    Item {
                        id: appCell
                        width: 40; height: 40
                        PackageIcon { anchors.fill: parent; size: 40; source: view.info.icon || "" }
                        BoxTag { x: 40 - 13; y: 40 - 13; size: 16; letter: view.box.letter || "D"; hue: view.box.hue || "#BE123C" }
                    }
                    AppIcon { size: 40; appId: "org.ferrix.ControlPanel"; icon: "preferences-system" }
                    Rectangle { width: 1; height: 32; anchors.verticalCenter: parent.verticalCenter; color: view.c.divider }
                    Item { id: trashCell; width: 40; height: 40; AppIcon { anchors.fill: parent; size: 40; appId: "user-trash"; icon: "user-trash" } }
                }
            }
        }

        Column {
            visible: view.boxed
            width: parent.width
            spacing: 9
            Repeater {
                model: [{ d: Look.icons.box, hue: view.box.hue || "#BE123C", title: qsTr("Lives in the %1").arg(view.box.title || ""), text: qsTr("Walled from the system. It sees your visible folders only.") },
                        { d: Look.icons.refresh, hue: "#059669", title: qsTr("Updates by itself"), text: qsTr("The box updates its packages every day, and the repositories its apps added.") },
                        view.canOpen ? { d: Look.icons.trash, hue: "#64748B", title: qsTr("Goes with a drag to the Trash"), text: qsTr("Ferrix takes it out of the box, with the parts only it needed.") }
                                     : { d: Look.icons.trash, hue: "#64748B", title: qsTr("Removed in Control Panel › Software"), text: qsTr("Ferrix takes it out of the box, with the parts only it needed.") }]
                delegate: Item {
                    required property var modelData
                    readonly property var tone: Look.hue(modelData.hue)
                    width: col.width; height: Math.max(30, rowTexts.implicitHeight)
                    Rectangle {
                        width: 28; height: 28; radius: view.c.square ? 0 : 7
                        color: tone.bg; border.width: 1; border.color: tone.border
                        PathIcon { anchors.centerIn: parent; size: 15; lineWidth: 2; path: modelData.d; color: tone.ink }
                    }
                    Column {
                        id: rowTexts
                        x: 40; width: parent.width - 40
                        Text { width: parent.width; text: modelData.title; color: view.c.text; font.family: view.t.font; font.pixelSize: Theme.fs(12.5); font.weight: Font.DemiBold }
                        Text { width: parent.width; wrapMode: Text.Wrap; text: modelData.text; color: view.c.muted; font.family: view.t.font; font.pixelSize: Theme.fs(11.5) }
                    }
                }
            }
        }

        Item {
            width: parent.width; height: 30
            Row {
                anchors.right: parent.right
                spacing: 8
                PushButton { text: qsTr("Close"); onClicked: view.closeRequested() }
                PushButton { visible: view.canOpen; text: qsTr("Open"); primary: true; onClicked: view.openRequested() }
            }
        }
        Text {
            id: message
            visible: text !== ""
            width: parent.width; wrapMode: Text.Wrap
            color: view.c.bad
            font.family: view.t.font; font.pixelSize: Theme.fs(12)
        }
    }
    function failedToOpen() { message.text = qsTr("%1 didn’t start. Try it from Applications.").arg(view.name) }
}
