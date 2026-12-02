import QtQuick
import QtQuick.Shapes
import Ferrix.Ui
import Ferrix.Passwords
import "Icons.js" as Icons

// The selected item: its title and when it changed, the fields (user name,
// password hidden until Show, the verification code with its countdown,
// websites, notes), what the on-device check found, and a line on how
// showing and filling work.
Item {
    id: pane
    signal action(string id)
    readonly property var t: Theme.t
    readonly property var c: Theme.c
    readonly property var d: Passwords.detail
    readonly property bool has: d.id !== undefined
    readonly property var code: has ? Passwords.codes[d.id] : undefined
    readonly property bool shown: Passwords.revealed !== ""
    readonly property color warnInk: c.warn
    readonly property color okInk: c.ok

    Flickable {
        id: flick
        anchors.fill: parent
        clip: true
        visible: pane.has
        contentWidth: width
        contentHeight: column.implicitHeight + 44
        boundsBehavior: Flickable.StopAtBounds
        interactive: false
        WheelHandler {
            onWheel: (e) => {
                const dy = e.pixelDelta.y !== 0 ? e.pixelDelta.y : e.angleDelta.y / 120 * 60
                flick.contentY = Math.max(0, Math.min(flick.contentHeight - flick.height, flick.contentY - dy))
            }
        }

        Column {
            id: column
            x: 28; y: 22
            width: flick.width - 56
            spacing: 14

            // Title, when it changed, Edit
            Item {
                width: parent.width
                height: Math.max(56, headText.implicitHeight)
                SiteTile {
                    id: bigTile
                    size: 56
                    cornerRadius: pane.c.radius
                    letter: pane.d.letter || ""
                    tint: pane.d.color || "#2563EB"
                }
                Column {
                    id: headText
                    anchors.left: bigTile.right; anchors.leftMargin: 14
                    anchors.right: headButtons.left; anchors.rightMargin: 14
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 2
                    Text {
                        width: parent.width
                        wrapMode: Text.Wrap
                        text: pane.d.title || ""
                        color: pane.c.text
                        font.family: pane.t.font; font.pixelSize: Theme.fs(20); font.weight: Font.DemiBold
                        Accessible.role: Accessible.Heading
                        Accessible.name: text
                    }
                    Text {
                        width: parent.width
                        wrapMode: Text.Wrap
                        text: pane.d.line || ""
                        color: pane.c.muted
                        font.family: pane.t.font; font.pixelSize: Theme.fs(13)
                    }
                }
                Row {
                    id: headButtons
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 8
                    Repeater {
                        model: pane.d.buttons || []
                        delegate: PushButton {
                            required property var modelData
                            text: modelData.label
                            primary: modelData.primary
                            onClicked: pane.action(modelData.id)
                        }
                    }
                }
            }

            // The fields
            Rectangle {
                width: parent.width
                height: fields.implicitHeight - 1   // the last row's divider falls outside
                radius: pane.c.radius
                color: pane.c.card
                border.width: 1; border.color: pane.c.cardBorder
                clip: true
                Accessible.role: Accessible.Grouping
                Accessible.name: qsTr("Details")
                Column {
                    id: fields
                    width: parent.width

                    FieldRow {
                        visible: pane.d.kind !== "note"
                        label: qsTr("User name")
                        value: pane.d.username || ""
                        placeholder: qsTr("None")
                        Row {
                            visible: !pane.d.deleted && (pane.d.username || "") !== ""
                            spacing: 6
                            SmallButton { text: qsTr("Copy"); onClicked: Passwords.copyText(pane.d.username, qsTr("User name")) }
                        }
                    }
                    FieldRow {
                        visible: !!pane.d.hasPassword && !pane.d.deleted
                        label: qsTr("Password")
                        value: pane.shown ? Passwords.revealed : "••••••••••••••••"
                        mono: true
                        selectable: pane.shown
                        Row {
                            spacing: 6
                            SmallButton { text: pane.shown ? qsTr("Hide") : qsTr("Show"); onClicked: Passwords.reveal(!pane.shown) }
                            SmallButton { text: qsTr("Copy"); onClicked: Passwords.copyPassword(pane.d.id) }
                        }
                    }
                    FieldRow {
                        visible: !!pane.d.hasCode && !pane.d.deleted
                        label: qsTr("Verification code")
                        value: pane.code ? pane.code.code : "··· ···"
                        mono: true
                        big: true
                        Row {
                            spacing: 10
                            CodeRing {
                                anchors.verticalCenter: parent.verticalCenter
                                visible: !!pane.code
                                secondsLeft: pane.code ? pane.code.secondsLeft : 0
                                period: pane.code ? pane.code.period : 30
                            }
                            SmallButton { anchors.verticalCenter: parent.verticalCenter; text: qsTr("Copy"); onClicked: Passwords.copyCode(pane.d.id) }
                        }
                    }
                    FieldRow {
                        visible: (pane.d.sites || []).length > 0
                        label: (pane.d.sites || []).length > 1 ? qsTr("Websites") : qsTr("Website")
                        value: (pane.d.sites || []).join(", ")
                    }
                    FieldRow {
                        visible: !!pane.d.hasNotes && !pane.d.deleted
                        label: qsTr("Notes")
                        value: Passwords.notesLoaded ? Passwords.notes : "…"
                        wrap: true
                        selectable: Passwords.notesLoaded
                    }
                }
            }

            // What the check found
            Rectangle {
                id: noteCard
                readonly property var n: pane.d.note || ({})
                readonly property string tone: n.tone || "ok"
                width: parent.width
                height: noteColumn.implicitHeight + 24
                radius: pane.c.radius
                color: tone === "info" ? pane.c.card : (pane.c.mono ? Theme.t.cBg : (tone === "warn" ? Qt.rgba(217 / 255, 119 / 255, 6 / 255, 0.09) : Qt.rgba(22 / 255, 163 / 255, 74 / 255, 0.08)))
                border.width: tone === "warn" && pane.c.mono ? 2 : 1
                border.color: tone === "info" ? pane.c.cardBorder : (pane.c.mono ? Theme.t.cText : (tone === "warn" ? Qt.rgba(217 / 255, 119 / 255, 6 / 255, 0.35) : Qt.rgba(22 / 255, 163 / 255, 74 / 255, 0.3)))
                Accessible.role: Accessible.StaticText
                Accessible.name: (n.title || "") + ". " + (n.text || "")
                PathIcon {
                    x: 14; y: 13
                    size: 18; lineWidth: 2
                    path: noteCard.tone === "warn" ? Icons.warn : (noteCard.tone === "info" ? Icons.info : Icons.check)
                    color: noteCard.tone === "warn" ? pane.warnInk : (noteCard.tone === "info" ? pane.c.muted : pane.okInk)
                }
                Column {
                    id: noteColumn
                    x: 44; y: 12
                    width: parent.width - x - 14
                    spacing: 4
                    Text {
                        width: parent.width
                        wrapMode: Text.Wrap
                        text: noteCard.n.title || ""
                        color: pane.c.text
                        font.family: pane.t.font; font.pixelSize: Theme.fs(13); font.weight: Font.DemiBold
                    }
                    Text {
                        width: parent.width
                        wrapMode: Text.Wrap
                        text: noteCard.n.text || ""
                        color: pane.c.text
                        font.family: pane.t.font; font.pixelSize: Theme.fs(12)
                        lineHeight: 1.2
                    }
                    Row {
                        visible: (noteCard.n.actions || []).length > 0
                        topPadding: 4
                        spacing: 8
                        Repeater {
                            model: noteCard.n.actions || []
                            delegate: PushButton {
                                required property var modelData
                                text: modelData.label
                                fontSize: 12; padding: 12; implicitHeight: 28
                                onClicked: pane.action(modelData.id)
                            }
                        }
                    }
                }
            }

            Text {
                visible: text !== ""
                width: parent.width
                wrapMode: Text.Wrap
                text: pane.d.foot || ""
                color: pane.c.muted
                font.family: pane.t.font; font.pixelSize: Theme.fs(12)
                lineHeight: 1.2
            }
        }
    }
    ScrollBar {
        flickable: flick
        anchors.right: parent.right; anchors.rightMargin: 2
        y: 2; height: parent.height - 4
    }

    // Nothing selected (an empty group)
    Column {
        visible: !pane.has
        anchors.centerIn: parent
        width: Math.min(380, parent.width - 60)
        spacing: 10
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            width: 56; height: 56
            radius: pane.c.square ? 0 : 28
            color: pane.c.mono ? Theme.t.cBg : (Passwords.group === "wifi" ? "#0891B2" : pane.c.accent)
            border.width: pane.c.mono ? 1 : 0; border.color: Theme.t.cText
            opacity: Passwords.group === "wifi" || pane.c.mono ? 1 : 0.9
            PathIcon {
                anchors.centerIn: parent
                size: 28; lineWidth: 1.8
                path: Passwords.group === "wifi" ? Icons.wifi : (Passwords.group === "security" ? Icons.shield : Icons.key)
                color: pane.c.mono ? Theme.t.cText : "#FFFFFF"
            }
        }
        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: Passwords.group === "wifi" ? qsTr("Wi-Fi passwords arrive with the network settings")
                  : Passwords.group === "security" && Passwords.search === "" ? qsTr("Your passwords look fine")
                  : qsTr("Nothing selected")
            color: pane.c.text
            font.family: pane.t.font; font.pixelSize: Theme.fs(16); font.weight: Font.DemiBold
        }
        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: Passwords.group === "wifi"
                  ? qsTr("When Ferrix’s network settings are ready, the networks this computer joins keep their passwords here, so you can look one up or share it.")
                  : Passwords.group === "security" && Passwords.search === ""
                  ? qsTr("None is weak or used twice. The check runs on this computer; nothing is sent anywhere.")
                  : qsTr("Pick a password in the list to see it here.")
            color: pane.c.muted
            font.family: pane.t.font; font.pixelSize: Theme.fs(13)
            lineHeight: 1.2
        }
    }

    // ---- pieces ---------------------------------------------------------------------------------
    component SmallButton: PushButton {
        fontSize: 12; padding: 10; implicitHeight: 26
    }

    component FieldRow: Item {
        id: fr
        property string label: ""
        property string value: ""
        property string placeholder: ""
        property bool mono: false
        property bool big: false
        property bool wrap: false
        property bool selectable: false
        default property alias trailing: trailingRow.data
        width: parent ? parent.width : 0
        height: visible ? Math.max(46, valueText.implicitHeight + 16) : 0
        Accessible.role: Accessible.StaticText
        Accessible.name: label + ": " + (mono && value.indexOf("•") === 0 ? qsTr("hidden") : value)
        Text {
            x: 16; width: 140
            anchors.verticalCenter: fr.wrap ? undefined : parent.verticalCenter
            y: fr.wrap ? 14 : 0
            elide: Text.ElideRight
            text: fr.label
            color: pane.c.muted
            font.family: pane.t.font; font.pixelSize: Theme.fs(13)
        }
        TextEdit {
            id: valueText
            x: 168
            width: parent.width - x - 16 - (trailingRow.width > 0 ? trailingRow.width + 12 : 0)
            anchors.verticalCenter: fr.wrap ? undefined : parent.verticalCenter
            y: fr.wrap ? 14 : 0
            readOnly: true
            selectByMouse: fr.selectable
            activeFocusOnPress: fr.selectable
            wrapMode: fr.wrap ? TextEdit.Wrap : TextEdit.NoWrap
            clip: !fr.wrap
            text: fr.value !== "" ? fr.value : fr.placeholder
            color: fr.value !== "" ? pane.c.text : pane.c.muted
            selectionColor: pane.c.accent
            selectedTextColor: "#FFFFFF"
            font.family: fr.mono ? pane.t.monoFont : pane.t.font
            font.pixelSize: Theme.fs(fr.big ? 20 : 13)
            font.letterSpacing: fr.mono ? 1 : 0
        }
        Row {
            id: trailingRow
            anchors.right: parent.right; anchors.rightMargin: 16
            anchors.verticalCenter: parent.verticalCenter
            spacing: 6
        }
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: pane.c.divider }
    }

    // Seconds left for a verification code, as a ring that empties
    component CodeRing: Item {
        id: ring
        property int secondsLeft: 0
        property int period: 30
        width: 26; height: 26
        Accessible.role: Accessible.StaticText
        Accessible.name: qsTr("%1 seconds left").arg(secondsLeft)
        readonly property color track: pane.c.mono ? (pane.t.dark ? "#555555" : "#D4D4D4") : (pane.t.dark ? Qt.rgba(1, 1, 1, 0.16) : Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.12))
        readonly property color fillColor: pane.c.mono ? Theme.t.cText : pane.c.accent
        Shape {
            anchors.fill: parent
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeColor: ring.track; strokeWidth: 4; fillColor: "transparent"
                PathAngleArc { centerX: 13; centerY: 13; radiusX: 11; radiusY: 11; startAngle: 0; sweepAngle: 360 }
            }
            ShapePath {
                strokeColor: ring.fillColor; strokeWidth: 4; fillColor: "transparent"; capStyle: ShapePath.FlatCap
                PathAngleArc { centerX: 13; centerY: 13; radiusX: 11; radiusY: 11; startAngle: -90
                               sweepAngle: 360 * Math.max(0, Math.min(1, ring.secondsLeft / Math.max(1, ring.period))) }
            }
        }
        Text {
            anchors.centerIn: parent
            text: ring.secondsLeft
            color: pane.c.text
            font.family: pane.t.font; font.pixelSize: 9
        }
    }
}
