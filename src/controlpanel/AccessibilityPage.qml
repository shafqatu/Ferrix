import QtQuick
import QtQuick.Shapes
import Ferrix.Ui
import Ferrix.App
import Ferrix.ControlPanel
import "Paint.js" as Paint

// Control Panel › Accessibility (the canvas board "Control Panel: Everyday"):
// a live preview of text and pointer sizes as you pick them, zoom (Super and
// the mouse wheel), and four looks each shown in a small picture: high
// contrast (the Mono look), inverted colours (Super+Ctrl+I), less motion,
// and less glass. What isn't there yet is said plainly. Everything applies
// at once (the shell keeps it: shell.json "prefs", "textSize",
// "reduceMotion"; zoom and inverted colours are the ferrix-a11y plugin).
Column {
    id: page
    property var host
    spacing: 14
    readonly property var t: Theme.t
    readonly property var c: Theme.c
    readonly property var hue: Paint.hue("#3B82F6", t, c)
    readonly property var prefs: Appearance.prefs
    function pref(key, fallback) { const v = prefs[key]; return v === undefined ? fallback : v }
    function set(key, value) { const why = ControlPanel.setPref(key, value); if (why && host) host.toast(why) }
    readonly property string textSize: Appearance.textSize || "Default"
    readonly property real textScale: Theme.scaleFor(textSize)
    // The same setting as Keyboard & Mouse › Pointer size (Wayfire's own)
    readonly property int pointerPx: Input.cursorSize || 24

    component Pointer: Shape {
        property real px: 24
        width: px * 13 / 17; height: px
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            scale: Qt.size(px / 17, px / 17)
            fillColor: page.c.mono ? page.c.text : "#0F172A"
            strokeColor: page.c.mono ? page.c.bg : "#FFFFFF"
            strokeWidth: 1.1
            joinStyle: ShapePath.RoundJoin
            PathSvg { path: "M1 1v13l3.4-3.1 2.4 5.3 2.3-1-2.4-5.2h4.6z" }
        }
    }
    component Choice: Rectangle {
        id: choice
        property bool on
        property string name
        signal picked()
        radius: page.c.itemRadius
        color: on ? (page.c.mono ? page.c.bg : Paint.alpha(page.c.accent, 0.08)) : (page.c.mono ? page.c.bg : page.c.card)
        border.width: on ? 2 : 1
        border.color: on ? (page.c.mono ? page.c.text : page.c.accent) : page.c.cardBorder
        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: choice.picked() }
        Accessible.role: Accessible.RadioButton
        Accessible.name: name
        Accessible.checked: on
    }

    // ---- Preview and sizes ---------------------------------------------------
    PageHero {
        width: parent.width
        hue: "#3B82F6"
        padding: 16
        Row {
            width: parent.width
            spacing: 18
            Column {
                width: 280
                spacing: 6
                Text { text: qsTr("PREVIEW"); color: page.hue.ink; font.family: page.t.font; font.pixelSize: Theme.fs(11); font.weight: Font.Bold; font.letterSpacing: 0.6 }
                // A window at the sizes chosen
                Rectangle {
                    width: parent.width; height: 206
                    radius: page.c.square ? 0 : 8
                    color: "#FFFFFF"
                    border.width: 1; border.color: page.c.mono ? page.c.text : Qt.rgba(0.06, 0.09, 0.16, 0.1)
                    clip: true
                    Accessible.role: Accessible.Graphic
                    Accessible.name: qsTr("Preview at the chosen text and pointer sizes")
                    Rectangle {
                        width: parent.width; height: 18; color: page.c.mono ? "#FFFFFF" : "#F1F5F9"
                        Row { x: 8; anchors.verticalCenter: parent.verticalCenter; spacing: 4
                              Repeater { model: 3; delegate: Rectangle { width: 7; height: 7; radius: 4; color: page.c.mono ? "#000000" : "#CBD5E1" } } }
                    }
                    Column {
                        x: 14; y: 30
                        width: parent.width - 28
                        spacing: 8
                        Text { width: parent.width; elide: Text.ElideRight; text: qsTr("Good evening, Alex"); color: "#0F172A"; font.family: page.t.font; font.pixelSize: Math.round(16 * page.textScale); font.weight: Font.DemiBold }
                        Text { width: parent.width; wrapMode: Text.Wrap; maximumLineCount: 3; elide: Text.ElideRight
                               text: qsTr("Three new messages, and a reminder for tomorrow morning."); color: page.c.mono ? "#000000" : "#475569"; font.family: page.t.font; font.pixelSize: Math.round(13 * page.textScale) }
                        Rectangle {
                            width: openText.implicitWidth + 24; height: Math.round(28 * page.textScale)
                            radius: page.c.square ? 0 : 6
                            color: page.c.mono ? "#000000" : page.c.accent
                            Text { id: openText; anchors.centerIn: parent; text: qsTr("Open Mail"); color: "#FFFFFF"; font.family: page.t.font; font.pixelSize: Math.round(12.5 * page.textScale); font.weight: Font.DemiBold }
                        }
                    }
                    Pointer { x: 128; y: 150; px: page.pointerPx * 0.62 }
                }
            }
            Column {
                width: parent.width - 280 - 18
                spacing: 10
                Row {
                    spacing: 8
                    Text { id: sizeTitle; text: qsTr("Text size"); color: page.c.text; font.family: page.t.font; font.pixelSize: Theme.fs(14); font.weight: Font.DemiBold }
                    Text { anchors.baseline: sizeTitle.baseline; text: qsTr("Ferrix and its apps"); color: page.c.muted; font.family: page.t.font; font.pixelSize: Theme.fs(11.5) }
                }
                Row {
                    width: parent.width
                    spacing: 8
                    Repeater {
                        model: [{ v: "Small", label: qsTr("Small"), px: 13 }, { v: "Default", label: qsTr("Default"), px: 16 },
                                { v: "Large", label: qsTr("Large"), px: 20 }, { v: "Larger", label: qsTr("Larger"), px: 25 }]
                        delegate: Choice {
                            required property var modelData
                            width: (parent.width - 24) / 4; height: 64
                            on: page.textSize === modelData.v
                            name: modelData.label
                            onPicked: ControlPanel.setTextSize(modelData.v)
                            Text { anchors.horizontalCenter: parent.horizontalCenter; anchors.bottom: parent.bottom; anchors.bottomMargin: 24; text: "Aa"
                                   color: parent.on ? (page.c.mono ? page.c.text : page.c.accent) : page.c.text; font.family: page.t.font; font.pixelSize: modelData.px; font.weight: Font.DemiBold }
                            Text { anchors.horizontalCenter: parent.horizontalCenter; anchors.bottom: parent.bottom; anchors.bottomMargin: 7; text: modelData.label
                                   color: page.c.muted; font.family: page.t.font; font.pixelSize: Theme.fs(11); font.weight: parent.on ? Font.DemiBold : Font.Normal }
                        }
                    }
                }
                Row {
                    width: parent.width
                    spacing: 14
                    Column {
                        width: (parent.width - 14) * 0.48
                        spacing: 8
                        Text { text: qsTr("Pointer"); color: page.c.text; font.family: page.t.font; font.pixelSize: Theme.fs(14); font.weight: Font.DemiBold }
                        Row {
                            width: parent.width
                            spacing: 8
                            Repeater {
                                model: [{ v: 24, label: qsTr("Normal"), px: 18 }, { v: 32, label: qsTr("Large"), px: 24 }, { v: 48, label: qsTr("Larger"), px: 31 }]
                                delegate: Choice {
                                    required property var modelData
                                    width: (parent.width - 16) / 3; height: 52
                                    on: page.pointerPx === modelData.v
                                    name: qsTr("%1 pointer").arg(modelData.label)
                                    onPicked: Input.set("cursorSize", modelData.v)
                                    Pointer { anchors.centerIn: parent; px: modelData.px }
                                }
                            }
                        }
                    }
                    Rectangle {
                        width: (parent.width - 14) * 0.52; height: Math.max(82, zoomColumn.implicitHeight + 20)
                        radius: page.c.itemRadius
                        color: page.c.mono ? page.c.bg : page.c.card
                        border.width: 1; border.color: page.c.mono ? page.c.text : page.c.cardBorder
                        Column {
                            id: zoomColumn
                            x: 12; y: 10
                            width: parent.width - 24
                            spacing: 8
                            Item {
                                width: parent.width; height: 24
                                Text { anchors.verticalCenter: parent.verticalCenter; text: "⌕  " + qsTr("Zoom"); color: page.c.text; font.family: page.t.font; font.pixelSize: Theme.fs(13.5); font.weight: Font.DemiBold }
                                Toggle { anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; name: qsTr("Zoom"); checked: page.pref("a11y.zoom", true); onToggled: (on) => page.set("a11y.zoom", on) }
                            }
                            // Wraps on a narrow window (it ran past the card's edge)
                            Flow {
                                width: parent.width
                                spacing: 6
                                Text { height: 20; verticalAlignment: Text.AlignVCenter; text: qsTr("Hold"); color: page.c.muted; font.family: page.t.font; font.pixelSize: Theme.fs(11.5) }
                                Rectangle {
                                    width: keyText.implicitWidth + 12; height: 20; radius: page.c.square ? 0 : 4
                                    color: page.c.mono ? page.c.bg : "#FFFFFF"; border.width: 1; border.color: page.c.mono ? page.c.text : Qt.rgba(0.06, 0.09, 0.16, 0.2)
                                    Text { id: keyText; anchors.centerIn: parent; text: qsTr("Super"); color: page.c.mono ? page.c.text : "#0F172A"; font.family: page.t.font; font.pixelSize: Theme.fs(11); font.weight: Font.DemiBold }
                                }
                                Text { height: 20; verticalAlignment: Text.AlignVCenter; text: qsTr("and turn the mouse wheel, anywhere"); color: page.c.muted; font.family: page.t.font; font.pixelSize: Theme.fs(11.5) }
                            }
                        }
                    }
                }
            }
        }
    }

    // ---- Four looks, each shown ---------------------------------------------
    Grid {
        width: parent.width
        columns: 4
        spacing: 10
        Repeater {
            model: [
                { key: "a11y.contrast", name: qsTr("High contrast"), sub: qsTr("Black and white with clear outlines; off brings your look back"), kind: "contrast" },
                { key: "a11y.invert", name: qsTr("Invert colours"), sub: qsTr("Also Super+Ctrl+I, at any time"), kind: "invert" },
                { key: "reduceMotion", name: qsTr("Reduce motion"), sub: qsTr("No zooming windows or sliding panels"), kind: "motion" },
                { key: "a11y.solid", name: qsTr("Reduce transparency"), sub: qsTr("Solid panels and windows instead of glass"), kind: "solid" }]
            delegate: Card {
                id: look
                required property var modelData
                readonly property bool on: modelData.key === "reduceMotion" ? Appearance.reduceMotion === true : page.pref(modelData.key, false) === true
                width: (parent.width - 30) / 4
                padding: 10
                spacing: 8
                // The picture: what it does
                Rectangle {
                    width: parent.width; height: 84
                    radius: page.c.square ? 0 : 6
                    clip: true
                    readonly property string kind: look.modelData.kind
                    color: kind === "contrast" ? "#FFFFFF" : kind === "invert" ? "#1C140A" : page.hue.wash
                    border.width: 1; border.color: page.c.mono ? page.c.text : page.c.divider
                    // Behind the glass: two colours
                    Rectangle { visible: parent.kind === "solid"; x: 8; y: 6; width: 50; height: 50; radius: 25; color: page.c.mono ? page.c.text : page.hue.mid }
                    Rectangle { visible: parent.kind === "solid"; x: 52; y: 30; width: 58; height: 58; radius: 29; color: page.c.mono ? page.c.text : "#A78BFA" }
                    // Motion: the window's trail, stopped
                    Rectangle { visible: parent.kind === "motion"; x: 12; y: 26; width: 70; height: 44; radius: 3; color: "#FFFFFF"; opacity: 0.25 }
                    Rectangle { visible: parent.kind === "motion"; x: 28; y: 20; width: 86; height: 50; radius: 3; color: "#FFFFFF"; opacity: 0.45 }
                    Rectangle {
                        x: parent.kind === "motion" ? 52 : (parent.width - width) / 2; y: 14
                        width: parent.kind === "motion" ? 104 : Math.min(120, parent.width - 30); height: 56
                        radius: page.c.square ? 0 : 3
                        color: parent.kind === "invert" ? "#000000" : "#FFFFFF"
                        border.width: parent.kind === "contrast" ? 2 : 1
                        border.color: parent.kind === "contrast" ? "#000000" : parent.kind === "invert" ? "#3A3A3A" : page.c.mono ? page.c.text : Qt.rgba(0.06, 0.09, 0.16, 0.12)
                        Rectangle { width: parent.width; height: 9; color: parent.parent.kind === "contrast" ? "#000000" : parent.parent.kind === "invert" ? "#262626" : page.c.mono ? page.c.text : "#E2E8F0" }
                        Column {
                            x: 7; y: 16; spacing: 5
                            Repeater {
                                model: [0.62, 0.8, 0.5]
                                delegate: Rectangle {
                                    required property real modelData
                                    required property int index
                                    readonly property string kind: look.modelData.kind
                                    width: 96 * modelData; height: 4; radius: 2
                                    color: kind === "contrast" ? "#000000" : kind === "invert" ? (index === 0 ? "#E5E5E5" : "#737373") : page.c.mono ? page.c.text : (index === 0 ? "#94A3B8" : "#CBD5E1")
                                }
                            }
                        }
                    }
                }
                Text { width: parent.width; elide: Text.ElideRight; text: look.modelData.name; color: page.c.text; font.family: page.t.font; font.pixelSize: Theme.fs(12.5); font.weight: Font.DemiBold }
                Item {
                    width: parent.width; height: Math.max(subText.implicitHeight, 22)
                    Text { id: subText; width: parent.width - 52; wrapMode: Text.Wrap; text: look.modelData.sub; color: page.c.muted; font.family: page.t.font; font.pixelSize: Theme.fs(10.5) }
                    Toggle {
                        anchors.right: parent.right
                        name: look.modelData.name
                        checked: look.on
                        onToggled: (on) => look.modelData.key === "reduceMotion" ? ControlPanel.setReduceMotion(on) : page.set(look.modelData.key, on)
                    }
                }
            }
        }
    }

    // ---- What isn't there yet ---------------------------------------------------
    Rectangle {
        width: parent.width
        height: laterCol.implicitHeight + 26
        radius: page.c.radius
        color: "transparent"
        border.width: 1.5; border.color: page.c.divider
        Column {
            id: laterCol
            x: 16; y: 13
            width: parent.width - 32
            spacing: 10
            Text { text: qsTr("COMING LATER"); color: page.c.muted; font.family: page.t.font; font.pixelSize: Theme.fs(11); font.weight: Font.Bold; font.letterSpacing: 0.6 }
            Grid {
                width: parent.width
                columns: 4
                columnSpacing: 12
                Repeater {
                    model: [{ name: qsTr("Screen reader"), why: qsTr("Orca: 17 MB, and it needs GTK and Python") },
                            { name: qsTr("On-screen keyboard"), why: qsTr("To be drawn by Ferrix") },
                            { name: qsTr("Sticky and slow keys"), why: qsTr("Not in Wayfire yet") },
                            { name: qsTr("Captions and visual alerts"), why: qsTr("With Ferrix’s alert sounds") }]
                    delegate: Column {
                        required property var modelData
                        width: (laterCol.width - 36) / 4
                        spacing: 1
                        Text { width: parent.width; wrapMode: Text.Wrap; text: modelData.name; color: page.c.text; font.family: page.t.font; font.pixelSize: Theme.fs(12); font.weight: Font.DemiBold }
                        Text { width: parent.width; wrapMode: Text.Wrap; text: modelData.why; color: page.c.muted; font.family: page.t.font; font.pixelSize: Theme.fs(10.5) }
                    }
                }
            }
        }
    }
}
