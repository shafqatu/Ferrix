import QtQuick
import QtQuick.Shapes
import Ferrix.Ui
import Ferrix.ControlPanel
import "Paint.js" as Paint

// Control Panel › Software: installed apps, which app opens what, and what
// starts when you log in. At the top, your apps as a wall of icons, biggest
// first, each with its size, and how much room they take; then what opens
// each kind of file, as "opens with" tiles; then every app, with its
// uninstall, and the apps that start when you log in.
Column {
    id: page
    property var host
    spacing: 14
    readonly property var t: Theme.t
    readonly property var c: Theme.c
    readonly property color hueColor: "#0EA5E9"
    readonly property var hue: Paint.hue(hueColor, t, c)
    readonly property var apps: Software.apps
    readonly property var bySize: apps.slice().sort((a, b) => (b.bytes || 0) - (a.bytes || 0))
    readonly property real biggest: bySize.length ? Math.max(1, bySize[0].bytes || 0) : 1
    readonly property real totalBytes: apps.reduce((n, a) => n + Math.max(0, a.bytes || 0), 0)
    readonly property real ferrixBytes: apps.filter((a) => a.builtIn).reduce((n, a) => n + Math.max(0, a.bytes || 0), 0)
    readonly property int ferrixCount: apps.filter((a) => a.builtIn).length

    function humanSize(bytes) {
        if (!(bytes > 0)) return ""
        const units = ["B", "kB", "MB", "GB", "TB"]
        let v = bytes, i = 0
        while (v >= 1000 && i < units.length - 1) { v /= 1000; ++i }
        return (v < 10 && i > 0 ? v.toFixed(1) : Math.round(v)) + " " + units[i]
    }
    // Icons for the startup list: by the entry's app id, else its own
    function iconFor(id) { const a = apps.find((x) => x.id === id); return a ? a.icon : "" }

    readonly property var kinds: ({
        web: "M12 3a9 9 0 1 0 0 18a9 9 0 1 0 0-18z M3 12h18 M12 3c2.5 2.5 3.5 5.5 3.5 9s-1 6.5-3.5 9 M12 3c-2.5 2.5-3.5 5.5-3.5 9s1 6.5 3.5 9",
        text: "M7 3h7l4 4v14H7z M14 3v4h4 M10 12h5 M10 16h5",
        folders: "M3 7a2 2 0 0 1 2-2h4l2 2h8a2 2 0 0 1 2 2v8a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z",
        images: "M4 5h16v14H4z M4 16l5-5 4 4 3-3 4 4 M15.5 8.5h.01",
        pdf: "M7 3h7l4 4v14H7z M14 3v4h4 M9.5 12.5h5 M9.5 16h3",
        music: "M9 18V5l11-2v13 M9 18a3 3 0 1 1-6 0a3 3 0 1 1 6 0z M20 16a3 3 0 1 1-6 0a3 3 0 1 1 6 0z",
        video: "M4 6h16v12H4z M10 9.5v5l4.5-2.5z",
        mail: "M3 6h18v12H3z M3 7l9 6 9-6" })

    component Glyph: Shape {
        property string d
        property color ink
        property real px: 18
        property real stroke: 2
        width: px; height: px
        preferredRendererType: Shape.CurveRenderer
        ShapePath { scale: Qt.size(px / 24, px / 24); strokeColor: ink; strokeWidth: stroke; fillColor: "transparent"; capStyle: ShapePath.RoundCap; joinStyle: ShapePath.RoundJoin; PathSvg { path: d } }
    }
    component Pill: Rectangle {
        id: pill
        property string text
        property color tone: page.c.muted
        width: pillText.implicitWidth + 16; height: 20
        radius: page.c.square ? 0 : 10
        color: page.c.mono ? page.c.bg : Paint.alpha(tone, 0.12)
        border.width: page.c.mono ? 1 : 0; border.color: page.c.text
        Text { id: pillText; anchors.centerIn: parent; text: pill.text; color: page.c.text; font.family: page.t.font; font.pixelSize: Theme.fs(11); font.weight: Font.Medium }
    }
    component CardHead: Item {
        id: head
        property string title
        property string sub
        property string d
        default property alias trailing: headSlot.data
        width: parent ? parent.width : 0; height: 54
        Rectangle {
            id: headIcon
            x: 16; anchors.verticalCenter: parent.verticalCenter
            width: 30; height: 30; radius: page.c.square ? 0 : 8
            color: page.c.mono ? page.c.bg : page.hue.soft
            border.width: page.c.mono ? 1 : 0; border.color: page.c.text
            Glyph { anchors.centerIn: parent; px: 17; d: head.d; ink: page.hue.ink }
        }
        Column {
            anchors.left: headIcon.right; anchors.leftMargin: 11; anchors.verticalCenter: parent.verticalCenter
            anchors.right: headSlot.left; anchors.rightMargin: 12
            Text { text: head.title; color: page.c.text; font.family: page.t.font; font.pixelSize: Theme.fs(13.5); font.weight: Font.DemiBold; Accessible.role: Accessible.Heading; Accessible.name: text }
            Text { visible: head.sub !== ""; width: parent.width; elide: Text.ElideRight; text: head.sub; color: page.c.muted; font.family: page.t.font; font.pixelSize: Theme.fs(11.5) }
        }
        Row { id: headSlot; anchors.right: parent.right; anchors.rightMargin: 16; anchors.verticalCenter: parent.verticalCenter; spacing: 8 }
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: page.c.divider }
    }

    // ---- Your apps, as a wall ------------------------------------------------------
    PageHero {
        id: hero
        width: parent.width
        hue: page.hueColor
        padding: 18
        Column {
            width: parent.width
            spacing: 14
            Item {
                width: parent.width
                height: Math.max(heroTitle.implicitHeight, sizes.height)
                Column {
                    id: heroTitle
                    width: parent.width - sizes.width - 20
                    spacing: 2
                    Text { text: qsTr("YOUR APPS"); color: page.hue.ink; font.family: page.t.font; font.pixelSize: Theme.fs(10.5); font.weight: Font.Bold; font.letterSpacing: 0.8 }
                    Text {
                        text: Software.ready ? (page.apps.length === 1 ? qsTr("1 app") : qsTr("%1 apps").arg(page.apps.length)) : qsTr("Looking for apps…")
                        color: page.c.text; font.family: page.t.font; font.pixelSize: Theme.fs(20); font.weight: Font.DemiBold
                    }
                    Text {
                        width: parent.width; wrapMode: Text.Wrap
                        visible: Software.ready
                        text: qsTr("%1 came with Ferrix, %2 added by you").arg(page.ferrixCount).arg(page.apps.length - page.ferrixCount)
                        color: page.c.muted; font.family: page.t.font; font.pixelSize: Theme.fs(12)
                    }
                }
                // How much room they take
                Column {
                    id: sizes
                    visible: page.totalBytes > 0
                    anchors.right: parent.right
                    width: 250
                    spacing: 6
                    Row {
                        anchors.right: parent.right
                        spacing: 6
                        Text { anchors.baseline: totalText.baseline; text: qsTr("In all"); color: page.c.muted; font.family: page.t.font; font.pixelSize: Theme.fs(11.5) }
                        Text { id: totalText; text: page.humanSize(page.totalBytes); color: page.c.text; font.family: page.t.font; font.pixelSize: Theme.fs(16); font.weight: Font.DemiBold }
                    }
                    Rectangle {
                        width: parent.width; height: 8
                        radius: page.c.square ? 0 : 4
                        color: page.c.mono ? page.c.bg : Paint.alpha(page.hueColor, 0.35)
                        border.width: page.c.mono ? 1 : 0; border.color: page.c.text
                        clip: true
                        Rectangle { width: page.totalBytes > 0 ? parent.width * page.ferrixBytes / page.totalBytes : 0; height: parent.height; radius: parent.radius; color: page.c.mono ? page.c.text : page.hue.mid }
                        Accessible.role: Accessible.Graphic
                        Accessible.name: qsTr("Ferrix’s apps %1, yours %2").arg(page.humanSize(page.ferrixBytes)).arg(page.humanSize(page.totalBytes - page.ferrixBytes))
                    }
                    Row {
                        anchors.right: parent.right
                        spacing: 12
                        Repeater {
                            model: [{ label: qsTr("Ferrix’s %1").arg(page.humanSize(page.ferrixBytes) || "0 B"), solid: true },
                                    { label: qsTr("Yours %1").arg(page.humanSize(page.totalBytes - page.ferrixBytes) || "0 B"), solid: false }]
                            delegate: Row {
                                required property var modelData
                                spacing: 5
                                Rectangle {
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 8; height: 8; radius: page.c.square ? 0 : 2
                                    color: page.c.mono ? (modelData.solid ? page.c.text : page.c.bg) : modelData.solid ? page.hue.mid : Paint.alpha(page.hueColor, 0.35)
                                    border.width: page.c.mono ? 1 : 0; border.color: page.c.text
                                }
                                Text { text: modelData.label; color: page.c.muted; font.family: page.t.font; font.pixelSize: Theme.fs(11) }
                            }
                        }
                    }
                }
            }
            // The wall: biggest first, with sizes
            Grid {
                id: wall
                readonly property int tileW: 82
                width: parent.width
                columns: Math.max(4, Math.floor((width + 8) / (tileW + 8)))
                spacing: 8
                readonly property int shown: Math.min(page.bySize.length, columns * 2 - (page.bySize.length > columns * 2 ? 1 : 0))
                Repeater {
                    model: page.bySize.slice(0, wall.shown)
                    delegate: Rectangle {
                        id: tile
                        required property var modelData
                        width: (wall.width - (wall.columns - 1) * wall.spacing) / wall.columns
                        height: 98
                        radius: page.c.itemRadius
                        color: page.c.mono ? page.c.bg : page.c.card
                        border.width: 1; border.color: page.c.mono ? page.c.text : page.hue.line
                        Accessible.role: Accessible.StaticText
                        Accessible.name: tile.modelData.name + (tile.modelData.size ? ", " + tile.modelData.size : "")
                        AppIcon {
                            anchors.horizontalCenter: parent.horizontalCenter
                            y: 10
                            size: 38
                            appId: tile.modelData.id
                            icon: tile.modelData.icon || ""
                        }
                        Text {
                            x: 6; y: 52; width: parent.width - 12
                            horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight
                            text: tile.modelData.name
                            color: page.c.text; font.family: page.t.font; font.pixelSize: Theme.fs(11); font.weight: Font.Medium
                        }
                        Text {
                            x: 6; y: 67; width: parent.width - 12
                            horizontalAlignment: Text.AlignHCenter
                            text: tile.modelData.size || "–"
                            color: page.c.muted; font.family: page.t.font; font.pixelSize: Theme.fs(10)
                        }
                        // Its size against the biggest
                        Rectangle {
                            x: 10; y: parent.height - 11
                            width: parent.width - 20; height: 3; radius: page.c.square ? 0 : 1.5
                            color: page.c.mono ? page.c.bg : Paint.alpha(page.c.text, 0.08)
                            border.width: page.c.mono ? 1 : 0; border.color: page.c.text
                            Rectangle { width: parent.width * Math.max(0, tile.modelData.bytes || 0) / page.biggest; height: parent.height; radius: parent.radius; color: page.c.mono ? page.c.text : page.hue.mid }
                        }
                    }
                }
                Rectangle {
                    visible: page.bySize.length > wall.shown
                    width: (wall.width - (wall.columns - 1) * wall.spacing) / wall.columns
                    height: 98
                    radius: page.c.itemRadius
                    color: moreMouse.containsMouse && !page.c.mono ? page.hue.soft : "transparent"
                    border.width: 1; border.color: page.c.mono ? page.c.text : page.hue.line
                    Column {
                        anchors.centerIn: parent
                        Text { anchors.horizontalCenter: parent.horizontalCenter; text: "+" + (page.bySize.length - wall.shown); color: page.hue.ink; font.family: page.t.font; font.pixelSize: Theme.fs(18); font.weight: Font.DemiBold }
                        Text { anchors.horizontalCenter: parent.horizontalCenter; text: qsTr("more"); color: page.c.muted; font.family: page.t.font; font.pixelSize: Theme.fs(11) }
                    }
                    MouseArea { id: moreMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: if (page.host) page.host.scrollToItem(appsCard) }
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("All %1 apps").arg(page.apps.length)
                }
            }
        }
    }

    // ---- Getting apps ---------------------------------------------------------------
    Card {
        width: parent.width
        padding: 14
        Item {
            width: parent.width
            height: Math.max(storeTexts.implicitHeight, 40)
            FxIcon {
                id: storeIcon
                anchors.verticalCenter: parent.verticalCenter
                size: 40
                iconId: "software"
                Rectangle {
                    visible: !storeIcon.available
                    anchors.fill: parent; radius: page.c.square ? 0 : 10
                    color: page.c.mono ? page.c.bg : page.hue.soft
                    border.width: page.c.mono ? 1 : 0; border.color: page.c.text
                    Glyph { anchors.centerIn: parent; px: 22; d: "M5 8h14l-1 12H6z M9 8V6a3 3 0 0 1 6 0v2"; ink: page.hue.ink }
                }
            }
            Column {
                id: storeTexts
                anchors.left: storeIcon.right; anchors.leftMargin: 14
                anchors.right: storeButton.left; anchors.rightMargin: 16
                anchors.verticalCenter: parent.verticalCenter
                spacing: 2
                Text { text: qsTr("Get apps from Software"); color: page.c.text; font.family: page.t.font; font.pixelSize: Theme.fs(13.5); font.weight: Font.DemiBold }
                Text {
                    width: parent.width; wrapMode: Text.Wrap
                    text: qsTr("Software, the app store, is designed next: verified apps that run sealed off from your files unless you allow more. Until then, drag a downloaded software package onto Applications in Files to install it.")
                    color: page.c.muted; font.family: page.t.font; font.pixelSize: Theme.fs(12)
                }
            }
            PushButton { id: storeButton; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; text: qsTr("Open Software"); primary: true; enabled: false }
        }
    }

    // ---- Opens with --------------------------------------------------------------------
    Card {
        width: parent.width
        CardHead { title: qsTr("Default apps"); sub: qsTr("Which app opens each kind of file"); d: "M5 12h14 M13 6l6 6l-6 6" }
        Grid {
            id: opens
            x: 14
            width: parent.width - 28
            topPadding: 14; bottomPadding: 14
            columns: width > 640 ? 4 : 2
            spacing: 10
            Repeater {
                model: Software.defaults
                delegate: Rectangle {
                    id: kind
                    required property var modelData
                    readonly property var chosen: modelData.options.find((o) => o.value === modelData.current)
                    width: (opens.width - (opens.columns - 1) * opens.spacing) / opens.columns
                    height: 134
                    radius: page.c.itemRadius
                    color: page.c.mono ? page.c.bg : Paint.alpha(page.c.text, 0.025)
                    border.width: 1; border.color: page.c.mono ? page.c.text : page.c.divider
                    // The kind of file → the app that opens it
                    Row {
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: 12
                        spacing: 8
                        Rectangle {
                            anchors.verticalCenter: parent.verticalCenter
                            width: 36; height: 36; radius: page.c.square ? 0 : 18
                            color: page.c.mono ? page.c.bg : page.hue.soft
                            border.width: page.c.mono ? 1 : 0; border.color: page.c.text
                            Glyph { anchors.centerIn: parent; px: 19; d: page.kinds[kind.modelData.id] || page.kinds.text; ink: page.hue.ink }
                        }
                        Glyph { anchors.verticalCenter: parent.verticalCenter; px: 14; stroke: 2.2; d: "M5 12h14 M13 6l6 6l-6 6"; ink: page.c.muted }
                        Item {
                            anchors.verticalCenter: parent.verticalCenter
                            width: 36; height: 36
                            AppIcon {
                                anchors.fill: parent
                                visible: kind.modelData.current !== ""
                                size: 36
                                appId: kind.modelData.current
                                icon: kind.modelData.currentIcon || ""
                            }
                            Rectangle {
                                visible: kind.modelData.current === ""
                                anchors.fill: parent; radius: page.c.square ? 0 : 9
                                color: "transparent"; border.width: 1.5; border.color: page.c.divider
                                Text { anchors.centerIn: parent; text: "?"; color: page.c.muted; font.family: page.t.font; font.pixelSize: Theme.fs(15); font.weight: Font.DemiBold }
                            }
                        }
                    }
                    Text {
                        x: 10; y: 58; width: parent.width - 20
                        horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight
                        text: kind.modelData.label
                        color: page.c.text; font.family: page.t.font; font.pixelSize: Theme.fs(12); font.weight: Font.DemiBold
                    }
                    Dropdown {
                        x: 10; y: 86
                        width: parent.width - 20
                        fontSize: 11
                        menu: page.host ? page.host.menu : null
                        enabled: kind.modelData.options.length > 0
                        options: kind.modelData.options
                        current: kind.modelData.current
                        text: kind.modelData.options.length ? labelFor(current) || qsTr("Nothing chosen") : qsTr("No app installed")
                        onPicked: (v) => { const why = Software.setDefault(kind.modelData.id, v); if (why) page.host.toast(why) }
                        Accessible.name: kind.modelData.label + ": " + text
                    }
                }
            }
        }
    }

    // ---- Every app -----------------------------------------------------------------------
    Card {
        id: appsCard
        width: parent.width
        CardHead {
            title: Software.ready ? qsTr("Installed apps (%1)").arg(Software.apps.length) : qsTr("Installed apps")
            sub: qsTr("Apps that came with Ferrix stay; the rest can be uninstalled")
            d: "M4 4h7v7H4z M13 4h7v7h-7z M4 13h7v7H4z M13 13h7v7h-7z"
        }
        Repeater {
            model: Software.apps
            delegate: Item {
                id: app
                required property var modelData
                required property int index
                width: appsCard.width
                height: Math.max(54, appTexts.implicitHeight + 16)
                AppIcon {
                    id: appIcon
                    x: 16; anchors.verticalCenter: parent.verticalCenter
                    size: 32
                    appId: app.modelData.id
                    icon: app.modelData.icon || ""
                }
                Column {
                    id: appTexts
                    x: 60; anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - x - 16 - 400
                    Text { width: parent.width; elide: Text.ElideRight; text: app.modelData.name; color: page.c.text; font.family: page.t.font; font.pixelSize: Theme.fs(13); font.weight: Font.Medium }
                    Text { visible: text !== ""; width: parent.width; elide: Text.ElideRight; text: app.modelData.comment; color: page.c.muted; font.family: page.t.font; font.pixelSize: Theme.fs(11.5) }
                }
                Text {
                    x: parent.width - 16 - 400; anchors.verticalCenter: parent.verticalCenter
                    width: 150
                    elide: Text.ElideRight
                    text: app.modelData.kind
                    color: page.c.muted
                    font.family: page.t.font; font.pixelSize: Theme.fs(11.5)
                }
                // Its size, and a bar against the biggest
                Column {
                    x: parent.width - 16 - 240; anchors.verticalCenter: parent.verticalCenter
                    width: 110
                    spacing: 4
                    Text { width: parent.width; horizontalAlignment: Text.AlignRight; text: app.modelData.size; color: page.c.text; font.family: page.t.font; font.pixelSize: Theme.fs(11.5) }
                    Rectangle {
                        visible: (app.modelData.bytes || 0) > 0
                        anchors.right: parent.right
                        width: 70; height: 3; radius: page.c.square ? 0 : 1.5
                        color: page.c.mono ? page.c.bg : Paint.alpha(page.c.text, 0.08)
                        border.width: page.c.mono ? 1 : 0; border.color: page.c.text
                        Rectangle { anchors.right: parent.right; width: parent.width * Math.max(0, app.modelData.bytes || 0) / page.biggest; height: parent.height; radius: parent.radius; color: page.c.mono ? page.c.text : page.hue.mid }
                    }
                }
                // Apps that came with Ferrix stay; the rest can go (the shell's dialog asks)
                PushButton {
                    visible: !app.modelData.builtIn
                    anchors.right: parent.right; anchors.rightMargin: 16; anchors.verticalCenter: parent.verticalCenter
                    implicitHeight: 28; fontSize: 12
                    text: qsTr("Uninstall…")
                    onClicked: { const why = ControlPanel.uninstall(app.modelData.id); if (why) page.host.toast(why) }
                }
                Pill {
                    visible: app.modelData.builtIn
                    anchors.right: parent.right; anchors.rightMargin: 16; anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Part of Ferrix")
                    tone: page.hueColor
                }
                Rectangle { visible: app.index < Software.apps.length - 1; x: 60; anchors.bottom: parent.bottom; width: parent.width - 60; height: 1; color: page.c.divider }
            }
        }
        Rectangle { width: parent.width; height: 1; color: page.c.divider }
        Text {
            x: 16; width: parent.width - 32
            topPadding: 10; bottomPadding: 12
            wrapMode: Text.Wrap
            text: qsTr("You can also drag an app from the dock, the launcher or Applications in Files onto the Trash. Sizes are of what each app came in.")
            color: page.c.muted
            font.family: page.t.font; font.pixelSize: Theme.fs(12)
        }
    }

    // ---- Starting with you -------------------------------------------------------------
    Card {
        width: parent.width
        CardHead {
            title: qsTr("Start when you log in")
            sub: Software.startup.length === 0 ? "" : qsTr("%1 of %2 on").arg(Software.startup.filter((s) => s.on).length).arg(Software.startup.length)
            d: "M12 3v9 M6.3 7.5a8 8 0 1 0 11.4 0"
            PushButton {
                text: qsTr("Add app…")
                implicitHeight: 28; fontSize: 12
                enabled: Software.ready
                onClicked: page.host.picker.open(qsTr("Start when you log in"), Software.startupCandidates(), "",
                                                 (id) => { const why = Software.addStartup(id); if (why) page.host.toast(why) })
            }
        }
        Text {
            visible: Software.startup.length === 0
            x: 16; width: parent.width - 32
            topPadding: 12; bottomPadding: 14
            wrapMode: Text.Wrap
            text: qsTr("Nothing starts on its own. Add an app to have it open every time you log in.")
            color: page.c.muted
            font.family: page.t.font; font.pixelSize: Theme.fs(12)
        }
        Repeater {
            model: Software.startup
            delegate: Item {
                id: start
                required property var modelData
                required property int index
                width: parent.width
                height: Math.max(54, startTexts.implicitHeight + 18)
                AppIcon {
                    x: 16; anchors.verticalCenter: parent.verticalCenter
                    size: 30
                    opacity: start.modelData.on ? 1 : 0.5
                    appId: start.modelData.file.replace(/\.desktop$/, "")
                    icon: start.modelData.icon || page.iconFor(start.modelData.file.replace(/\.desktop$/, ""))
                }
                Column {
                    id: startTexts
                    x: 60; anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - x - 16 - startRight.width - 14
                    spacing: 1
                    Text { width: parent.width; wrapMode: Text.Wrap; text: start.modelData.name; color: page.c.text; font.family: page.t.font; font.pixelSize: Theme.fs(13); font.weight: Font.Medium }
                    Text { width: parent.width; wrapMode: Text.Wrap; text: start.modelData.system ? (start.modelData.comment || qsTr("Comes with Ferrix")) : (start.modelData.comment || qsTr("Added by you")); color: page.c.muted; font.family: page.t.font; font.pixelSize: Theme.fs(11.5) }
                }
                Row {
                    id: startRight
                    anchors.right: parent.right; anchors.rightMargin: 16; anchors.verticalCenter: parent.verticalCenter
                    spacing: 10
                    PushButton {
                        visible: !start.modelData.system
                        anchors.verticalCenter: parent.verticalCenter
                        implicitHeight: 26; fontSize: 12
                        text: qsTr("Remove")
                        onClicked: Software.removeStartup(start.modelData.file)
                    }
                    Toggle {
                        anchors.verticalCenter: parent.verticalCenter
                        name: qsTr("Start %1 when you log in").arg(start.modelData.name)
                        checked: start.modelData.on
                        onToggled: (on) => { const why = Software.setStartup(start.modelData.file, on); if (why) page.host.toast(why) }
                    }
                }
                Rectangle { visible: start.index < Software.startup.length - 1; x: 60; anchors.bottom: parent.bottom; width: parent.width - 60; height: 1; color: page.c.divider }
            }
        }
    }
}
