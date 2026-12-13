import QtQuick
import QtQuick.Window
import Ferrix.Ui
import Ferrix.Shell

// Quick settings: Wi-Fi, Bluetooth, Do Not Disturb, Night light and Block
// all network as tiles; the Wi-Fi networks nearby; the volume and where sound plays;
// brightness where the screen has it; and a link to the look.
// Each list ends with a link to its Control Panel page.
// The panel keeps the same height while it is open: the network list always
// has four rows.
// Ferrix's VPN and hotspot (the security service, NetExtras) have tiles too.
// While the hotspot is on, the Wi-Fi list's space shows it instead (the card
// is busy being the hotspot): the code to scan, the password, who joined.
// The VPNs are listed under it; how many rows is settled while the panel is
// closed, so turning one on or off never changes the height.
Item {
    id: panel
    readonly property var t: Theme.t
    readonly property bool shown: Shell.openPanel === "quick"
    readonly property bool glass: t.style === "glass"
    readonly property bool mono: t.style === "mono"
    width: 360
    // No taller than the screen below the bar: with everything showing (VPN,
    // hotspot, sound, brightness) it can be; then the inside scrolls
    readonly property int roomH: Math.max(420, (Screen.height > 0 ? Screen.height : 1080) - Shell.barHeight - 16)
    height: Math.min(col.implicitHeight + 28, roomH)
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

    // ---- the VPN and the hotspot (NetExtras) ----
    readonly property string vpnIcon: "M12 3l8 3v6c0 4.5-3.4 8.3-8 9-4.6-.7-8-4.5-8-9V6z M10 11.5V10a2 2 0 0 1 4 0v1.5 M9 11.5h6v4H9z"
    readonly property string hotspotIcon: "M12 12h.01 M8.5 15.5a5 5 0 0 1 0-7 M15.5 8.5a5 5 0 0 1 0 7 M5.6 18.4a9 9 0 0 1 0-12.8 M18.4 5.6a9 9 0 0 1 0 12.8"
    readonly property var vpnList: NetExtras.present ? (NetExtras.vpn.list || []) : []
    readonly property string vpnState: NetExtras.vpn.state || "off"
    // Connected, or on its way (connecting, signing in, trying again)
    readonly property bool vpnActive: ["on", "connecting", "signin", "trying"].indexOf(vpnState) >= 0
    // The one the tile turns on: the one in use, else the last one used, else the first
    property string lastVpn: ""
    readonly property var vpnTarget: {
        const id = NetExtras.vpn.active || NetExtras.vpn.lastUsed || lastVpn
        for (let i = 0; i < vpnList.length; i++) if (vpnList[i].id === id) return vpnList[i]
        return vpnList.length > 0 ? vpnList[0] : null
    }
    function toggleVpn() {
        if (vpnActive) NetExtras.disconnectVpn()
        else if (vpnTarget) NetExtras.connectVpn(vpnTarget.id)
        else Shell.openSettingsPage("network/vpn")
    }
    // How many VPN rows: settled only while the panel is closed
    property int vpnRows: 0
    function relayout() { vpnRows = Math.min(3, vpnList.length) }
    Component.onCompleted: relayout()
    Connections { target: panel; function onShownChanged() { if (!panel.shown) panel.relayout() } }
    Connections {
        target: NetExtras
        function onChanged() {
            if (NetExtras.vpn.active) panel.lastVpn = NetExtras.vpn.active
            if (!panel.shown) panel.relayout()
        }
    }
    readonly property bool hotspotFace: NetExtras.present && NetExtras.hotspot.on === true
    function hotspotWhy(why) {
        // (short: the tile has room for about twenty letters; Control Panel says it in full)
        return why === "no-wifi" ? qsTr("No Wi-Fi card")
             : why === "no-ap" ? qsTr("Card can’t do it")
             : why === "offline" ? qsTr("Not online")
             : why === "only-wifi" ? qsTr("No other connection") : qsTr("Can’t start now")
    }
    function bytes(b) {
        return b >= 1e9 ? qsTr("%1 GB").arg((b / 1e9).toFixed(1)) : b >= 1e6 ? qsTr("%1 MB").arg(Math.round(b / 1e6)) : qsTr("%1 KB").arg(Math.max(1, Math.round(b / 1e3)))
    }

    component Tile: Rectangle {
        id: tile
        property string label
        property string sub
        property bool on: false
        property bool danger: false
        property bool available: true
        // A line icon (24-unit SVG path) before the words, as on the canvas boards
        property string icon: ""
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
        PathIcon {
            visible: tile.icon !== ""
            x: 11; anchors.verticalCenter: parent.verticalCenter
            size: 18; lineWidth: 2.1
            color: tile.on ? (panel.glass ? "#FFFFFF" : panel.t.onAccent) : panel.t.text
            path: tile.icon
        }
        Column {
            x: tile.icon !== "" ? 37 : 12; anchors.verticalCenter: parent.verticalCenter
            width: parent.width - x - 12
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

    Flickable {
        id: scroller
        anchors.fill: parent
        contentWidth: width
        contentHeight: col.implicitHeight + 28
        interactive: contentHeight > height
        boundsBehavior: Flickable.StopAtBounds
        clip: interactive
    Column {
        id: col
        x: 14; y: 14
        width: panel.width - 28
        spacing: 10

        Grid {
            columns: 2; columnSpacing: 8; rowSpacing: 8
            Tile {
                label: Network.wifiPresent ? qsTr("Wi-Fi") : qsTr("Network")
                icon: Network.wifiPresent ? "M2 9a15 15 0 0 1 20 0 M5 12.5a10 10 0 0 1 14 0 M8.5 16a5 5 0 0 1 7 0 M12 19.5h.01"
                                          : "M4 8h16v9H4z M8 17v-3 M12 17v-3 M16 17v-3 M9 8V5.5h6V8"
                on: Network.wifiPresent ? Network.powered : Network.wired.connected === true
                sub: !Network.wifiPresent ? (Network.wired.connected ? qsTr("Wired") : qsTr("No cable"))
                   : !Network.powered ? qsTr("Off")
                   : Network.current.name ? Network.current.name
                   : panel.hotspotFace ? qsTr("Used by the hotspot")
                   : Network.state === "connecting" ? qsTr("Joining…") : qsTr("Not connected")
                onClicked: Network.wifiPresent ? Network.setPowered(!Network.powered) : Shell.openSettingsPage("network")
            }
            // Ferrix's VPN: on and off for the one in use (or used last); the
            // list is further down
            Tile {
                visible: NetExtras.present
                readonly property string st: NetExtras.busy === "vpn-connect" && !panel.vpnActive ? "connecting" : panel.vpnState
                label: qsTr("VPN")
                icon: panel.vpnIcon
                // Red while the kill switch holds everything back
                on: panel.vpnActive || st === "blocked" || NetExtras.vpn.blocked === true
                danger: !panel.vpnActive && (st === "blocked" || NetExtras.vpn.blocked === true)
                sub: panel.vpnList.length === 0 ? qsTr("None yet")
                   : st === "on" ? (panel.vpnTarget ? panel.vpnTarget.name : qsTr("On"))
                   : st === "connecting" ? qsTr("Connecting…")
                   : st === "signin" ? qsTr("Waiting for you to sign in")
                   : st === "trying" ? qsTr("Trying again…")
                   : danger ? qsTr("Internet blocked")
                   : st === "failed" ? qsTr("Didn’t connect")
                   : qsTr("Off")
                Accessible.description: panel.vpnTarget ? panel.vpnTarget.name : ""
                onClicked: panel.toggleVpn()
            }
            Tile {
                label: qsTr("Bluetooth")
                icon: "M7 7l10 10-5 4V3l5 4L7 17"
                available: Bluetooth.present
                on: Bluetooth.present && Bluetooth.powered
                sub: !Bluetooth.present ? qsTr("Not on this computer") : !Bluetooth.powered ? qsTr("Off")
                   : panel.connectedBt ? panel.connectedBt.name : qsTr("On")
                onClicked: Bluetooth.present ? Bluetooth.setPowered(!Bluetooth.powered) : Shell.openSettingsPage("bluetooth")
            }
            // The hotspot: how many devices joined; dimmed with the reason
            // when it can't start
            Tile {
                visible: NetExtras.present
                readonly property var h: NetExtras.hotspot
                readonly property int n: (h.devices || []).length
                label: qsTr("Hotspot")
                icon: panel.hotspotIcon
                on: h.on === true
                available: h.on === true || h.canStart !== false
                sub: NetExtras.busy === "hotspot-on" ? qsTr("Starting…")
                   : NetExtras.busy === "hotspot-off" ? qsTr("Turning off…")
                   : h.on === true ? (n === 0 ? qsTr("No devices yet") : n === 1 ? qsTr("1 device") : qsTr("%1 devices").arg(n))
                   : h.canStart === false ? panel.hotspotWhy(h.why)
                   : qsTr("Off")
                onClicked: h.on === true ? NetExtras.hotspotOff() : h.canStart !== false ? NetExtras.hotspotOn() : Shell.openSettingsPage("network/hotspot")
            }
            Tile {
                label: qsTr("Do Not Disturb")
                icon: "M20 14.5A8 8 0 0 1 9.5 4a8 8 0 1 0 10.5 10.5z"
                on: Notifications.doNotDisturb
                // On by itself (the schedule, sharing the screen…) shows too
                sub: on ? qsTr("Banners wait")
                   : Notifications.quietReason === "schedule" ? qsTr("Until %1").arg(Say.digits(Notifications.settings.to))
                   : Notifications.quiet ? qsTr("On by itself") : qsTr("Off")
                onClicked: Notifications.doNotDisturb = !Notifications.doNotDisturb
            }
            // Warmer colours in the evening (wlsunset)
            Tile {
                label: qsTr("Night light")
                icon: "M12 3v2 M12 19v2 M5 12H3 M21 12h-2 M12 8a4 4 0 1 0 0 8a4 4 0 1 0 0-8z"
                on: Shell.nightLight
                sub: on ? qsTr("On") : qsTr("Off")
                onClicked: Shell.nightLight = !Shell.nightLight
            }
            // Nearby Share: who may send you files. A click switches between
            // off and devices you know; everyone (10 minutes, with a code) is
            // chosen in Nearby Share itself, where the code shows
            Tile {
                readonly property var st: Nearby.status
                readonly property string mode: st.mode || "known"
                label: qsTr("Nearby Share")
                icon: "M4 9h13 M14 5.5L17.5 9 14 12.5 M20 15H7 M10 11.5L6.5 15l3.5 3.5"
                on: mode !== "off" && st.listening === true
                sub: mode === "off" ? qsTr("Off")
                   : mode === "everyone" ? qsTr("Everyone · %1 min").arg(Math.max(1, Math.ceil(((st.everyoneUntil || 0) - Date.now() / 1000) / 60)))
                   : st.listening ? qsTr("Devices you know")
                   : (st.network && st.network.id && !st.network.trusted) ? qsTr("Shut on this network") : qsTr("Devices you know")
                onClicked: Nearby.setMode(mode === "off" ? "known" : "off")
            }
            // Cast: opens the Cast panel (what to show, which TV); rose while casting
            Tile {
                readonly property var live: Cast.sessions.filter(s => s.phase !== "ended" && s.phase !== "not-proven")
                label: qsTr("Cast")
                icon: "M3 5h18v12H3z M8 21h8 M12 17v4 M10 8.5l5 2.5-5 2.5z"   // Ferrix's own (TV and play), not Google's Cast symbol
                on: live.length > 0
                sub: live.length > 1 ? qsTr("%n screens", "", live.length) : live.length === 1 ? live[0].screenName : qsTr("Show on a TV")
                onClicked: Shell.togglePanel("cast")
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
        // (While the hotspot is on, the hotspot in this space; below.)
        Header { text: panel.hotspotFace ? qsTr("Hotspot · %1").arg(NetExtras.hotspot.ssid || "") : Network.wifiPresent ? qsTr("Wi-Fi") : qsTr("Network") }
        Item {
            visible: !panel.hotspotFace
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
        // The hotspot, in the Wi-Fi list's space (the same height): the code
        // phones scan, the password, the band and what it shares, who joined
        Item {
            id: hotFace
            visible: panel.hotspotFace
            width: parent.width
            height: 4 * 32 + 26
            readonly property var h: NetExtras.hotspot
            readonly property var devices: h.devices || []
            readonly property int more: Math.max(0, devices.length - 2)
            Row {
                id: hotTop
                x: 8
                width: parent.width - 8
                spacing: 12
                // Black on white in every theme: scanners need it
                Rectangle {
                    width: 66; height: 66
                    color: "#FFFFFF"
                    radius: panel.t.popRadius > 0 ? 4 : 0
                    border.width: panel.mono || panel.t.style === "gray" || panel.t.style === "unix" ? 1 : 0
                    border.color: "#000000"
                    QrCode {
                        anchors.fill: parent; anchors.margins: 3
                        // (re-read whenever the hotspot changes: name or password)
                        text: hotFace.visible && hotFace.h.password !== undefined ? NetExtras.joinCode() : ""
                        dark: "#000000"; light: "#FFFFFF"; quiet: 0
                        Accessible.role: Accessible.Graphic
                        Accessible.name: qsTr("Code to scan to join the hotspot")
                    }
                }
                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - 66 - 12
                    spacing: 3
                    Text {
                        width: parent.width; elide: Text.ElideRight
                        text: hotFace.h.password || ""
                        color: panel.t.text; font.family: panel.t.monoFont || "JetBrains Mono"; font.pixelSize: Theme.fs(12.5)
                        Accessible.name: qsTr("Password: %1").arg(text)
                    }
                    Text {
                        width: parent.width; wrapMode: Text.Wrap; maximumLineCount: 2; elide: Text.ElideRight
                        text: qsTr("%1 GHz").arg(hotFace.h.band || "2.4")
                              + (hotFace.h.uplink && hotFace.h.uplink.name ? qsTr(" · sharing %1").arg(hotFace.h.uplink.name) : "")
                              + ((hotFace.h.shared || 0) > 0 ? qsTr(" · %1 so far").arg(panel.bytes(hotFace.h.shared)) : "")
                        color: panel.t.muted; font.family: panel.t.font; font.pixelSize: Theme.fs(11.5)
                    }
                }
            }
            // Who joined: two rows, the rest counted in the link
            Column {
                y: hotTop.height + 4
                width: parent.width
                spacing: 2
                Repeater {
                    model: hotFace.devices.slice(0, 2)
                    delegate: Row30 {
                        required property var modelData
                        height: 28
                        readonly property string name: (modelData.name || "").replace(/-/g, " ")
                        // A random ("private") hardware address has the locally administered bit set
                        readonly property bool privateMac: (parseInt((modelData.mac || "00").substr(0, 2), 16) & 2) === 2
                        readonly property real age: Date.now() / 1000 - (modelData.since || 0)
                        readonly property bool fresh: age >= 0 && age < 90
                        Accessible.role: Accessible.Button
                        Accessible.name: devName.text + ", " + devTag.text
                        onClicked: Shell.openSettingsPage("network/hotspot")
                        PathIcon {
                            x: 8; anchors.verticalCenter: parent.verticalCenter
                            size: 15; color: panel.t.text
                            path: /phone|pixel|galaxy|android/i.test(parent.name) ? "M8 3h8v18H8z M11.5 18h1"
                                : /ipad|tab/i.test(parent.name) ? "M5 3h14v18H5z M11.5 18h1"
                                : "M5 5h14v10H5z M2.5 18.5h19"
                        }
                        Text {
                            id: devName
                            x: 33; width: parent.width - 41 - devTag.implicitWidth - 8
                            anchors.verticalCenter: parent.verticalCenter
                            elide: Text.ElideRight
                            text: parent.name !== "" ? parent.name : parent.privateMac ? qsTr("A device with a private address") : qsTr("A device without a name")
                            color: panel.t.text; font.family: panel.t.font; font.pixelSize: Theme.fs(12.5)
                        }
                        Text {
                            id: devTag
                            anchors.right: parent.right; anchors.rightMargin: 8
                            anchors.verticalCenter: parent.verticalCenter
                            text: modelData.blocked ? qsTr("Blocked") : parent.fresh ? qsTr("just joined") : panel.bytes(modelData.bytes || 0)
                            color: panel.t.muted; font.family: panel.t.font; font.pixelSize: Theme.fs(11)
                        }
                    }
                }
            }
            Text {
                visible: hotFace.devices.length === 0
                x: 8; y: hotTop.height + 4
                width: parent.width - 16; height: 2 * 28 + 2
                verticalAlignment: Text.AlignVCenter; wrapMode: Text.Wrap
                text: qsTr("No devices yet. A phone can scan the code to join.")
                color: panel.t.muted; font.family: panel.t.font; font.pixelSize: Theme.fs(12)
            }
            Link {
                anchors.bottom: parent.bottom
                width: parent.width; elide: Text.ElideRight
                readonly property string problem: hotFace.h.error || NetExtras.error || ""
                text: problem !== "" ? problem : (hotFace.more > 0 ? qsTr("%n more · ", "", hotFace.more) : "") + qsTr("Hotspot settings…")
                color: problem !== "" ? panel.t.danger : (panel.glass ? "#FFFFFF" : panel.mono ? panel.t.text : panel.t.accent)
                onClicked: { NetExtras.clearError(); Shell.openSettingsPage("network/hotspot") }
            }
        }

        // The VPNs: a click connects one, or disconnects the one in use.
        // Up to three rows, settled while the panel is closed (vpnRows)
        Header { visible: panel.vpnRows > 0; text: qsTr("VPN") }
        Column {
            visible: panel.vpnRows > 0
            width: parent.width
            spacing: 2
            Repeater {
                model: panel.vpnRows
                delegate: Row30 {
                    required property int index
                    readonly property var vpn: index < panel.vpnList.length ? panel.vpnList[index] : null
                    readonly property bool active: vpn !== null && vpn.id === NetExtras.vpn.active && panel.vpnActive
                    opacity: vpn !== null ? 1 : 0
                    here: active
                    Accessible.role: Accessible.Button
                    Accessible.name: vpn ? vpn.name + ", " + vpnTag.text : ""
                    onClicked: if (vpn) { if (active) NetExtras.disconnectVpn(); else NetExtras.connectVpn(vpn.id) }
                    PathIcon {
                        x: 8; anchors.verticalCenter: parent.verticalCenter
                        size: 15; color: panel.t.text
                        lineWidth: parent.active && panel.vpnState === "on" ? 2.4 : 1.8
                        path: parent.active && panel.vpnState === "on" ? "M5 12.5l4.5 4.5L19 7.5" : panel.vpnIcon
                    }
                    Text {
                        x: 33; width: parent.width - 41 - vpnTag.implicitWidth - 8
                        anchors.verticalCenter: parent.verticalCenter
                        elide: Text.ElideRight
                        text: parent.vpn ? parent.vpn.name : ""
                        color: panel.t.text; font.family: panel.t.font; font.pixelSize: Theme.fs(12.5)
                        font.weight: parent.here ? Font.DemiBold : Font.Normal
                    }
                    Text {
                        id: vpnTag
                        anchors.right: parent.right; anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        readonly property var v: parent.vpn
                        readonly property bool failed: v !== null && v.id === NetExtras.vpn.active && panel.vpnState === "failed"
                        text: !v ? "" : parent.active ? (panel.vpnState === "on" ? qsTr("Connected") : panel.vpnState === "signin" ? qsTr("Signing in…")
                                                         : panel.vpnState === "trying" ? qsTr("Trying again…") : qsTr("Connecting…"))
                            : failed ? qsTr("Didn’t connect")
                            : v.kind === "openvpn" ? qsTr("OpenVPN") : qsTr("WireGuard")
                        color: failed ? panel.t.danger : panel.t.muted; font.family: panel.t.font; font.pixelSize: Theme.fs(11)
                    }
                }
            }
            Link {
                width: parent.width; elide: Text.ElideRight
                readonly property int more: Math.max(0, panel.vpnList.length - panel.vpnRows)
                readonly property string problem: NetExtras.error !== "" ? NetExtras.error : panel.vpnState === "failed" ? (NetExtras.vpn.error || "") : ""
                text: problem !== "" ? problem : (more > 0 ? qsTr("%n more · ", "", more) : "") + qsTr("VPN settings…")
                color: problem !== "" ? panel.t.danger : (panel.glass ? "#FFFFFF" : panel.mono ? panel.t.text : panel.t.accent)
                onClicked: { NetExtras.clearError(); Shell.openSettingsPage("network/vpn") }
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
                   text: parent.muted ? qsTr("Off") : Say.digits((parent.out.volume || 0) + "%")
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
                   text: Say.digits((Shell.brightness.percent || 0) + "%"); color: panel.t.text; font.family: panel.t.font; font.pixelSize: Theme.fs(12) }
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
    ScrollBar { flickable: scroller; anchors.right: parent.right; anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.margins: 3 }
}
