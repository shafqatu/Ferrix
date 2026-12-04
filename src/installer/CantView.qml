import QtQuick
import QtQuick.Shapes
import Ferrix.Ui
import Ferrix.Installer

// A package that needs the system itself (its own kernel driver, a service
// run as administrator, a printer driver…): why it can't go in, as a
// picture, and the other way that fits it.
FocusScope {
    id: view
    required property var info
    signal closeRequested()
    signal otherWayRequested()
    readonly property var t: Theme.t
    readonly property var c: Theme.c
    readonly property string name: info.name || ""
    readonly property var needs: info.needs || []
    readonly property string what: info.needsWhat || "system"
    implicitHeight: col.implicitHeight + 20 + 16
    focus: true
    Keys.onEscapePressed: view.closeRequested()
    Keys.onReturnPressed: view.otherWayRequested()

    // The other way, for each kind of package
    readonly property var way: ({
        vpn: { d: Look.icons.vpn, title: qsTr("Network › VPN"), button: qsTr("Open Network › VPN"),
               text: qsTr("Ferrix connects to WireGuard and OpenVPN servers itself. Ask %1’s makers for a WireGuard or OpenVPN file, then open it.").arg(view.name) },
        printer: { d: Look.icons.printer, title: qsTr("Printers & Scanners"), button: qsTr("Open Printers & Scanners"),
                   text: qsTr("Most printers made in the last ten years print without a driver. Add yours in Printers & Scanners.") },
        scanner: { d: Look.icons.printer, title: qsTr("Printers & Scanners"), button: qsTr("Open Printers & Scanners"),
                   text: qsTr("Most network and USB scanners work without a driver. Add yours in Printers & Scanners.") },
        graphics: { d: Look.icons.drivers, title: qsTr("Drivers"), button: qsTr("Open Drivers"),
                    text: qsTr("Graphics drivers come as Ferrix’s own signed add-ons, made for each Ferrix version.") },
        drivers: { d: Look.icons.drivers, title: qsTr("Drivers"), button: qsTr("Open Drivers"),
                   text: qsTr("Drivers come as Ferrix’s own signed add-ons, made for each Ferrix version. Ask for one if yours isn’t there.") },
        virt: { d: Look.icons.box, title: qsTr("Lockers"), button: qsTr("Open Lockers"),
                text: qsTr("Lockers runs containers and Linux boxes today; virtual machines come later.") },
        containers: { d: Look.icons.box, title: qsTr("Lockers"), button: qsTr("Open Lockers"),
                      text: qsTr("Lockers runs Docker images and compose files with Podman, walled, without a service run as administrator.") },
        server: { d: Look.icons.box, title: qsTr("A Linux box in Lockers"), button: qsTr("Open Lockers"),
                  text: qsTr("Server tools and services run in a container or a Linux box in Lockers, where they can’t change the system.") },
        system: { d: Look.icons.box, title: qsTr("A Linux box in Lockers"), button: qsTr("Open Lockers"),
                  text: qsTr("Tools that need their own Linux run in a Linux box in Lockers, as its administrator.") }
    })
    readonly property var chosen: way[what] || way.system
    readonly property string kindWord: ({ vpn: qsTr("a VPN app"), printer: qsTr("a printer driver"), scanner: qsTr("a scanner driver"),
                                          graphics: qsTr("a graphics driver"), drivers: qsTr("a driver"), virt: qsTr("a virtualisation app"),
                                          containers: qsTr("a container engine"), server: qsTr("a server tool") })[what] || ""
    // What it would add, as pieces
    readonly property var pieces: {
        const out = []
        if (needs.includes("kernel")) out.push({ d: Look.icons.chip, label: qsTr("Its own kernel driver") })
        if (needs.includes("firmware")) out.push({ d: Look.icons.chip, label: qsTr("Device firmware") })
        if (needs.includes("printer") || needs.includes("scanner")) out.push({ d: Look.icons.printer, label: needs.includes("printer") ? qsTr("A printer driver") : qsTr("A scanner driver") })
        if (needs.includes("service") || needs.includes("init")) out.push({ d: Look.icons.gear, label: qsTr("A service run as administrator") })
        if (needs.includes("setuid")) out.push({ d: Look.icons.key, label: qsTr("A helper with administrator rights") })
        if (needs.includes("pam")) out.push({ d: Look.icons.key, label: qsTr("A part of signing in") })
        if (needs.includes("script")) out.push({ d: Look.icons.gear, label: qsTr("Setup that changes the system") })
        return out.slice(0, 3)
    }

    Column {
        id: col
        x: 22; y: 20
        width: parent.width - 44
        spacing: 12

        Header {
            width: parent.width
            icon: view.info.icon || ""
            title: qsTr("%1 can’t be installed on Ferrix").arg(view.name)
            subtitle: [view.name + (view.info.version ? " " + view.info.version : ""), view.kindWord, view.info.sizeText || ""].filter(s => s !== "").join(" · ")
        }
        Text {
            width: parent.width; wrapMode: Text.Wrap
            text: view.info.reason || ""
            color: view.c.text
            font.family: view.t.font; font.pixelSize: Theme.fs(12.5)
        }

        // Its pieces, stopped at the sealed system
        Item {
            visible: view.pieces.length > 0
            width: parent.width
            height: Math.max(64, view.pieces.length * 30 + 4)
            Column {
                id: piecesCol
                anchors.verticalCenter: parent.verticalCenter
                width: 214
                spacing: 6
                Repeater {
                    model: view.pieces
                    delegate: Rectangle {
                        required property var modelData
                        width: piecesCol.width; height: 24
                        radius: view.c.square ? 0 : 6
                        color: view.c.card
                        border.width: 1; border.color: view.c.cardBorder
                        PathIcon { x: 8; anchors.verticalCenter: parent.verticalCenter; size: 13; lineWidth: 2; path: modelData.d; color: view.c.muted }
                        Text { x: 27; anchors.verticalCenter: parent.verticalCenter; width: parent.width - 33; elide: Text.ElideRight; text: modelData.label; color: view.c.text; font.family: view.t.font; font.pixelSize: Theme.fs(11) }
                    }
                }
            }
            // The dashed way in, crossed off
            Shape {
                id: joins
                x: piecesCol.width + 6; y: 0
                width: sys.x - x - 26; height: parent.height
                preferredRendererType: Shape.CurveRenderer
                ShapePath {
                    strokeColor: view.c.muted; strokeWidth: 1.5; fillColor: "transparent"
                    strokeStyle: ShapePath.DashLine; dashPattern: [3, 3]
                    PathSvg {
                        path: {
                            const n = view.pieces.length, h = joins.height, w = joins.width
                            const top = (h - (n * 30 - 6)) / 2
                            let p = ""
                            for (let i = 0; i < n; ++i) {
                                const y = top + 12 + i * 30
                                p += "M0 " + y + " C" + (w * 0.5) + " " + y + " " + (w * 0.5) + " " + (h / 2) + " " + w + " " + (h / 2) + " "
                            }
                            return p
                        }
                    }
                }
            }
            PathIcon {
                x: sys.x - 22; anchors.verticalCenter: parent.verticalCenter
                size: 13; lineWidth: 2.6; path: Look.icons.cross; color: Look.bad
            }
            Rectangle {
                id: sys
                anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                width: 142; height: 54
                radius: view.c.square ? 0 : 9
                gradient: Gradient {
                    GradientStop { position: 0; color: Look.mono ? "#000000" : view.t.dark ? "#3F3F46" : "#475569" }
                    GradientStop { position: 1; color: Look.mono ? "#000000" : view.t.dark ? "#27272A" : "#1E293B" }
                }
                PathIcon { x: 10; anchors.verticalCenter: parent.verticalCenter; size: 17; lineWidth: 2; path: Look.icons.lock; color: "#FFFFFF" }
                Column {
                    x: 34; anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - 42
                    Text { text: qsTr("Ferrix’s system"); color: "#FFFFFF"; font.family: view.t.font; font.pixelSize: Theme.fs(11.5); font.weight: Font.DemiBold }
                    Text { width: parent.width; wrapMode: Text.Wrap; text: qsTr("Sealed and checked at every start"); color: Qt.rgba(1, 1, 1, 0.75); font.family: view.t.font; font.pixelSize: Theme.fs(10) }
                }
            }
        }

        // The other way
        Rectangle {
            readonly property var tone: Look.hue("#0E7490")
            width: parent.width
            height: wayCol.implicitHeight + 22
            radius: view.c.square ? 0 : 10
            color: tone.bg
            border.width: 1; border.color: tone.border
            Rectangle {
                id: wayIcon
                x: 12; y: 12
                width: 32; height: 32; radius: view.c.square ? 0 : 8
                color: Look.mono ? "#FFFFFF" : Look.alpha("#0E7490", 0.16)
                border.width: Look.mono ? 1 : 0; border.color: "#000000"
                PathIcon { anchors.centerIn: parent; size: 18; lineWidth: 2; path: view.chosen.d; color: parent.parent.tone.ink }
            }
            Column {
                id: wayCol
                x: 54; y: 11
                width: parent.width - 66
                spacing: 2
                Text { text: qsTr("THE OTHER WAY"); color: parent.parent.tone.ink; font.family: view.t.font; font.pixelSize: Theme.fs(10); font.weight: Font.Bold; font.letterSpacing: 0.7 }
                Text { text: view.chosen.title; color: view.c.text; font.family: view.t.font; font.pixelSize: Theme.fs(13); font.weight: Font.DemiBold }
                Text { width: parent.width; wrapMode: Text.Wrap; text: view.chosen.text; color: view.c.muted; font.family: view.t.font; font.pixelSize: Theme.fs(11.5) }
            }
        }

        // Others like it
        Text {
            text: qsTr("Other packages like this, and where to go instead")
            color: view.c.text
            font.family: view.t.font; font.pixelSize: Theme.fs(12); font.weight: Font.DemiBold
        }
        Grid {
            width: parent.width
            columns: 2
            columnSpacing: 12; rowSpacing: 6
            Repeater {
                model: [{ d: Look.icons.printer, what: qsTr("Printer drivers"), go: qsTr("most need none") },
                        { d: Look.icons.drivers, what: qsTr("Graphics drivers"), go: qsTr("Drivers’ add-ons") },
                        { d: Look.icons.box, what: qsTr("Virtual machines"), go: qsTr("Lockers, later") },
                        { d: Look.icons.box, what: qsTr("Server tools"), go: qsTr("a box in Lockers") }]
                delegate: Item {
                    required property var modelData
                    width: (col.width - 12) / 2; height: 18
                    PathIcon { y: 2; size: 13; lineWidth: 2; path: modelData.d; color: view.c.muted }
                    Text {
                        x: 20; width: parent.width - 20; elide: Text.ElideRight
                        textFormat: Text.StyledText
                        text: "<b>" + modelData.what + "</b> → " + modelData.go
                        color: view.c.text
                        font.family: view.t.font; font.pixelSize: Theme.fs(11)
                    }
                }
            }
        }
        Text {
            visible: (view.info.details || "") !== ""
            width: parent.width; wrapMode: Text.Wrap
            text: qsTr("Found in it: %1").arg(view.info.details || "")
            color: view.c.muted
            font.family: view.t.font; font.pixelSize: Theme.fs(10.5)
        }

        Item {
            width: parent.width; height: 30
            Row {
                anchors.right: parent.right
                spacing: 8
                PushButton { text: qsTr("Close"); onClicked: view.closeRequested() }
                PushButton { text: view.chosen.button; primary: true; onClicked: view.otherWayRequested() }
            }
        }
    }
}
