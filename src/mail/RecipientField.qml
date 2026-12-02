import QtQuick
import Ferrix.Ui
import Ferrix.Mail
import "Icons.js" as Icons

// Addresses as chips. With encryption on, each chip says whether Mail has
// that person's certificate: a lock when it does, a warning when it doesn't.
Item {
    id: field
    property var addresses: []          // "Name <email>" strings
    property bool encrypt: false
    property var plainFor: []           // lower-case addresses that go without encryption
    property int revision: 0            // bumped when certificates may have changed
    property string name: ""
    signal edited(var list)
    readonly property var c: Theme.c
    readonly property var t: Theme.t
    readonly property alias inputItem: input
    implicitHeight: Math.max(28, flow.implicitHeight)

    function commit() {
        const text = input.text.trim()
        if (text === "") return
        const parts = text.split(/[,;\n]+/).map(s => s.trim()).filter(s => s !== "")
        input.text = ""
        field.edited(field.addresses.concat(parts))
    }
    function removeAt(i) {
        const list = field.addresses.slice()
        list.splice(i, 1)
        field.edited(list)
    }

    // Empty space puts the cursor in the field
    MouseArea { anchors.fill: parent; cursorShape: Qt.IBeamCursor; onClicked: input.forceActiveFocus() }

    Flow {
        id: flow
        width: parent.width
        spacing: 6
        Repeater {
            model: field.addresses
            delegate: Rectangle {
                id: chip
                required property string modelData
                required property int index
                readonly property var info: field.revision >= 0 ? Mail.recipientInfo(modelData) : ({})
                readonly property bool plain: field.plainFor.indexOf(String(info.email || "").toLowerCase()) >= 0
                // ok: lock; warn: no certificate yet; bad: not an address
                readonly property string state_: !info.valid || !!info.problem ? "bad"
                                                : (field.encrypt && !plain ? (info.hasCert ? "ok" : "warn") : "none")
                readonly property color tone: state_ === "bad" ? field.c.bad : (state_ === "warn" ? field.c.warn : field.c.ok)
                height: 24
                width: chipRow.implicitWidth + 18
                radius: field.c.square ? 0 : 12
                color: field.c.mono ? Theme.t.cBg
                       : (state_ === "warn" || state_ === "bad" ? Qt.rgba(tone.r, tone.g, tone.b, 0.1) : field.c.segBg)
                border.width: field.c.mono || state_ === "warn" || state_ === "bad" ? 1 : 0
                border.color: field.c.mono ? Theme.t.cText : Qt.rgba(tone.r, tone.g, tone.b, 0.4)
                Accessible.role: Accessible.StaticText
                Accessible.name: (info.display || modelData) + (state_ === "ok" ? qsTr(", will be encrypted")
                                                               : state_ === "warn" ? qsTr(", no certificate yet") : "")
                Row {
                    id: chipRow
                    x: 9; anchors.verticalCenter: parent.verticalCenter
                    spacing: 6
                    PathIcon {
                        visible: chip.state_ !== "none"
                        anchors.verticalCenter: parent.verticalCenter
                        size: 12; lineWidth: 2.4
                        path: chip.state_ === "ok" ? Icons.lock : Icons.alert
                        color: field.c.mono ? Theme.t.cText : chip.tone
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: chip.info.display || chip.modelData
                        color: field.c.text
                        font.family: field.t.font; font.pixelSize: Theme.fs(12)
                    }
                    PathIcon {
                        anchors.verticalCenter: parent.verticalCenter
                        size: 10; lineWidth: 2.4
                        path: Icons.close
                        color: field.c.muted
                        MouseArea {
                            anchors.fill: parent; anchors.margins: -5
                            onClicked: field.removeAt(chip.index)
                            Accessible.role: Accessible.Button
                            Accessible.name: qsTr("Remove %1").arg(chip.info.display || chip.modelData)
                        }
                    }
                }
            }
        }
        TextInput {
            id: input
            width: field.addresses.length ? Math.min(220, flow.width) : flow.width
            height: 24
            verticalAlignment: TextInput.AlignVCenter
            color: field.c.text
            selectionColor: field.c.accent
            selectedTextColor: "#FFFFFF"
            selectByMouse: true
            clip: true
            font.family: field.t.font; font.pixelSize: Theme.fs(13)
            Accessible.name: field.name
            onTextEdited: if (/[,;]/.test(text)) field.commit()
            onAccepted: field.commit()
            onActiveFocusChanged: if (!activeFocus) field.commit()
            Keys.onPressed: (e) => {
                if (e.key === Qt.Key_Backspace && text === "" && field.addresses.length > 0) {
                    field.removeAt(field.addresses.length - 1)
                    e.accepted = true
                } else if (e.key === Qt.Key_Space && text.indexOf("@") > 0 && text.indexOf("<") < 0 && text.indexOf("\"") < 0) {
                    field.commit()
                    e.accepted = true
                }
            }
        }
    }
}
