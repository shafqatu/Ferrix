import QtQuick
import Ferrix.Ui
import Ferrix.App
import Ferrix.ControlPanel
import "Paint.js" as Paint

// Control Panel › Displays: your screens drawn where they sit, each showing
// the desktop, with the chosen one's facts beside them; its resolution, its
// scale as pictures of what fits on it, and its refresh rate; night light on
// a 24-hour strip. Changes apply at once and are kept for the next login.
Column {
    id: page
    property var host
    spacing: 14
    readonly property var t: Theme.t
    readonly property var c: Theme.c
    readonly property color hueColor: "#2563EB"
    readonly property var hue: Paint.hue(hueColor, t, c)
    // The screens (one place to read them)
    readonly property bool ready: Displays.available
    readonly property var outputs: Displays.outputs
    property string selected: outputs.length ? outputs[0].name : ""
    readonly property var output: {
        for (const o of page.outputs) if (o.name === selected) return o
        return page.outputs.length ? page.outputs[0] : null
    }
    readonly property int pxW: output ? (output.current.width || 0) : 0
    readonly property int pxH: output ? (output.current.height || 0) : 0
    readonly property real scale: output ? output.scale : 1

    function applyMode(modeId) { report(Displays.apply(output.name, modeId, 0, -1, -1)) }
    function applyScale(s) { report(Displays.apply(output.name, "", s, -1, -1)) }
    function report(why) { if (why) host.toast(why) }
    function hz(r) { return (Math.round(r * 100) / 100) + " Hz" }

    component Small: Text { color: page.c.muted; font.family: page.t.font; font.pixelSize: Theme.fs(11.5); wrapMode: Text.Wrap }
    component Tick: Rectangle {
        property bool on
        width: 16; height: 16; radius: page.c.square ? 0 : 8
        color: on ? (page.c.mono ? page.c.text : page.c.accent) : (page.c.mono ? page.c.bg : page.c.card)
        border.width: on ? 0 : 1.5; border.color: page.c.mono ? page.c.text : Paint.alpha(page.c.text, 0.35)
        Text { anchors.centerIn: parent; visible: parent.on; text: "✓"; color: page.c.mono ? page.c.bg : page.t.onAccent; font.pixelSize: 10; font.bold: true }
    }
    component Fact: Rectangle {
        property string label
        property string value
        property string sub: ""
        height: 58
        radius: page.c.itemRadius
        color: page.c.mono ? page.c.bg : page.c.card
        border.width: 1; border.color: page.c.mono ? page.c.text : page.c.cardBorder
        Column {
            x: 12; anchors.verticalCenter: parent.verticalCenter
            width: parent.width - 24
            Text { text: parent.parent.label; color: page.c.muted; font.family: page.t.font; font.pixelSize: Theme.fs(10.5) }
            Text { width: parent.width; elide: Text.ElideRight; text: parent.parent.value; color: page.c.text; font.family: page.t.font; font.pixelSize: Theme.fs(16); font.weight: Font.DemiBold; font.features: { "tnum": 1 } }
            Text { visible: parent.parent.sub !== ""; width: parent.width; elide: Text.ElideRight; text: parent.parent.sub; color: page.c.muted; font.family: page.t.font; font.pixelSize: Theme.fs(10) }
        }
        Accessible.role: Accessible.StaticText
        Accessible.name: label + ": " + value
    }

    // ---- No screens to read ---------------------------------------------------------
    PageHero {
        visible: !page.ready
        width: parent.width
        hue: page.hueColor
        padding: 18
        Row {
            width: parent.width
            spacing: 16
            Rectangle {
                width: 52; height: 52; radius: page.c.square ? 0 : 12
                color: page.c.mono ? page.c.bg : page.hue.soft
                border.width: page.c.mono ? 1 : 0; border.color: page.c.text
                PathIcon { anchors.centerIn: parent; size: 28; lineWidth: 1.8; color: page.hue.ink; path: "M3 4h18v12H3z M8 20h8 M12 16v4" }
            }
            Text { width: parent.width - 68; anchors.verticalCenter: parent.verticalCenter; wrapMode: Text.Wrap; text: Displays.error; color: page.c.text; font.family: page.t.font; font.pixelSize: Theme.fs(13) }
        }
    }

    // ---- The screens, where they sit ------------------------------------------------
    PageHero {
        visible: page.ready
        width: parent.width
        hue: page.hueColor
        padding: 18
        Column {
            width: parent.width
            spacing: 12
            Row {
                spacing: 10
                Text { id: heroTitle; text: qsTr("YOUR SCREENS"); color: page.hue.ink; font.family: page.t.font; font.pixelSize: Theme.fs(11); font.weight: Font.Bold; font.letterSpacing: 0.8 }
                Text { anchors.baseline: heroTitle.baseline
                       text: page.outputs.length > 1 ? qsTr("Click a screen to change it. Arranging screens by dragging comes next.")
                                                         : qsTr("One screen. Connect another and it shows up here.")
                       color: page.c.muted; font.family: page.t.font; font.pixelSize: Theme.fs(11.5) }
            }
            Item {
                id: stage
                width: parent.width
                height: 204
                // Every screen at the same scale, centred
                readonly property var box: {
                    let x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9
                    for (const o of page.outputs) {
                        const w = (o.current.width || 1920) / o.scale, h = (o.current.height || 1080) / o.scale
                        x0 = Math.min(x0, o.x); y0 = Math.min(y0, o.y); x1 = Math.max(x1, o.x + w); y1 = Math.max(y1, o.y + h)
                    }
                    return { x: x0, y: y0, w: Math.max(1, x1 - x0), h: Math.max(1, y1 - y0) }
                }
                readonly property real k: Math.min((width - 40) / box.w, (height - 54) / box.h, page.outputs.length > 1 ? 1 : 0.24)
                Repeater {
                    model: page.outputs
                    delegate: Item {
                        id: screen
                        required property var modelData
                        required property int index
                        readonly property bool on: modelData.name === page.selected
                        x: (stage.width - stage.box.w * stage.k) / 2 + (modelData.x - stage.box.x) * stage.k
                        y: 4 + (stage.height - 54 - stage.box.h * stage.k) / 2 + (modelData.y - stage.box.y) * stage.k
                        width: (modelData.current.width || 1920) / modelData.scale * stage.k
                        height: (modelData.current.height || 1080) / modelData.scale * stage.k
                        Accessible.role: Accessible.Button
                        Accessible.name: modelData.title
                        // The glow round the chosen one
                        Rectangle {
                            visible: screen.on && !page.c.mono
                            anchors.fill: bezel; anchors.margins: -6
                            radius: page.c.square ? 0 : 14
                            color: Paint.alpha(page.c.accent, 0.16)
                        }
                        Rectangle {
                            id: bezel
                            anchors.fill: parent
                            radius: page.c.square ? 0 : 8
                            color: page.c.mono ? page.c.text : page.t.bevel ? "#2A2D38" : "#1E293B"
                            border.width: screen.on ? 2 : 0
                            border.color: page.c.mono ? page.c.text : page.c.accent
                            Item {
                                anchors.fill: parent
                                anchors.margins: page.c.mono ? 3 : 5
                                clip: true
                                Wallpaper { anchors.fill: parent }
                                Rectangle { width: parent.width; height: Math.max(5, parent.height * 0.06); color: page.t.barSolid; opacity: 0.95 }
                                Rectangle {
                                    anchors.centerIn: parent
                                    width: Math.min(parent.height * 0.5, 54); height: width; radius: page.c.square ? 0 : width / 2
                                    color: page.c.mono ? page.c.bg : Paint.alpha("#0F172A", 0.55)
                                    border.width: page.c.mono ? 1 : 2; border.color: page.c.mono ? page.c.text : Paint.alpha("#FFFFFF", 0.7)
                                    Text { anchors.centerIn: parent; text: String(screen.index + 1); color: page.c.mono ? page.c.text : "#FFFFFF"
                                           font.family: page.t.font; font.pixelSize: Math.round(parent.width * 0.5); font.weight: Font.DemiBold }
                                }
                            }
                        }
                        // A laptop's base, or a stand
                        Rectangle {
                            visible: screen.modelData.builtIn === true
                            anchors.horizontalCenter: parent.horizontalCenter; anchors.top: parent.bottom
                            width: parent.width * 1.06; height: 7; radius: page.c.square ? 0 : 3
                            color: page.c.mono ? page.c.text : page.t.bevel ? "#3A3E4A" : "#475569"
                        }
                        Column {
                            visible: screen.modelData.builtIn !== true
                            anchors.horizontalCenter: parent.horizontalCenter; anchors.top: parent.bottom
                            Rectangle { anchors.horizontalCenter: parent.horizontalCenter; width: Math.max(14, screen.width * 0.12); height: 7; color: page.c.mono ? page.c.text : page.t.bevel ? "#3A3E4A" : "#334155" }
                            Rectangle { anchors.horizontalCenter: parent.horizontalCenter; width: Math.max(40, screen.width * 0.36); height: 4; radius: page.c.square ? 0 : 2; color: page.c.mono ? page.c.text : page.t.bevel ? "#3A3E4A" : "#334155" }
                        }
                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter; anchors.top: parent.bottom; anchors.topMargin: 16
                            width: Math.max(parent.width, 160); horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight
                            text: (screen.modelData.builtIn ? qsTr("Built-in") : screen.modelData.title) + (screen.modelData.inches ? " · " + screen.modelData.inches + "″" : "")
                            color: screen.on ? page.c.text : page.c.muted
                            font.family: page.t.font; font.pixelSize: Theme.fs(11.5); font.weight: screen.on ? Font.DemiBold : Font.Normal
                        }
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: page.selected = screen.modelData.name }
                    }
                }
            }
            // The chosen screen, in numbers
            Row {
                visible: page.output !== null
                width: parent.width
                spacing: 8
                readonly property real w4: (width - 24) / 4
                Fact { width: parent.w4; label: qsTr("Resolution"); value: page.pxW + " × " + page.pxH
                       sub: page.output && page.output.modes.some((m) => m.preferred && m.width === page.pxW && m.height === page.pxH) ? qsTr("The screen’s best") : "" }
                Fact { width: parent.w4; label: qsTr("Looks like"); value: Math.round(page.pxW / page.scale) + " × " + Math.round(page.pxH / page.scale)
                       sub: qsTr("At %1%").arg(Math.round(page.scale * 100)) }
                Fact { width: parent.w4; label: qsTr("Refresh rate"); value: page.output ? page.hz(page.output.current.refresh || 0) : "" }
                Fact { width: parent.w4; label: qsTr("Connected by"); value: page.output ? page.output.name : ""
                       sub: page.output ? (page.output.builtIn ? qsTr("Built in") : page.output.title) : "" }
            }
        }
    }

    // ---- The chosen screen ---------------------------------------------------------------
    Card {
        visible: page.ready && page.output !== null
        width: parent.width
        Item {
            width: parent.width; height: 52
            Rectangle {
                x: 16; anchors.verticalCenter: parent.verticalCenter
                width: 32; height: 32; radius: page.c.square ? 0 : 8
                color: page.c.mono ? page.c.bg : page.hue.soft
                border.width: page.c.mono ? 1 : 0; border.color: page.c.text
                Text { anchors.centerIn: parent; text: page.output ? String(page.outputs.findIndex((o) => o.name === page.output.name) + 1) : ""; color: page.hue.ink
                       font.family: page.t.font; font.pixelSize: Theme.fs(14); font.weight: Font.Bold }
            }
            Text {
                x: 58; anchors.verticalCenter: parent.verticalCenter
                width: parent.width - 74; elide: Text.ElideRight
                text: page.output ? page.output.title + " (" + page.output.name + ")" : ""
                color: page.c.text
                font.family: page.t.font; font.pixelSize: Theme.fs(14); font.weight: Font.DemiBold
                Accessible.role: Accessible.Heading
                Accessible.name: text
            }
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: page.c.divider }
        }
        SettingRow {
            title: qsTr("Resolution")
            subtitle: qsTr("How many dots the screen draws. The screen’s best is the sharpest.")
            Dropdown {
                width: 220
                menu: page.host ? page.host.menu : null
                readonly property var sizes: {
                    if (!page.output) return []
                    const seen = {}, list = []
                    for (const m of page.output.modes) {
                        const key = m.width + "x" + m.height
                        if (seen[key]) continue
                        seen[key] = true
                        list.push({ value: key, label: m.width + " × " + m.height + (m.preferred ? qsTr(" (best)") : "") })
                    }
                    return list
                }
                options: sizes
                current: page.output ? page.output.current.width + "x" + page.output.current.height : ""
                onPicked: (v) => {
                    // The highest refresh rate at that size
                    let best = null
                    for (const m of page.output.modes)
                        if (m.width + "x" + m.height === v && (!best || m.refresh > best.refresh)) best = m
                    if (best) page.applyMode(best.id)
                }
            }
        }
        // Scale: what fits on the screen at each size
        Item {
            width: parent.width
            height: scaleCol.implicitHeight + 26
            Column {
                id: scaleCol
                x: 16; y: 13
                width: parent.width - 32
                spacing: 10
                Column {
                    width: parent.width
                    spacing: 2
                    Text { text: qsTr("Scale"); color: page.c.text; font.family: page.t.font; font.pixelSize: Theme.fs(13); font.weight: Font.Medium }
                    Small { width: parent.width; text: qsTr("Bigger makes everything larger; text stays sharp.") }
                }
                Row {
                    width: parent.width
                    spacing: 10
                    Accessible.role: Accessible.PageTabList
                    Accessible.name: qsTr("Scale")
                    Repeater {
                        model: [{ label: "100%", value: 1 }, { label: "125%", value: 1.25 }, { label: "150%", value: 1.5 }, { label: "200%", value: 2 }]
                        delegate: Rectangle {
                            id: sc
                            required property var modelData
                            readonly property bool on: Math.abs(page.scale - modelData.value) < 0.01
                            width: (parent.width - 30) / 4; height: scPic.height + 46
                            radius: page.c.itemRadius
                            color: on ? (page.c.mono ? page.c.bg : Paint.alpha(page.c.accent, page.t.dark ? 0.16 : 0.07))
                                      : scMouse.containsMouse ? Paint.mix(page.c.mono ? page.c.bg : page.c.card, page.c.text, 0.04) : (page.c.mono ? page.c.bg : page.c.card)
                            border.width: on ? 2 : 1
                            border.color: on ? (page.c.mono ? page.c.text : page.c.accent) : page.c.cardBorder
                            // The screen at this scale: a window and its text grow with it
                            Rectangle {
                                id: scPic
                                x: 6; y: 6; width: parent.width - 12; height: 66
                                radius: page.c.square ? 0 : 5
                                clip: true
                                color: page.c.mono ? page.c.bg : page.hue.wash
                                border.width: page.c.mono ? 1 : 0; border.color: page.c.text
                                Rectangle { width: parent.width; height: Math.round(5 * sc.modelData.value); color: page.c.mono ? page.c.text : page.hue.line }
                                Rectangle {
                                    x: 8; y: Math.round(5 * sc.modelData.value) + 6
                                    width: Math.round(58 * sc.modelData.value); height: Math.round(40 * sc.modelData.value)
                                    radius: page.c.square ? 0 : 3
                                    color: page.c.mono ? page.c.bg : page.t.dark ? "#26262A" : "#FFFFFF"
                                    border.width: 1; border.color: page.c.mono ? page.c.text : page.hue.border
                                    Rectangle { width: parent.width; height: Math.round(6 * sc.modelData.value); color: page.c.mono ? page.c.text : page.hue.soft }
                                    Text { x: 5; y: Math.round(9 * sc.modelData.value); text: "Aa"; color: page.c.text; font.family: page.t.font; font.pixelSize: Math.round(10 * sc.modelData.value); font.weight: Font.DemiBold }
                                }
                            }
                            Column {
                                x: 10; y: scPic.y + scPic.height + 7
                                width: parent.width - 20 - 20
                                Text { text: sc.modelData.label; color: page.c.text; font.family: page.t.font; font.pixelSize: Theme.fs(12.5); font.weight: sc.on ? Font.DemiBold : Font.Medium }
                                Text { width: parent.width; elide: Text.ElideRight
                                       text: page.pxW ? qsTr("Like %1 × %2").arg(Math.round(page.pxW / sc.modelData.value)).arg(Math.round(page.pxH / sc.modelData.value)) : ""
                                       color: page.c.muted; font.family: page.t.font; font.pixelSize: Theme.fs(10.5) }
                            }
                            Tick { on: sc.on; anchors.right: parent.right; anchors.rightMargin: 8; y: scPic.y + scPic.height + 8 }
                            MouseArea { id: scMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: if (!sc.on) page.applyScale(sc.modelData.value) }
                            Accessible.role: Accessible.RadioButton
                            Accessible.name: modelData.label
                            Accessible.checked: on
                        }
                    }
                }
            }
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: page.c.divider }
        }
        SettingRow {
            title: qsTr("Refresh rate")
            subtitle: qsTr("How often the picture is redrawn each second. Higher feels smoother.")
            divider: false
            Dropdown {
                width: 220
                menu: page.host ? page.host.menu : null
                readonly property var rates: {
                    if (!page.output) return []
                    return page.output.modes.filter(m => m.width === page.output.current.width && m.height === page.output.current.height)
                                            .map(m => ({ value: m.id, label: (Math.round(m.refresh * 100) / 100) + " Hz" }))
                }
                options: rates
                current: page.output ? page.output.current.id : ""
                enabled: rates.length > 1
                onPicked: (v) => page.applyMode(v)
            }
        }
    }

    // Whether the screen took the warmer colours (virtual GPUs refuse them)
    property string nightStatus: ControlPanel.nightLightStatus()
    Timer { id: nightCheck; interval: 2500; onTriggered: page.nightStatus = ControlPanel.nightLightStatus() }
    Connections { target: Appearance; function onChanged() { nightCheck.restart() } }
    // Now, for the strip's marker
    property real nowFrac: 0
    Timer { interval: 30000; repeat: true; running: true; triggeredOnStart: true
            onTriggered: { const d = new Date(); page.nowFrac = (d.getHours() * 60 + d.getMinutes()) / 1440 } }

    // ---- Night light: the warm hours, drawn ----------------------------------------------
    Card {
        width: parent.width
        padding: 16
        spacing: 12
        Item {
            width: parent.width; height: Math.max(nightCol.implicitHeight, 40)
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width: 40; height: 40; radius: page.c.square ? 0 : 20
                color: page.c.mono ? page.c.bg : Appearance.nightLight ? "#FEF3C7" : page.hue.soft
                border.width: page.c.mono ? 1 : 0; border.color: page.c.text
                PathIcon { anchors.centerIn: parent; size: 22; lineWidth: 2; color: page.c.mono ? page.c.text : Appearance.nightLight ? "#B45309" : page.hue.ink
                           path: "M20 14.5A8 8 0 0 1 9.5 4 8 8 0 1 0 20 14.5z" }
            }
            Column {
                id: nightCol
                x: 54; anchors.verticalCenter: parent.verticalCenter
                width: parent.width - 54 - nightToggle.width - 16
                spacing: 2
                Row {
                    spacing: 8
                    Text { anchors.verticalCenter: parent.verticalCenter; text: qsTr("Night light"); color: page.c.text; font.family: page.t.font; font.pixelSize: Theme.fs(14); font.weight: Font.DemiBold }
                    Rectangle {
                        visible: Appearance.nightLight && page.nightStatus === "unsupported"
                        anchors.verticalCenter: parent.verticalCenter
                        width: warnText.implicitWidth + 16; height: 20; radius: page.c.square ? 0 : 10
                        color: page.c.mono ? page.c.bg : Paint.alpha(page.c.warn, 0.16)
                        border.width: page.c.mono ? 1 : 0; border.color: page.c.text
                        Text { id: warnText; anchors.centerIn: parent; text: qsTr("This screen can’t"); color: page.c.mono ? page.c.text : Paint.mix(page.c.warn, page.c.text, 0.3); font.family: page.t.font; font.pixelSize: Theme.fs(10.5); font.weight: Font.DemiBold }
                    }
                }
                Small {
                    width: parent.width
                    text: !ControlPanel.nightLightAvailable ? qsTr("wlsunset isn't installed.")
                          : page.nightStatus === "unsupported" ? qsTr("On, but this screen doesn't let Ferrix change its colours. Virtual machines often can't.")
                          : qsTr("Warmer colours from 19:30 to 07:00. Times that follow the sun come with Language & Region.")
                }
            }
            Toggle {
                id: nightToggle
                anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                name: qsTr("Night light")
                enabled: ControlPanel.nightLightAvailable
                checked: Appearance.nightLight
                onToggled: (on) => ControlPanel.setNightLight(on)
            }
        }
        // The day: warm from 19:30 to 07:00
        Item {
            id: strip
            width: parent.width; height: 40
            opacity: Appearance.nightLight ? 1 : 0.55
            Accessible.role: Accessible.Graphic
            Accessible.name: qsTr("Warmer colours from 19:30 to 07:00")
            Rectangle {
                y: 12; width: parent.width; height: 12; radius: page.c.square ? 0 : 6
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0; color: page.c.mono ? page.c.bg : Paint.alpha(page.hue.mid, 0.18) }
                    GradientStop { position: 0.5; color: page.c.mono ? page.c.bg : Paint.alpha("#38BDF8", 0.18) }
                    GradientStop { position: 1; color: page.c.mono ? page.c.bg : Paint.alpha(page.hue.mid, 0.18) }
                }
                border.width: page.c.mono ? 1 : 0; border.color: page.c.text
            }
            Repeater {
                model: [[0, 7 / 24], [19.5 / 24, 1]]
                delegate: Rectangle {
                    required property var modelData
                    x: strip.width * modelData[0]; y: 12
                    width: strip.width * (modelData[1] - modelData[0]); height: 12
                    radius: page.c.square ? 0 : 6
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0; color: page.c.mono ? page.c.text : "#F59E0B" }
                        GradientStop { position: 1; color: page.c.mono ? page.c.text : "#FB923C" }
                    }
                }
            }
            Rectangle { x: strip.width * page.nowFrac - 1; y: 6; width: 2; height: 24; color: page.c.mono ? page.c.text : page.c.text }
            Text { x: Math.max(0, Math.min(strip.width - width, strip.width * page.nowFrac - width / 2)); y: -8; text: qsTr("now"); color: page.c.text; font.family: page.t.font; font.pixelSize: Theme.fs(10); font.weight: Font.DemiBold }
            Repeater {
                model: [0, 7, 12, 19.5, 24]
                delegate: Text {
                    required property real modelData
                    y: 27
                    x: modelData === 0 ? 0 : modelData === 24 ? strip.width - width : strip.width * modelData / 24 - width / 2
                    text: String(Math.floor(modelData)).padStart(2, "0") + ":" + (modelData % 1 ? "30" : "00")
                    color: page.c.muted; font.family: page.t.font; font.pixelSize: Theme.fs(10)
                }
            }
        }
    }

    // ---- Casting: next ------------------------------------------------------------------------
    Card {
        width: parent.width
        Item {
            width: parent.width; height: castCol.implicitHeight + 28
            Rectangle {
                x: 16; anchors.verticalCenter: parent.verticalCenter
                width: 40; height: 40; radius: page.c.square ? 0 : 10
                color: page.c.mono ? page.c.bg : Paint.alpha(page.c.text, 0.06)
                border.width: page.c.mono ? 1 : 0; border.color: page.c.text
                opacity: 0.7
                PathIcon { anchors.centerIn: parent; size: 22; lineWidth: 1.8; color: page.c.text
                           path: "M3 18a3 3 0 0 1 3 3 M3 14a7 7 0 0 1 7 7 M3 10a11 11 0 0 1 11 11 M3 7V5a1 1 0 0 1 1-1h16a1 1 0 0 1 1 1v14a1 1 0 0 1-1 1h-5" }
            }
            Column {
                id: castCol
                x: 70; anchors.verticalCenter: parent.verticalCenter
                width: parent.width - 70 - castRow.width - 32
                spacing: 2
                Text { text: qsTr("Cast to a screen"); color: page.c.text; font.family: page.t.font; font.pixelSize: Theme.fs(13); font.weight: Font.Medium }
                Small { width: parent.width; text: qsTr("TVs with Google Cast and screens with Miracast will show up here. Designed with Sharing & Casting.") }
            }
            Row {
                id: castRow
                anchors.right: parent.right; anchors.rightMargin: 16; anchors.verticalCenter: parent.verticalCenter
                spacing: 10
                Chip { anchors.verticalCenter: parent.verticalCenter; text: qsTr("Coming next"); kind: "off"; dot: false }
                PushButton { text: qsTr("Find screens…"); enabled: false }
            }
        }
    }
}
