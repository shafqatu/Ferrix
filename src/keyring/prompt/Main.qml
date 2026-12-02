import QtQuick
import QtQuick.Window
import Ferrix.Ui
import Ferrix.App
import Ferrix.KeyringPrompt

// The keyring's prompt: the desktop dimmed, and a card in the middle like
// the shell's "An administrator's password is needed" card. The daemon sends
// the words (Prompt.title, .message…); the card lays out the fields and
// buttons it asks for:
//   fields   any of "password", "repeat", "passphrase" (masked text fields)
//   choices  buttons that answer without typing (app access: Don't Allow /
//            Allow Once / Always Allow); otherwise Cancel and Prompt.primary
//   secondary  a button on the left ("Start a New Keyring…")
Window {
    id: win
    color: "transparent"
    flags: Qt.FramelessWindowHint
    visible: false
    width: Screen.width
    height: Screen.height
    title: qsTr("Keyring")

    Binding { target: Theme; property: "name"; value: Appearance.theme }
    Binding { target: Theme; property: "night"; value: Appearance.dark }
    Binding { target: Theme; property: "level"; value: Appearance.level }
    Binding { target: Theme; property: "accentOverride"; value: Appearance.accent }
    Binding { target: Theme; property: "reduceMotion"; value: Appearance.reduceMotion }
    Binding { target: Theme; property: "uiFont"; value: Appearance.uiFont }
    Binding { target: Theme; property: "textScale"; value: Theme.scaleFor(Appearance.textSize) }
    Binding { target: Theme; property: "wallpaper"; value: (Appearance.wallpapers || {})[Appearance.theme] ?? Theme.defaultWallpaper(Appearance.theme) }

    readonly property var t: Theme.t
    readonly property bool mono: t.style === "mono"
    readonly property var icons: ({
        lock: "M6 11h12v9H6z M8 11V8a4 4 0 0 1 8 0v3",
        key: "M7.5 10a5.5 5.5 0 1 0 0 11a5.5 5.5 0 0 0 0-11z M21 2l-9.6 9.6 M15.5 7.5l3 3L22 7l-3-3",
        app: "M4 5h16v14H4z M4 9h16 M7 7h.01",
        export: "M12 15V4 M7 9l5-5 5 5 M5 20h14",
        import: "M12 4v11 M7 10l5 5 5-5 M5 20h14"
    })

    onVisibleChanged: if (visible) focusFirst()
    function focusFirst() {
        Qt.callLater(() => {
            const f = fieldRepeater.itemAt(0)
            if (f) f.field.input.forceActiveFocus()
            else card.forceActiveFocus()
        })
    }
    function values() {
        const v = {}
        for (let i = 0; i < fieldRepeater.count; ++i) {
            const f = fieldRepeater.itemAt(i)
            v[f.name] = f.field.text
        }
        return v
    }
    function submit() {
        if (Prompt.busy || !primaryButton.enabled) return
        Prompt.submit(values())
        // What was typed has been sent; don't keep it on screen.
        for (let i = 0; i < fieldRepeater.count; ++i) fieldRepeater.itemAt(i).field.text = ""
    }
    Connections {
        target: Prompt
        function onClearFields() {
            for (let i = 0; i < fieldRepeater.count; ++i) fieldRepeater.itemAt(i).field.text = ""
            win.focusFirst()
        }
        function onChanged() { repaint.kick() }
    }

    Repainter { id: repaint }

    // Snapshots and demos draw the desktop behind; for real the compositor shows it.
    Wallpaper { anchors.fill: parent; visible: Prompt.demo }
    Rectangle { anchors.fill: parent; color: Qt.rgba(0, 0, 0, 0.3) }
    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons }   // modal

    Glass {
        id: card
        kind: "menu"
        anchors.centerIn: parent
        width: Math.min(460, win.width - 32)
        height: col.implicitHeight + 44
        focus: true
        Keys.onEscapePressed: Prompt.cancel()
        Accessible.role: Accessible.Dialog
        Accessible.name: Prompt.title

        Column {
            id: col
            x: 22; y: 22
            width: parent.width - 44
            spacing: 10

            Row {
                width: parent.width
                spacing: 14
                Rectangle {
                    width: 44; height: 44; radius: win.t.tileRadius
                    color: win.mono ? "#FFFFFF" : (Prompt.danger ? win.t.danger : win.t.accent)
                    border.width: win.mono ? 1 : 0; border.color: "#000000"
                    PathIcon {
                        anchors.centerIn: parent; size: 22; lineWidth: 2
                        path: win.icons[Prompt.icon] || win.icons.lock
                        color: win.mono ? "#000000" : "#FFFFFF"
                    }
                }
                Column {
                    width: parent.width - 58
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 3
                    Text {
                        width: parent.width; wrapMode: Text.Wrap
                        text: Prompt.title
                        color: win.t.text; font.family: win.t.font; font.pixelSize: Theme.fs(15); font.weight: Font.DemiBold
                    }
                    Text {
                        width: parent.width; wrapMode: Text.Wrap
                        visible: text !== ""
                        text: Prompt.message
                        color: win.t.muted; font.family: win.t.font; font.pixelSize: Theme.fs(12)
                    }
                }
            }

            Repeater {
                id: fieldRepeater
                model: Prompt.fields
                delegate: Column {
                    id: fieldBox
                    required property string modelData
                    required property int index
                    readonly property string name: modelData
                    property alias field: input
                    width: col.width
                    spacing: 4
                    Text {
                        id: label
                        text: (Prompt.labels || {})[fieldBox.name] || ({
                            password: qsTr("Login password"),
                            passphrase: qsTr("Passphrase"),
                            repeat: Prompt.fields.indexOf("passphrase") >= 0 ? qsTr("Passphrase again") : qsTr("Password again")
                        })[fieldBox.name] || ""
                        color: win.t.text; font.family: win.t.font; font.pixelSize: Theme.fs(12)
                    }
                    Field {
                        id: input
                        width: parent.width
                        name: label.text
                        warn: Prompt.error !== "" && fieldBox.index === 0
                        input.echoMode: TextInput.Password
                        input.enabled: !Prompt.busy
                        onAccepted: {
                            const next = fieldRepeater.itemAt(fieldBox.index + 1)
                            if (next && next.field.text === "") next.field.input.forceActiveFocus()
                            else win.submit()
                        }
                        Keys.onEscapePressed: Prompt.cancel()
                    }
                }
            }

            Text {
                visible: Prompt.error !== ""
                width: parent.width; wrapMode: Text.Wrap
                text: Prompt.error
                // One-bit Mono has no red: the error is bold there instead.
                color: win.t.danger; font.family: win.t.font; font.pixelSize: Theme.fs(12)
                font.weight: win.mono ? Font.Bold : Font.Normal
            }
            Text {
                width: parent.width; wrapMode: Text.Wrap
                visible: text !== ""
                text: Prompt.detail
                color: win.t.muted; font.family: win.t.font; font.pixelSize: Theme.fs(11)
            }

            Item {
                width: parent.width; height: 34
                FButton {
                    visible: Prompt.secondary !== "" && (Prompt.choices || []).length === 0
                    anchors.left: parent.left
                    text: Prompt.secondary
                    enabled: !Prompt.busy
                    onClicked: Prompt.choose("reset")
                }
                Text {
                    visible: Prompt.busy
                    anchors.left: parent.left; anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Checking…")
                    color: win.t.muted; font.family: win.t.font; font.pixelSize: Theme.fs(12)
                }
                // App access: answers without typing
                Row {
                    visible: (Prompt.choices || []).length > 0
                    anchors.right: parent.right
                    spacing: 8
                    Repeater {
                        model: Prompt.choices
                        delegate: FButton {
                            required property var modelData
                            text: modelData.label
                            primary: modelData.primary === true
                            onClicked: Prompt.choose(modelData.action)
                        }
                    }
                }
                Row {
                    visible: (Prompt.choices || []).length === 0
                    anchors.right: parent.right
                    spacing: 8
                    FButton { text: qsTr("Cancel"); enabled: !Prompt.busy; onClicked: Prompt.cancel() }
                    FButton {
                        id: primaryButton
                        text: Prompt.primary
                        primary: !Prompt.danger
                        danger: Prompt.danger
                        enabled: !Prompt.busy
                        onClicked: win.submit()
                    }
                }
            }
        }
        Keys.onReturnPressed: if ((Prompt.choices || []).length === 0) win.submit()
    }
}
