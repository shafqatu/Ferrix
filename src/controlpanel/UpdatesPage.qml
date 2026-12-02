import QtQuick
import QtQuick.Shapes
import Ferrix.Ui
import Ferrix.App
import Ferrix.ControlPanel
import "Paint.js" as Paint

// Control Panel › Updates & Recovery (the canvas board "Control Panel:
// hardware and system"): this version of Ferrix; the two copies of Ferrix
// that will make every update undoable, drawn (the update system comes in a
// coming version, and the page says so rather than pretend); and the ways to
// recover: a repair console at the next start (works now), resetting the
// computer (with the update system: it needs Ferrix as it came), and the
// recovery key (with disk encryption).
Column {
    id: page
    property var host
    spacing: 14
    readonly property var t: Theme.t
    readonly property var c: Theme.c
    readonly property var hue: Paint.hue("#10B981", t, c)
    readonly property var about: ControlPanel.about

    Connections {
        target: UpdatesInfo
        function onRecoveryReady() {
            if (!page.host) return
            page.host.confirm.ask(qsTr("Restart in recovery mode?"),
                                  qsTr("Ferrix starts a repair console as the administrator, this once. Type “exit” there to start Ferrix as usual. Save your work first."),
                                  qsTr("Restart now"), () => UpdatesInfo.restart(), { danger: false })
        }
    }

    component Slot: Rectangle {
        id: slot
        property string letter
        property string name
        property string sub
        property string pill
        property bool live
        width: 260; height: 70
        radius: page.c.itemRadius
        color: page.c.mono ? page.c.bg : page.c.card
        border.width: live ? 2 : 1.5
        border.color: live ? (page.c.mono ? page.c.text : page.c.ok) : page.hue.line
        Rectangle {
            x: 12; anchors.verticalCenter: parent.verticalCenter
            width: 34; height: 40; radius: page.c.square ? 0 : 6
            color: slot.live ? (page.c.mono ? page.c.text : Paint.alpha(page.c.ok, 0.15)) : "transparent"
            border.width: slot.live ? 0 : 1.5; border.color: page.hue.mid
            Text { anchors.centerIn: parent; text: slot.letter; color: slot.live ? (page.c.mono ? page.c.bg : page.c.ok) : page.hue.ink; font.family: page.t.font; font.pixelSize: Theme.fs(15); font.weight: Font.Bold }
        }
        Column {
            x: 58; anchors.verticalCenter: parent.verticalCenter
            width: parent.width - 58 - pillBox.width - 20
            Text { width: parent.width; elide: Text.ElideRight; text: slot.name; color: page.c.text; font.family: page.t.font; font.pixelSize: Theme.fs(13.5); font.weight: Font.DemiBold }
            Text { width: parent.width; elide: Text.ElideRight; text: slot.sub; color: page.c.muted; font.family: page.t.font; font.pixelSize: Theme.fs(11) }
        }
        Rectangle {
            id: pillBox
            anchors.right: parent.right; anchors.rightMargin: 12; anchors.verticalCenter: parent.verticalCenter
            width: pillText.implicitWidth + 16; height: 20; radius: page.c.square ? 0 : 10
            color: slot.live ? (page.c.mono ? page.c.bg : Paint.alpha(page.c.ok, 0.14)) : (page.c.mono ? page.c.bg : Paint.alpha(page.c.text, 0.06))
            border.width: page.c.mono ? 1 : 0; border.color: page.c.text
            Text { id: pillText; anchors.centerIn: parent; text: slot.pill; color: slot.live && !page.c.mono ? page.c.ok : page.c.muted; font.family: page.t.font; font.pixelSize: Theme.fs(11); font.weight: Font.DemiBold }
        }
    }

    Text {
        visible: UpdatesInfo.error !== ""
        width: parent.width; wrapMode: Text.Wrap
        text: UpdatesInfo.error
        color: page.c.bad; font.family: page.t.font; font.pixelSize: Theme.fs(12.5)
    }

    // ---- This version --------------------------------------------------------
    PageHero {
        id: hero
        width: parent.width
        hue: "#10B981"
        deep: true
        padding: 20
        Item {
            width: parent.width; height: heroRow.implicitHeight
        // Rings, for depth
        Rectangle { visible: !page.c.mono; x: parent.width - 190; y: -130; width: 260; height: 260; radius: 130; color: "transparent"; border.width: 26; border.color: hero.d.soft }
        Rectangle { visible: !page.c.mono; x: parent.width - 360; y: 50; width: 200; height: 200; radius: 100; color: "transparent"; border.width: 18; border.color: hero.d.soft }
        Row {
            id: heroRow
            width: parent.width
            spacing: 18
            Rectangle {
                width: 68; height: 68
                radius: page.c.square ? 0 : 14
                color: hero.d.chip; border.width: 1; border.color: hero.d.chipBorder
                FxIcon { anchors.centerIn: parent; size: 50; iconId: "updates" }
            }
            Column {
                width: parent.width - 68 - 18
                spacing: 4
                Text { text: qsTr("THIS VERSION"); color: hero.muted; font.family: page.t.font; font.pixelSize: Theme.fs(11); font.weight: Font.Bold; font.letterSpacing: 0.8 }
                Text { text: page.about.os || "Ferrix"; color: hero.text; font.family: page.t.font; font.pixelSize: Theme.fs(22); font.weight: Font.DemiBold }
                Text {
                    width: parent.width; wrapMode: Text.Wrap
                    text: [page.about.version ? qsTr("Version %1").arg(page.about.version) : "", UpdatesInfo.built ? qsTr("built %1").arg(UpdatesInfo.built) : "", qsTr("from Debian 13")].filter((x) => x).join(" · ")
                    color: hero.muted; font.family: page.t.font; font.pixelSize: Theme.fs(12)
                }
                Text {
                    width: parent.width; wrapMode: Text.Wrap; topPadding: 4
                    text: qsTr("Updates come with Ferrix’s update system, in a coming version. It keeps two copies of Ferrix, so any update can be undone.")
                    color: hero.text; font.family: page.t.font; font.pixelSize: Theme.fs(12.5)
                }
                Flow {
                    width: parent.width; topPadding: 6
                    spacing: 6
                    Text { height: 22; verticalAlignment: Text.AlignVCenter; text: qsTr("Coming:"); color: hero.muted; font.family: page.t.font; font.pixelSize: Theme.fs(11.5) }
                    Repeater {
                        model: [qsTr("Updates while you work"), qsTr("Signed by Ferrix"), qsTr("Going back in one click"), qsTr("Firmware updates")]
                        delegate: Rectangle {
                            required property string modelData
                            width: chipText.implicitWidth + 18; height: 22; radius: page.c.square ? 0 : 11
                            color: hero.d.chip; border.width: 1; border.color: hero.d.chipBorder
                            Text { id: chipText; anchors.centerIn: parent; text: modelData; color: hero.text; font.family: page.t.font; font.pixelSize: Theme.fs(11.5) }
                        }
                    }
                }
            }
        }
        }
    }

    // ---- Two copies ------------------------------------------------------------
    Card {
        width: parent.width
        padding: 16
        spacing: 12
        Row {
            spacing: 10
            Text { id: copiesTitle; text: qsTr("Two copies of Ferrix"); color: page.c.text; font.family: page.t.font; font.pixelSize: Theme.fs(14); font.weight: Font.DemiBold }
            Text { anchors.baseline: copiesTitle.baseline; text: qsTr("An update never touches the copy you’re using."); color: page.c.muted; font.family: page.t.font; font.pixelSize: Theme.fs(12) }
        }
        Row {
            width: parent.width
            Slot { width: (parent.width - 176) / 2; letter: "A"; live: true; name: page.about.os || "Ferrix"; sub: qsTr("Running now"); pill: qsTr("In use") }
            // How the two hand over: forward on a restart, back by itself
            Item {
                width: 176; height: 86
                anchors.verticalCenter: parent.verticalCenter
                Shape {
                    anchors.fill: parent
                    preferredRendererType: Shape.CurveRenderer
                    ShapePath { strokeColor: page.c.mono ? page.c.text : page.hue.mid; strokeWidth: 2; fillColor: "transparent"; capStyle: ShapePath.RoundCap
                                PathSvg { path: "M12 24 C 54 4, 122 4, 162 22 M153 13 L163 22 L151 26" } }
                    ShapePath { strokeColor: page.c.mono ? page.c.text : "#94A3B8"; strokeWidth: 2; fillColor: "transparent"; strokeStyle: ShapePath.DashLine; dashPattern: [2, 2]
                                PathSvg { path: "M164 62 C 122 82, 54 82, 14 64" } }
                    ShapePath { strokeColor: page.c.mono ? page.c.text : "#94A3B8"; strokeWidth: 2; fillColor: "transparent"; capStyle: ShapePath.RoundCap
                                PathSvg { path: "M23 73 L13 64 L25 60" } }
                }
                Text { anchors.horizontalCenter: parent.horizontalCenter; y: 26; text: qsTr("A restart switches"); color: page.hue.ink; font.family: page.t.font; font.pixelSize: Theme.fs(10.5); font.weight: Font.DemiBold }
                Text { anchors.horizontalCenter: parent.horizontalCenter; y: 44; text: qsTr("back by itself if it fails"); color: page.c.muted; font.family: page.t.font; font.pixelSize: Theme.fs(10.5) }
            }
            Slot { width: (parent.width - 176) / 2; letter: "B"; live: false; name: qsTr("The next version"); sub: qsTr("Goes here, while you work"); pill: qsTr("Coming") }
        }
    }

    // ---- Recovery ----------------------------------------------------------------
    Card {
        width: parent.width
        padding: 0
        Text { x: 16; topPadding: 14; bottomPadding: 4; text: qsTr("RECOVERY"); color: page.c.muted; font.family: page.t.font; font.pixelSize: Theme.fs(11.5); font.weight: Font.DemiBold; font.letterSpacing: 0.5 }
        Repeater {
            model: [
                { id: "recovery", name: qsTr("Start in recovery mode…"), sub: qsTr("Restarts once into a repair console, as the administrator. Asks for an administrator’s password first."),
                  d: "M4 5h16v14H4z M7 10l3 2-3 2 M12 15h5", tone: "accent", enabled: true },
                { id: "reset", name: qsTr("Reset this computer"), sub: qsTr("As it came, keeping your files or removing everything. Comes with the update system: it needs the copy of Ferrix as it came."),
                  d: "M3 12a9 9 0 1 0 3-6.7 M3 4v5h5", tone: "bad", enabled: false },
                { id: "key", name: qsTr("Recovery key"), sub: UpdatesInfo.encrypted ? qsTr("This disk is encrypted. Its recovery key is shown in Security Center › Encryption.")
                                                                                     : qsTr("None: this disk isn’t encrypted. With disk encryption, the key to get back in shows here."),
                  d: "M15 3a6 6 0 1 1-5.2 9L3 18.8V21h3v-2h2v-2h2l1.3-1.3 M16 7h.01", tone: "muted", enabled: false }]
            delegate: Item {
                id: rec
                required property var modelData
                required property int index
                width: parent.width; height: Math.max(56, recText.implicitHeight + 22)
                Rectangle { visible: rec.index > 0; x: 16; width: parent.width - 32; height: 1; color: page.c.divider }
                readonly property color tone: modelData.tone === "accent" ? page.c.accent : modelData.tone === "bad" ? page.c.bad : page.c.muted
                Rectangle {
                    x: 16; anchors.verticalCenter: parent.verticalCenter
                    width: 34; height: 34; radius: page.c.itemRadius
                    color: page.c.mono ? page.c.bg : Paint.alpha(rec.tone, 0.1)
                    border.width: page.c.mono ? 1 : 0; border.color: page.c.text
                    opacity: rec.modelData.enabled || rec.modelData.id === "key" ? 1 : 0.55
                    Shape {
                        anchors.centerIn: parent; width: 18; height: 18
                        ShapePath { scale: Qt.size(0.75, 0.75); strokeColor: page.c.mono ? page.c.text : rec.tone; strokeWidth: 2.4; fillColor: "transparent"; capStyle: ShapePath.RoundCap; joinStyle: ShapePath.RoundJoin
                                    PathSvg { path: rec.modelData.d } }
                    }
                }
                Column {
                    id: recText
                    x: 62; anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - 62 - 16 - (actionButton.visible ? actionButton.width + 14 : 0)
                    spacing: 2
                    Text { width: parent.width; text: rec.modelData.name; color: rec.modelData.enabled || rec.modelData.id === "key" ? page.c.text : page.c.muted; font.family: page.t.font; font.pixelSize: Theme.fs(13); font.weight: Font.DemiBold }
                    Text { width: parent.width; wrapMode: Text.Wrap; text: rec.modelData.sub; color: page.c.muted; font.family: page.t.font; font.pixelSize: Theme.fs(11.5) }
                }
                PushButton {
                    id: actionButton
                    visible: rec.modelData.id === "recovery"
                    anchors.right: parent.right; anchors.rightMargin: 16; anchors.verticalCenter: parent.verticalCenter
                    text: UpdatesInfo.busy ? qsTr("Waiting…") : qsTr("Start…")
                    enabled: !UpdatesInfo.busy
                    onClicked: UpdatesInfo.prepareRecovery()
                }
            }
        }
        Item { width: 1; height: 6 }
    }
}
