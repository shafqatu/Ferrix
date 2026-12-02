import QtQuick
import Ferrix.Ui
import Ferrix.Shell

// Quick settings: Wi-Fi, Bluetooth, Do Not Disturb, Night light and Block
// all network as tiles; the Wi-Fi networks nearby; the volume and where sound plays;
// brightness where the screen has it; and a link to the look.
// Each list ends with a link to its Control Panel page.
// The panel keeps the same height while it is open: the network list always
// has four rows.
Item {
    id: panel
    readonly property var t: Theme.t
    readonly property bool shown: Shell.openPanel === "quick"
    readonly property bool glass: t.style === "glass"
    readonly property bool mono: t.style === "mono"
    width: 360
    height: col.implicitHeight + 28
    focus: true

    // Sound devices are re-read every second while the panel is open;
    // Wi-Fi scans once when it opens
    Binding { target: Audio; property: "watching"; value: panel.shown }
    onShownChanged: if (shown && Network.wifiPresent && Network.powered) Network.scan()

    readonly property color hereBg: glass ? Qt.rgba(1, 1, 1, 0.16) : mono ? Qt.rgba(0, 0, 0, 0.08) : Qt.alpha(t.accent, 0.1)
    readonly property var connectedBt: {
        const list = Bluetooth.devices
        for (let i = 0; i < list.length; i++) if (list[i].connected) return list[i]
        return null
    }

    component Tile: Rectangle {
        id: tile
        property string label
        property string sub
        property bool on: false
        property bool danger: false
        property bool available: true
        signal clicked()
        width: (col.width - 8) / 2; height: 50
        radius: panel.t.popRadius > 0 ? 9 : 0
        readonly property color onBg: danger ? panel.t.danger : panel.glass ? Qt.rgba(1, 1, 1, 0.28) : panel.t.accent
        color: on ? onBg : panel.glass ? Qt.rgba(1, 1, 1, tileMouse.containsMouse ? 0.18 : 0.12)
                         : Qt.alpha(panel.t.text, tileMouse.containsMouse ? 0.1 : 0.06)
        border.width: panel.mono && !on ? 1 : 0
        border.color: panel.t.text
        opacity: available ? 1 : 0.6
        Accessible.role: Accessible.Button
        Accessible.name: label + ", " + sub
        Accessible.checkable: true
        Accessible.checked: on
        Column {
            x: 12; anchors.verticalCenter: parent.verticalCenter
            width: parent.width - 24
            spacing: 1
            Text { width: parent.width; elide: Text.ElideRight; text: tile.label
                   color: tile.on ? (panel.glass ? "#FFFFFF" : panel.t.onAccent) : panel.t.text
                   font.family: panel.t.font; font.pixelSize: Theme.fs(12.5); font.weight: Font.DemiBold }
            Text { width: parent.width; elide: Text.ElideRight; text: tile.sub; opacity: 0.85
                   color: tile.on ? (panel.glass ? "#FFFFFF" : panel.t.onAccent) : panel.t.text
                   font.family: panel.t.font; font.pixelSize: Theme.fs(11) }
        }
        MouseArea { id: tileMouse; anchors.fill: parent; hoverEnabled: true; onClicked: tile.clicked() }
    }

    // Signal strength, 0 to 4 bars
    component Bars: Row {
        id: bars
        property int n: 0
        property color lit: panel.t.text
        spacing: 2
        height: 13
        Repeater {
            model: 4
            delegate: Rectangle {
                required property int index
                anchors.bottom: parent.bottom
                width: 3; height: 4 + index * 3
                radius: panel.t.popRadius > 0 ? 1 : 0
                color: index < bars.n ? bars.lit : Qt.alpha(panel.t.text, 0.22)
            }
        }
    }

    component Row30: Rectangle {
        id: row
        property bool here: false
        signal clicked()
        width: col.width; height: 30
        radius: panel.t.popRadius > 0 ? 6 : 0
        color: here ? panel.hereBg : rowMouse.containsMouse ? panel.t.hover : "transparent"
        MouseArea { id: rowMouse; anchors.fill: parent; hoverEnabled: true; onClicked: row.clicked() }
    }

    component Header: Text {
        color: panel.t.muted; font.family: panel.t.font; font.pixelSize: Theme.fs(11.5); font.weight: Font.DemiBold
    }

    component Link: Text {
        id: link
        signal clicked()
        leftPadding: 8
        height: 26; verticalAlignment: Text.AlignVCenter
        color: panel.glass ? "#FFFFFF" : panel.mono ? panel.t.text : panel.t.accent
        font.family: panel.t.font; font.pixelSize: Theme.fs(12)
        font.underline: panel.mono || linkMouse.containsMouse
        Accessible.role: Accessible.Link
        Accessible.name: text
        MouseArea { id: linkMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: link.clicked() }
    }

    component Slider: Item {
        id: slider
        property int value: 0
        signal moved(int value)
        height: 22
        Rectangle { anchors.verticalCenter: parent.verticalCenter; width: parent.width; height: 4; radius: 2; color: panel.t.tOff; border.width: panel.t.tOffBorder === "transparent" ? 0 : 1; border.color: panel.t.tOffBorder }
        Rectangle { anchors.verticalCenter: parent.verticalCenter; width: Math.max(4, parent.width * slider.value / 100); height: 4; radius: 2; color: panel.glass ? "#FFFFFF" : panel.t.accent }
        Rectangle { x: (parent.width - 16) * slider.value / 100; anchors.verticalCenter: parent.verticalCenter; width: 16; height: 16; radius: panel.t.popRadius > 0 ? 8 : 0; color: "#FFFFFF"; border.width: 1; border.color: panel.t.sBorder }
        Accessible.role: Accessible.Slider
        MouseArea {
            anchors.fill: parent
            function set(mx) { slider.moved(Math.round(Math.max(0, Math.min(1, mx / width)) * 100)) }
            onPressed: (e) => set(e.x)
            onPositionChanged: (e) => { if (pressed) set(e.x) }
        }
        Keys.onLeftPressed: slider.moved(Math.max(0, slider.value - 5))
        Keys.onRightPressed: slider.moved(Math.min(100, slider.value + 5))
    }

    Column {
        id: col
        x: 14; y: 14
        width: parent.width - 28
        spacing: 10

        Grid {
            columns: 2; columnSpacing: 8; rowSpacing: 8
            Tile {
                label: Network.wifiPresent ? qsTr("Wi-Fi") : qsTr("Network")
                on: Network.wifiPresent ? Network.powered : Network.wired.connected === true
                sub: !Network.wifiPresent ? (Network.wired.connected ? qsTr("Wired") : qsTr("No cable"))
                   : !Network.powered ? qsTr("Off")
                   : Network.current.name ? Network.current.name
                   : Network.state === "connecting" ? qsTr("Joining…") : qsTr("Not connected")
                onClicked: Network.wifiPresent ? Network.setPowered(!Network.powered) : Shell.openSettingsPage("network")
            }
            Tile {
                label: qsTr("Bluetooth")
                available: Bluetooth.present
                on: Bluetooth.present && Bluetooth.powered
                sub: !Bluetooth.present ? qsTr("Not on this computer") : !Bluetooth.powered ? qsTr("Off")
                   : panel.connectedBt ? panel.connectedBt.name : qsTr("On")
                onClicked: Bluetooth.present ? Bluetooth.setPowered(!Bluetooth.powered) : Shell.openSettingsPage("bluetooth")
            }
            Tile {
                label: qsTr("Do Not Disturb")
                on: Notifications.doNotDisturb
                // On by itself (the schedule, sharing the screen…) shows too
                sub: on ? qsTr("Banners wait")
                   : Notifications.quietReason === "schedule" ? qsTr("Until %1").arg(Notifications.settings.to)
                   : Notifications.quiet ? qsTr("On by itself") : qsTr("Off")
                onClicked: Notifications.doNotDisturb = !Notifications.doNotDisturb
            }
            // Warmer colours in the evening (wlsunset)
            Tile {
                label: qsTr("Night light")
                on: Shell.nightLight
                sub: on ? qsTr("On") : qsTr("Off")
                onClicked: Shell.nightLight = !Shell.nightLight
            }
        }
        // Everything offline, even apps you allowed (Ferrix's security
        // service): on a row of its own, red while on
        Tile {
            visible: Security.status.level !== undefined
            width: col.width; height: 42
            label: qsTr("Block all network")
            on: Security.offline
            danger: true
            sub: on ? qsTr("Everything is offline, even apps you allowed") : qsTr("Takes this computer offline, even apps you allowed")
            onClicked: Security.setOffline(!Security.offline)
        }

        // Wi-Fi: the four strongest networks, the one you're on first.
        // Without Wi-Fi, the wired network in the same space.
        Header { text: Network.wifiPresent ? qsTr("Wi-Fi") : qsTr("Network") }
        Item {
            width: parent.width
            height: 4 * 32 + 26
            Column {
                visible: Network.wifiPresent && Network.powered
                width: parent.width
                spacing: 2
                Repeater {
                    model: 4
                    delegate: Row30 {
                        required property int index
                        readonly property var net: index < Network.networks.length ? Network.networks[index] : null
                        visible: net !== null
                        here: net !== null && net.connected === true
                        Accessible.role: Accessible.Button
                        Accessible.name: net ? net.name + (tag.text ? ", " + tag.text : "") : ""
                        onClicked: if (net) { if (net.connected) Shell.openSettingsPage("network"); else Network.join(net.path) }
                        Bars { x: 8; anchors.verticalCenter: parent.verticalCenter; n: parent.net ? parent.net.bars : 0 }
                        Text {
                            x: 36; width: parent.width - 44 - tag.implicitWidth - 8
                            anchors.verticalCenter: parent.verticalCenter
                            elide: Text.ElideRight
                            text: parent.net ? parent.net.name : ""
                            color: panel.t.text; font.family: panel.t.font; font.pixelSize: Theme.fs(12.5)
                            font.weight: parent.here ? Font.DemiBold : Font.Normal
                        }
                        Text {
                            id: tag
                            anchors.right: parent.right; anchors.rightMargin: 8
                            anchors.verticalCenter: parent.verticalCenter
                            readonly property var n: parent.net
                            text: !n ? "" : Network.joining === n.path ? qsTr("Joining…") : n.connected ? qsTr("Connected")
                                : n.known ? qsTr("Saved") : n.type === "open" ? qsTr("Open") : ""
                            color: n && n.type === "open" && !n.connected && !n.known ? panel.t.danger : panel.t.muted
                            font.family: panel.t.font; font.pixelSize: Theme.fs(11)
                        }
                    }
                }
            }
            // Wi-Fi off, or nothing found yet
            Text {
                visible: Network.wifiPresent && (!Network.powered || Network.networks.length === 0)
                width: parent.width; height: 4 * 32
                horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                text: !Network.powered ? qsTr("Wi-Fi is off") : Network.scanning ? qsTr("Looking for networks…") : qsTr("No networks nearby")
                color: panel.t.muted; font.family: panel.t.font; font.pixelSize: Theme.fs(12)
            }
            // No Wi-Fi on this computer: the cable
            Row {
                visible: !Network.wifiPresent
                x: 8; y: 6
                spacing: 10
                Rectangle { anchors.verticalCenter: parent.verticalCenter; width: 8; height: 8; radius: 4
                            color: Network.wired.connected ? panel.t.okDot : panel.t.warnDot }
                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    Text { text: Network.wired.connected ? qsTr("Wired network") : qsTr("No network")
                           color: panel.t.text; font.family: panel.t.font; font.pixelSize: Theme.fs(13); font.weight: Font.Medium }
                    Text { text: Network.wired.connected ? qsTr("Connected · %1").arg(Network.wired.address || Network.wired.iface || "")
                                                         : qsTr("Plug in a cable to connect")
                           color: panel.t.muted; font.family: panel.t.font; font.pixelSize: Theme.fs(11) }
                }
            }
            // Why the last join failed, or the link to the page
            Link {
                anchors.bottom: parent.bottom
                width: parent.width; elide: Text.ElideRight
                text: Network.error !== "" ? Network.error : qsTr("Network settings…")
                color: Network.error !== "" ? panel.t.danger : (panel.glass ? "#FFFFFF" : panel.mono ? panel.t.text : panel.t.accent)
                onClicked: { Network.clearError(); Shell.openSettingsPage("network") }
            }
        }

        // Sound: the volume of the output in use, and where sound plays
        Header { visible: Audio.present; text: qsTr("Sound") }
        Row {
            visible: Audio.present
            width: parent.width
            spacing: 10
            readonly property var out: Audio.output
            readonly property bool muted: out.muted === true
            PathIcon {
                anchors.verticalCenter: parent.verticalCenter
                size: 17
                color: parent.muted ? panel.t.danger : panel.t.text
                path: parent.muted ? "M4 9.5h3.5L12 5.6v12.8L7.5 14.5H4z M16 9.5l5 5 M21 9.5l-5 5" : "M4 9.5h3.5L12 5.6v12.8L7.5 14.5H4z M16 9a4 4 0 0 1 0 6"
                Accessible.role: Accessible.Button
                Accessible.name: parent.muted ? qsTr("Unmute") : qsTr("Mute")
                MouseArea { anchors.fill: parent; anchors.margins: -5; onClicked: Audio.setMuted(Audio.output.id, !Audio.output.muted) }
            }
            Slider {
                width: parent.width - 27 - 44
                anchors.verticalCenter: parent.verticalCenter
                value: Math.min(100, parent.out.volume || 0)
                Accessible.name: qsTr("Volume")
                onMoved: (v) => Audio.setVolume(Audio.output.id, v)
            }
            Text { width: 34; anchors.verticalCenter: parent.verticalCenter; horizontalAlignment: Text.AlignRight
                   text: parent.muted ? qsTr("Off") : (parent.out.volume || 0) + "%"
                   color: panel.t.text; font.family: panel.t.font; font.pixelSize: Theme.fs(12) }
        }
        Column {
            visible: Audio.present
            width: parent.width
            spacing: 2
            Repeater {
                model: Audio.outputs.slice(0, 3)
                delegate: Row30 {
                    required property var modelData
                    here: modelData.current === true
                    Accessible.role: Accessible.RadioButton
                    Accessible.name: modelData.desc
                    Accessible.checked: here
                    onClicked: Audio.setDefault(modelData.id)
                    PathIcon {
                        x: 8; anchors.verticalCenter: parent.verticalCenter
                        size: 15; color: panel.t.text
                        path: modelData.kind === "headphones" || modelData.kind === "bluetooth" ? "M4 15v-3a8 8 0 0 1 16 0v3 M4 15h3v5H4z M17 15h3v5h-3z"
                            : modelData.kind === "hdmi" ? "M3 4h18v12H3z M8 20h8 M12 16v4"
                            : modelData.kind === "usb" ? "M12 3v14 M9 6l3-3 3 3 M7 11v2l5 3 M17 9v3l-5 3 M10 19a2 2 0 1 0 4 0 2 2 0 1 0-4 0"
                            : "M4 9.5h3.5L12 5.6v12.8L7.5 14.5H4z M16 9a4 4 0 0 1 0 6"
                    }
                    Text {
                        x: 33; width: parent.width - 41 - kindTag.implicitWidth - 8
                        anchors.verticalCenter: parent.verticalCenter
                        elide: Text.ElideRight
                        text: modelData.desc
                        color: panel.t.text; font.family: panel.t.font; font.pixelSize: Theme.fs(12.5)
                        font.weight: parent.here ? Font.DemiBold : Font.Normal
                    }
                    Text {
                        id: kindTag
                        anchors.right: parent.right; anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData.kind === "bluetooth" ? qsTr("Bluetooth") : modelData.kind === "hdmi" ? qsTr("HDMI") : modelData.kind === "usb" ? qsTr("USB") : ""
                        color: panel.t.muted; font.family: panel.t.font; font.pixelSize: Theme.fs(11)
                    }
                }
            }
            Link { text: qsTr("Sound settings…"); onClicked: Shell.openSettingsPage("sound") }
        }

        // Brightness, where the screen has a backlight
        Row {
            visible: Shell.brightness.present === true
            width: parent.width
            spacing: 10
            PathIcon { anchors.verticalCenter: parent.verticalCenter; size: 17; color: panel.t.text
                       path: "M12 8a4 4 0 1 0 0 8 4 4 0 1 0 0-8 M12 2v2 M12 20v2 M4.9 4.9l1.4 1.4 M17.7 17.7l1.4 1.4 M2 12h2 M20 12h2 M4.9 19.1l1.4-1.4 M17.7 6.3l1.4-1.4" }
            Slider {
                width: parent.width - 27 - 44
                anchors.verticalCenter: parent.verticalCenter
                value: Shell.brightness.percent || 0
                Accessible.name: qsTr("Brightness")
                onMoved: (v) => Shell.setBrightness(v)
            }
            Text { width: 34; anchors.verticalCenter: parent.verticalCenter; horizontalAlignment: Text.AlignRight
                   text: (Shell.brightness.percent || 0) + "%"; color: panel.t.text; font.family: panel.t.font; font.pixelSize: Theme.fs(12) }
        }

        Rectangle { width: parent.width; height: 1; color: panel.t.divider }

        // The look has its own panel
        Row30 {
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Look")
            onClicked: Shell.togglePanel("look")
            PathIcon { x: 8; anchors.verticalCenter: parent.verticalCenter; size: 15; color: panel.t.text
                       path: "M12 3a9 9 0 1 0 0 18c1 0 1.5-.7 1.5-1.5 0-.4-.2-.8-.4-1.1-.3-.3-.4-.7-.4-1.1 0-.8.7-1.5 1.5-1.5H16a5 5 0 0 0 5-5c0-4.4-4-8-9-8z M7.5 11h.01 M10.5 7.5h.01 M15 8h.01" }
            Text { x: 33; anchors.verticalCenter: parent.verticalCenter; text: qsTr("Look")
                   color: panel.t.text; font.family: panel.t.font; font.pixelSize: Theme.fs(12.5) }
            Text { anchors.right: chevron.left; anchors.rightMargin: 6; anchors.verticalCenter: parent.verticalCenter
                   text: Theme.displayName(Shell.themeName, Shell.dark); color: panel.t.muted; font.family: panel.t.font; font.pixelSize: Theme.fs(11.5) }
            PathIcon { id: chevron; anchors.right: parent.right; anchors.rightMargin: 6; anchors.verticalCenter: parent.verticalCenter
                       size: 13; color: panel.t.muted; path: "M9 5l7 7-7 7" }
        }

        // Lock, log out, restart and shut down are in the power menu (the top
        // bar's last button)
        Text {
            width: parent.width
            text: Shell.fullName + " · " + Shell.version + "\n" + qsTr("Graphics: ") + Shell.gpuName + (Shell.gpuAccelerated ? qsTr(" (accelerated)") : qsTr(" (software rendering)"))
            color: panel.t.muted; font.family: panel.t.font; font.pixelSize: Theme.fs(11)
            wrapMode: Text.Wrap
        }
    }
}
