import QtQuick
import QtQuick.Shapes
import Ferrix.Ui
import Ferrix.ControlPanel
import "Paint.js" as Paint

// Control Panel › Drivers: what could make hardware work better, and the
// free drivers in use now. At the top, the two side by side: every driver
// running now as a tile (free in the page's colour, non-free marked), with
// how many are free, and what's available for this computer. Installing
// non-free drivers needs Ferrix's signed add-ons, which come later; until
// then this page says so plainly.
Column {
    id: page
    property var host
    spacing: 14
    readonly property var t: Theme.t
    readonly property var c: Theme.c
    readonly property color hueColor: "#F97316"
    readonly property var hue: Paint.hue(hueColor, t, c)
    readonly property var inUse: Hardware.driversInUse
    readonly property var nonFreeInUse: inUse.filter(d => !d.free)
    readonly property int freeCount: inUse.length - nonFreeInUse.length
    readonly property int shownTiles: 18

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
        property string kind: "none"        // ok | warn | bad | none
        property bool dot: true
        readonly property color tone: kind === "ok" ? page.c.ok : kind === "warn" ? page.c.warn : kind === "bad" ? page.c.bad : page.c.muted
        width: pillRow.implicitWidth + 18; height: 22
        radius: page.c.square ? 0 : 11
        color: page.c.mono ? page.c.bg : Paint.alpha(tone, kind === "none" ? 0.1 : 0.14)
        border.width: page.c.mono ? 1 : 0; border.color: page.c.text
        Row {
            id: pillRow
            anchors.centerIn: parent
            spacing: 6
            Rectangle { visible: pill.dot; anchors.verticalCenter: parent.verticalCenter; width: 7; height: 7; radius: page.c.square ? 0 : 3.5; color: page.c.mono ? page.c.text : pill.tone }
            Text { anchors.verticalCenter: parent.verticalCenter; text: pill.text; color: page.c.text; font.family: page.t.font; font.pixelSize: Theme.fs(11.5); font.weight: Font.Medium }
        }
    }
    component Caps: Text {
        color: page.hue.ink; font.family: page.t.font; font.pixelSize: Theme.fs(10.5); font.weight: Font.Bold; font.letterSpacing: 0.8
    }
    readonly property string gpuPath: "M3 6h18v12H3z M9 12a3 3 0 1 0 6 0a3 3 0 1 0-6 0 M3 18v2"
    readonly property string alertPath: "M12 3l9 16H3z M12 10v4 M12 17h.01"

    Text {
        visible: !Hardware.ready
        text: qsTr("Looking at this computer…")
        color: page.c.muted
        font.family: page.t.font; font.pixelSize: Theme.fs(13)
    }

    // ---- In use, and available ------------------------------------------------------
    PageHero {
        id: hero
        visible: Hardware.ready
        width: parent.width
        hue: page.hueColor
        padding: 18
        Row {
            id: heroRow
            width: parent.width
            spacing: 18

            // Running now
            Column {
                id: usedCol
                width: Math.round((parent.width - heroRow.spacing) * 0.58)
                spacing: 10
                Caps { text: qsTr("IN USE NOW") }
                Row {
                    spacing: 10
                    Text { id: bigCount; text: String(page.inUse.length); color: page.c.text; font.family: page.t.font; font.pixelSize: Theme.fs(30); font.weight: Font.Bold }
                    Column {
                        anchors.verticalCenter: bigCount.verticalCenter
                        Text { text: page.inUse.length === 1 ? qsTr("driver running") : qsTr("drivers running"); color: page.c.text; font.family: page.t.font; font.pixelSize: Theme.fs(13); font.weight: Font.DemiBold }
                        Text {
                            text: page.nonFreeInUse.length === 0 ? qsTr("All of them free software") : qsTr("%1 free, %2 non-free").arg(page.freeCount).arg(page.nonFreeInUse.length)
                            color: page.c.muted; font.family: page.t.font; font.pixelSize: Theme.fs(11.5)
                        }
                    }
                }
                // Free against non-free
                Rectangle {
                    width: parent.width; height: 8
                    radius: page.c.square ? 0 : 4
                    color: page.c.mono ? page.c.bg : Paint.alpha(page.c.warn, 0.55)
                    border.width: page.c.mono ? 1 : 0; border.color: page.c.text
                    clip: true
                    Rectangle {
                        width: page.inUse.length ? parent.width * page.freeCount / page.inUse.length : 0
                        height: parent.height; radius: parent.radius
                        color: page.c.mono ? page.c.text : page.hue.mid
                    }
                    Accessible.role: Accessible.Graphic
                    Accessible.name: qsTr("%1 free drivers, %2 non-free").arg(page.freeCount).arg(page.nonFreeInUse.length)
                }
                // Every driver, as a tile
                Flow {
                    width: parent.width
                    spacing: 6
                    Repeater {
                        model: page.inUse.slice(0, page.shownTiles)
                        delegate: Rectangle {
                            id: tile
                            required property var modelData
                            width: modText.implicitWidth + 24; height: 26
                            radius: page.c.square ? 0 : 6
                            color: page.c.mono ? page.c.bg : tile.modelData.free ? page.c.card : Paint.alpha(page.c.warn, 0.16)
                            border.width: 1
                            border.color: page.c.mono ? page.c.text : tile.modelData.free ? page.hue.line : page.c.warn
                            Rectangle {
                                x: 7; anchors.verticalCenter: parent.verticalCenter
                                width: 6; height: 6; radius: page.c.square ? 0 : 3
                                color: page.c.mono ? page.c.text : tile.modelData.free ? page.c.ok : page.c.warn
                            }
                            Text { id: modText; x: 17; anchors.verticalCenter: parent.verticalCenter; text: tile.modelData.module; color: page.c.text; font.family: page.t.monoFont; font.pixelSize: Theme.fs(11) }
                            Accessible.role: Accessible.StaticText
                            Accessible.name: tile.modelData.module + ", " + (tile.modelData.free ? qsTr("free") : qsTr("non-free")) + ", " + tile.modelData.device
                        }
                    }
                    Rectangle {
                        visible: page.inUse.length > page.shownTiles
                        width: moreText.implicitWidth + 18; height: 26
                        radius: page.c.square ? 0 : 6
                        color: "transparent"
                        border.width: 1; border.color: page.c.mono ? page.c.text : page.hue.line
                        Text { id: moreText; anchors.centerIn: parent; text: qsTr("+%1 more").arg(page.inUse.length - page.shownTiles); color: page.c.muted; font.family: page.t.font; font.pixelSize: Theme.fs(11) }
                    }
                }
            }

            // Available for this computer
            Column {
                width: parent.width - usedCol.width - heroRow.spacing
                spacing: 10
                Caps { text: qsTr("AVAILABLE FOR THIS COMPUTER") }
                // Nothing to add
                Rectangle {
                    visible: Hardware.recommended.length === 0
                    width: parent.width
                    height: allSet.implicitHeight + 28
                    radius: page.c.itemRadius
                    color: page.c.mono ? page.c.bg : page.c.card
                    border.width: 1; border.color: page.c.mono ? page.c.text : page.hue.line
                    Column {
                        id: allSet
                        x: 14; y: 14
                        width: parent.width - 28
                        spacing: 8
                        Rectangle {
                            width: 34; height: 34; radius: page.c.square ? 0 : 17
                            color: page.c.mono ? page.c.bg : Paint.alpha(page.c.ok, 0.15)
                            border.width: page.c.mono ? 1 : 0; border.color: page.c.text
                            Glyph { anchors.centerIn: parent; px: 18; stroke: 2.6; d: "M5 12l5 5L20 7"; ink: page.c.mono ? page.c.text : page.c.ok }
                        }
                        Text { width: parent.width; wrapMode: Text.Wrap; text: qsTr("Nothing to add"); color: page.c.text; font.family: page.t.font; font.pixelSize: Theme.fs(14); font.weight: Font.DemiBold }
                        Text { width: parent.width; wrapMode: Text.Wrap; text: qsTr("Every device in this computer works with Ferrix’s free drivers."); color: page.c.muted; font.family: page.t.font; font.pixelSize: Theme.fs(12) }
                    }
                }
                Repeater {
                    model: Hardware.recommended
                    delegate: Rectangle {
                        id: avail
                        required property var modelData
                        readonly property bool isGpu: modelData.licence !== ""
                        width: parent.width
                        height: availRow.implicitHeight + 22
                        radius: page.c.itemRadius
                        color: page.c.mono ? page.c.bg : page.c.card
                        border.width: modelData.installed ? 2 : 1
                        border.color: page.c.mono ? page.c.text : modelData.installed ? page.c.ok : page.hue.line
                        Row {
                            id: availRow
                            x: 12; y: 11
                            width: parent.width - 24
                            spacing: 10
                            Rectangle {
                                width: 34; height: 34; radius: page.c.square ? 0 : 8
                                color: page.c.mono ? page.c.bg : avail.isGpu ? page.hue.soft : Paint.alpha(page.c.warn, 0.15)
                                border.width: page.c.mono ? 1 : 0; border.color: page.c.text
                                Glyph { anchors.centerIn: parent; px: 18; d: avail.isGpu ? page.gpuPath : page.alertPath; ink: page.c.mono ? page.c.text : avail.isGpu ? page.hue.ink : page.c.warn }
                            }
                            Column {
                                width: parent.width - 44
                                spacing: 1
                                Text { width: parent.width; wrapMode: Text.Wrap; text: avail.modelData.name; color: page.c.text; font.family: page.t.font; font.pixelSize: Theme.fs(13); font.weight: Font.DemiBold }
                                Text { width: parent.width; elide: Text.ElideRight; text: avail.modelData.device; color: page.c.muted; font.family: page.t.font; font.pixelSize: Theme.fs(11) }
                                Item { width: 1; height: 4 }
                                Pill {
                                    kind: avail.modelData.installed ? "ok" : avail.isGpu ? "warn" : "none"
                                    text: avail.modelData.installed ? qsTr("In use") : avail.isGpu ? qsTr("%1 · coming as an add-on").arg(avail.modelData.licence) : qsTr("No driver")
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // ---- Non-free drivers: offered or not ---------------------------------------
    Card {
        width: parent.width
        padding: 16
        Item {
            width: parent.width
            height: Math.max(offerTexts.implicitHeight, 40)
            Rectangle {
                id: offerIcon
                width: 40; height: 40; radius: page.c.square ? 0 : 10
                color: page.c.mono ? page.c.bg : page.hue.soft
                border.width: page.c.mono ? 1 : 0; border.color: page.c.text
                Glyph { anchors.centerIn: parent; px: 22; d: "M3 8l9-5 9 5v8l-9 5-9-5z M3 8l9 5 9-5 M12 13v8"; ink: page.hue.ink }
            }
            Column {
                id: offerTexts
                anchors.left: offerIcon.right; anchors.leftMargin: 14
                anchors.right: offerToggle.left; anchors.rightMargin: 16
                spacing: 3
                Text { width: parent.width; text: qsTr("Offer non-free drivers"); color: page.c.text; font.family: page.t.font; font.pixelSize: Theme.fs(14); font.weight: Font.DemiBold }
                Text {
                    width: parent.width; wrapMode: Text.Wrap
                    text: qsTr("Ferrix's free drivers run most hardware. Some devices only work fully with drivers their makers keep closed. Non-free drivers can't be checked by anyone outside the maker; Ferrix will install them as signed add-ons that you can remove at any time.")
                    color: page.c.muted; font.family: page.t.font; font.pixelSize: Theme.fs(12)
                }
            }
            Toggle {
                id: offerToggle
                anchors.right: parent.right; anchors.verticalCenter: offerIcon.verticalCenter
                name: qsTr("Offer non-free drivers")
                checked: ControlPanel.offerNonFree
                onToggled: (on) => ControlPanel.offerNonFree = on
            }
        }
    }

    // ---- Recommended ---------------------------------------------------------------
    // (With nothing to add, the picture above says so; this heading and its
    // cards are for what there is)
    Text {
        visible: Hardware.ready && Hardware.recommended.length > 0
        text: qsTr("Recommended for this computer")
        color: page.c.text
        font.family: page.t.font; font.pixelSize: Theme.fs(14); font.weight: Font.DemiBold
        Accessible.role: Accessible.Heading
    }
    Repeater {
        model: Hardware.recommended
        delegate: Card {
            id: rec
            required property var modelData
            readonly property bool isGpu: modelData.licence !== ""
            width: page.width
            padding: 16
            spacing: 12
            opacity: ControlPanel.offerNonFree || modelData.licence === "" ? 1 : 0.45
            Item {
                width: parent.width
                height: Math.max(recTexts.implicitHeight, 44)
                Rectangle {
                    id: recIcon
                    width: 44; height: 44; radius: page.c.square ? 0 : 11
                    color: page.c.mono ? page.c.bg : rec.isGpu ? page.hue.soft : Paint.alpha(page.c.warn, 0.15)
                    border.width: page.c.mono ? 1 : 0; border.color: page.c.text
                    Glyph { anchors.centerIn: parent; px: 24; d: rec.isGpu ? page.gpuPath : page.alertPath; ink: page.c.mono ? page.c.text : rec.isGpu ? page.hue.ink : page.c.warn }
                }
                Column {
                    id: recTexts
                    anchors.left: recIcon.right; anchors.leftMargin: 14
                    anchors.right: licence.left; anchors.rightMargin: 14
                    spacing: 2
                    Text { width: parent.width; wrapMode: Text.Wrap; text: rec.modelData.device; color: page.c.muted; font.family: page.t.font; font.pixelSize: Theme.fs(12) }
                    Text { width: parent.width; wrapMode: Text.Wrap; text: rec.modelData.name; color: page.c.text; font.family: page.t.font; font.pixelSize: Theme.fs(15); font.weight: Font.DemiBold }
                    Text { width: parent.width; wrapMode: Text.Wrap; text: rec.modelData.why; color: page.c.muted; font.family: page.t.font; font.pixelSize: Theme.fs(12) }
                }
                Pill { id: licence; visible: rec.modelData.licence !== ""; anchors.right: parent.right; text: rec.modelData.licence; kind: "warn"; dot: false }
            }
            Rectangle { width: parent.width; height: 1; color: page.c.divider }
            Item {
                width: parent.width
                height: Math.max(status.implicitHeight, 30)
                Text {
                    id: status
                    x: 58
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - x - 120
                    wrapMode: Text.Wrap
                    text: rec.modelData.status
                    color: rec.modelData.installed ? page.c.text : page.c.muted
                    font.family: page.t.font; font.pixelSize: Theme.fs(12)
                }
                PushButton {
                    visible: rec.modelData.licence !== "" && !rec.modelData.installed
                    anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Install")
                    primary: true
                    enabled: rec.modelData.canInstall && ControlPanel.offerNonFree
                }
            }
        }
    }

    // ---- In use ------------------------------------------------------------------
    Card {
        visible: Hardware.ready
        width: parent.width
        Item {
            width: parent.width; height: 48
            Text {
                id: inUseTitle
                x: 16; anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Drivers in use")
                color: page.c.text
                font.family: page.t.font; font.pixelSize: Theme.fs(13.5); font.weight: Font.DemiBold
                Accessible.role: Accessible.Heading
            }
            Row {
                anchors.right: parent.right; anchors.rightMargin: 16; anchors.verticalCenter: parent.verticalCenter
                spacing: 6
                Pill { text: qsTr("%1 free").arg(page.freeCount); kind: "ok" }
                Pill { visible: page.nonFreeInUse.length > 0; text: qsTr("%1 non-free").arg(page.nonFreeInUse.length); kind: "warn" }
            }
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: page.c.divider }
        }
        Repeater {
            model: page.inUse
            delegate: Item {
                id: drv
                required property var modelData
                required property int index
                width: page.width
                height: 40
                Rectangle {
                    x: 16; anchors.verticalCenter: parent.verticalCenter
                    width: Math.min(170, drvModule.implicitWidth + 16); height: 24
                    radius: page.c.square ? 0 : 5
                    color: page.c.mono ? page.c.bg : Paint.alpha(page.c.text, 0.06)
                    border.width: page.c.mono ? 1 : 0; border.color: page.c.text
                    Text {
                        id: drvModule
                        x: 8; width: parent.width - 16; anchors.verticalCenter: parent.verticalCenter
                        elide: Text.ElideRight
                        text: drv.modelData.module
                        color: page.c.text
                        font.family: page.t.monoFont; font.pixelSize: Theme.fs(11.5)
                    }
                }
                Text {
                    x: 200; anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - x - drvLicence.width - 30
                    elide: Text.ElideRight
                    text: drv.modelData.device
                    color: page.c.text
                    font.family: page.t.font; font.pixelSize: Theme.fs(12.5)
                }
                Pill {
                    id: drvLicence
                    anchors.right: parent.right; anchors.rightMargin: 16; anchors.verticalCenter: parent.verticalCenter
                    kind: drv.modelData.free ? "ok" : "warn"
                    text: drv.modelData.free ? qsTr("Free · %1").arg(drv.modelData.licence) : qsTr("Non-free · %1").arg(drv.modelData.licence)
                }
                Rectangle { visible: drv.index < page.inUse.length - 1; x: 16; anchors.bottom: parent.bottom; width: parent.width - 32; height: 1; color: page.c.divider }
            }
        }
    }
    Text {
        width: parent.width
        wrapMode: Text.Wrap
        text: qsTr("Printers that speak IPP Everywhere need no driver at all. Firmware updates for this computer arrive with Updates & Recovery.")
        color: page.c.muted
        font.family: page.t.font; font.pixelSize: Theme.fs(12)
    }
}
