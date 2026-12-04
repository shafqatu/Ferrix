import QtQuick
import Ferrix.Ui
import Ferrix.Shell

// Signing in to an OpenVPN server (the canvas board "VPN", step "OpenVPN"):
// Ferrix's security service asks the shell (NetExtras.vpnAsk, question
// {kind: "vpn-signin", vpn, name, server, code, again}), the way iwd asks for
// a Wi-Fi password. The user name, the password, and the one-time code when
// the server wants one. Overlay.qml shows it, takes the keyboard for it and
// keeps it out of screenshots while it's up.
//
// The password stays in its field only while the card is up: Sign in hands
// it to the service and empties the field, and closing the card empties
// every field. Only the user name is kept (per VPN, for the next time).
Glass {
    id: card
    kind: "menu"
    property string askId: ""
    property var question: ({})
    signal finished()
    readonly property var t: Theme.t
    readonly property bool hasCode: (question.code || "") !== ""
    readonly property bool ready: user.text.length > 0 && password.text.length > 0 && (!hasCode || code.text.length > 0)
    // The user names typed before, by VPN (not secret)
    property var users: ({})
    width: 460
    height: col.implicitHeight + 48
    Accessible.role: Accessible.Dialog
    Accessible.name: title.text
    Keys.onEscapePressed: cancel()

    // The card comes up (Overlay.qml): the name typed last time, the focus
    // in the first empty field
    function start() {
        clear()
        user.text = users[question.vpn || ""] || ""
        Qt.callLater(() => (user.text === "" ? user : password).input.forceActiveFocus())
    }
    function clear() {
        password.text = ""
        code.text = ""
        user.text = ""
        showPassword.checked = false
    }
    function signIn() {
        if (!ready) return
        const u = Object.assign({}, users)
        u[question.vpn || ""] = user.text
        users = u
        NetExtras.answerVpn(askId, { user: user.text, password: password.text, code: hasCode ? code.text : "" })
        clear()
        finished()
    }
    function cancel() {
        NetExtras.answerVpn(askId, { cancel: true })
        clear()
        finished()
    }

    Column {
        id: col
        x: 24; y: 24
        width: parent.width - 48
        spacing: 14
        Row {
            width: parent.width
            spacing: 14
            Rectangle {
                width: 46; height: 46
                radius: card.t.popRadius > 0 ? 11 : 0
                color: Qt.alpha(card.t.accent, card.t.style === "mono" ? 0 : 0.12)
                border.width: card.t.style === "mono" ? 1 : 0; border.color: card.t.text
                PathIcon { anchors.centerIn: parent; size: 26; color: card.t.style === "mono" ? card.t.text : card.t.accent
                           path: "M12 3l8 3v6c0 4.5-3.4 8.3-8 9-4.6-.7-8-4.5-8-9V6z M10 11.5V10a2 2 0 0 1 4 0v1.5 M9 11.5h6v4H9z" }
            }
            Column {
                width: parent.width - 60
                anchors.verticalCenter: parent.verticalCenter
                spacing: 2
                Text {
                    id: title
                    width: parent.width; elide: Text.ElideRight
                    text: qsTr("%1 asks you to sign in").arg(card.question.name || qsTr("The VPN"))
                    color: card.t.text; font.family: card.t.font; font.pixelSize: Theme.fs(17); font.weight: Font.DemiBold
                }
                Text {
                    width: parent.width; elide: Text.ElideRight
                    text: "OpenVPN" + (card.question.server ? " · " + card.question.server : "")
                    color: card.t.muted; font.family: card.t.font; font.pixelSize: Theme.fs(12.5)
                }
            }
        }
        // A second try: the server said no
        Text {
            visible: card.question.again === true
            width: parent.width; wrapMode: Text.Wrap
            text: qsTr("That wasn’t accepted. Try again.")
            color: card.t.danger; font.family: card.t.font; font.pixelSize: Theme.fs(12.5); font.weight: Font.DemiBold
        }
        Column {
            width: parent.width
            spacing: 5
            Text { text: qsTr("User name"); color: card.t.text; font.family: card.t.font; font.pixelSize: Theme.fs(12); font.weight: Font.DemiBold }
            // (Ferrix.Ui's fields don't take Tab by themselves: these do, in order)
            Field { id: user; width: parent.width; name: qsTr("User name"); input.activeFocusOnTab: true; onAccepted: password.input.forceActiveFocus() }
        }
        Column {
            width: parent.width
            spacing: 5
            Text { text: qsTr("Password"); color: card.t.text; font.family: card.t.font; font.pixelSize: Theme.fs(12); font.weight: Font.DemiBold }
            Row {
                width: parent.width
                spacing: 8
                Field {
                    id: password
                    width: parent.width - showButton.width - 8
                    name: qsTr("Password")
                    warn: card.question.again === true && text === ""
                    input.echoMode: showPassword.checked ? TextInput.Normal : TextInput.Password
                    input.activeFocusOnTab: true
                    onAccepted: card.hasCode ? code.input.forceActiveFocus() : card.signIn()
                }
                PushButton { id: showButton; fontSize: 12; text: showPassword.checked ? qsTr("Hide") : qsTr("Show"); onClicked: showPassword.checked = !showPassword.checked }
                QtObject { id: showPassword; property bool checked: false }
            }
        }
        // The server's own words for its code ("One-time code", "Authenticator code:")
        Column {
            visible: card.hasCode
            width: parent.width
            spacing: 5
            Text {
                width: parent.width; elide: Text.ElideRight
                text: qsTr("%1 (the server asked for one)").arg((card.question.code || "").replace(/[\s:]+$/, ""))
                color: card.t.text; font.family: card.t.font; font.pixelSize: Theme.fs(12); font.weight: Font.DemiBold
            }
            Field { id: code; width: parent.width; mono: true; name: card.question.code || qsTr("Code"); input.activeFocusOnTab: true; onAccepted: card.signIn() }
        }
        Row {
            anchors.right: parent.right
            spacing: 8
            PushButton { text: qsTr("Cancel"); onClicked: card.cancel() }
            PushButton { primary: true; enabled: card.ready; text: qsTr("Sign in"); onClicked: card.signIn() }
        }
    }
}
